"""Write the verified parts of the C and assembly build at their PAL virtual addresses."""
from bisect import bisect_right
from collections import defaultdict
from io import BytesIO
import os
import struct
import tempfile

from elftools.elf.elffile import ELFFile
from rom import BOOT, MAIN_END, RAM_END, output_path


# ELF32, big endian. Each run of known bytes has its own load range. No range
# bridges an open item, and no bytes from the comparison image are inputs.
HEADER = struct.Struct(">16sHHIIIIIHHHHHH")
PROGRAM = struct.Struct(">8I")
SECTION = struct.Struct(">10I")
SYMBOL = struct.Struct(">IIIBBH")
FLAGS = {".text": 5, ".rodata": 4, ".data": 6}  # PF_R plus X or W
ATTRIBUTES = {".text": 6, ".rodata": 2, ".data": 3, ".bss": 3}  # SHF_ALLOC plus X or W
MIPS_O32 = 0x20001000
SYMBOL_TYPES = {0: "STT_NOTYPE", 1: "STT_OBJECT", 2: "STT_FUNC", 4: "STT_FILE"}


def data_fragments(results, sections):
    """Include checked initialized fragments only when every cited symbol has a passing user."""
    passed = {r.item.id for r in results if r.passed}
    sites_by_path = {}
    for cid, entries in getattr(sections, "data_sites", {}).items():
        for _, _, path, symbol in entries:
            sites_by_path.setdefault(path, {}).setdefault(symbol, set()).add(cid)
    for path in getattr(sections, "data_units", {}):
        by_symbol = sites_by_path.get(path, {})
        if not by_symbol or not all(cids & passed for cids in by_symbol.values()):
            continue
        if path not in sections.verified_data:
            raise ValueError(f"unverified data unit {path}")
        (address, body), objects = sections.verified_data[path]
        kind = sections.data_kinds[path]
        if (address, len(body)) != sections[path, kind]:
            raise ValueError(f"wrong data extent for {path}")
        expected = set(by_symbol)
        expected.update(sym for sym, owner in sections.data_words.items() if owner == path)
        if (not objects or {obj.name for obj in objects} != expected
                or any(obj.section != kind or obj.local
                       or not address <= obj.address < obj.address + obj.size <= address + len(body)
                       for obj in objects)):
            raise ValueError(f"invalid data objects for {path}")
        yield path, address, body, objects


def ranges(results, sections):
    fragments = [(a, sections.data_kinds[f], b) for f, a, b, _ in data_fragments(results, sections)]
    # Checking a pointer can verify a whole literal pool. A switch within
    # that pool is loadable only alongside the function it jumps into.
    owners = {(r.item.file, r.item.address) for r in results if r.passed}
    omitted = {(file, address, width) for (file, key), (address, width) in sections.items()
               if key.startswith(".switch.") and (file, int(key.split(".")[2], 16)) not in owners}
    for r in results:
        if not r.passed:
            continue
        if not r.actual or len(r.actual) != r.item.size:
            raise ValueError(f"unverified code length for {r.item.id}")
        fragments.append((r.item.address, ".text", r.actual))
        for address, body in r.initialized:
            if not body or (r.item.file, address, len(body)) in omitted:
                continue
            for key in (".data", ".rodata", ".strings"):
                spans = [sections.get((r.item.file, key), (0, 0))]
                if r.assembly and key == ".rodata":
                    spans.append(sections.get((r.assembly, key), (0, 0)))
                if any(base <= address and address + len(body) <= base + size for base, size in spans):
                    fragments.append((address, ".data" if key == ".data" else ".rodata", body))
                    break
            else:
                raise ValueError(f"unmapped build data at {address:08X}")

    runs = []
    for address, kind, body in sorted(fragments):
        if runs:
            start, previous, data = runs[-1]
            overlap = start + len(data) - address
            if overlap > 0 and kind == previous == ".text":
                raise ValueError(f"overlapping build code at {address:08X}")
            if overlap >= 0 and kind == previous:
                common = min(len(body), overlap)
                if data[address-start:address-start+common] != body[:common]:
                    raise ValueError(f"conflicting build data at {address:08X}")
                data.extend(body[common:])
                continue
            if overlap > 0:
                raise ValueError(f"overlapping build sections at {address:08X}")
        runs.append((address, kind, bytearray(body)))
    return runs


def object_rows(selected, sections):
    definitions = {(r.item.file, obj) for r in selected for obj in r.objects}
    for r in selected:
        for obj in r.assembly_objects:
            addr, size = sections.get((r.assembly, obj.section), (0, 0))
            if (not r.assembly or not obj.local or obj.section != ".rodata"
                    or not addr <= obj.address < obj.address + obj.size <= addr + size
                    or not any(a == addr and len(data) == size for a, data in r.initialized)):
                raise ValueError(f"unverified assembly object {obj.name}")
            definitions.add((r.assembly, obj))
    for path, _, _, objects in data_fragments(selected, sections):
        definitions.update((path, obj) for obj in objects)
    included = {r.item.file for r in selected}
    for path, users in getattr(sections, "buffer_units", {}).items():
        if users & included:
            if path not in sections.verified_buffers:
                raise ValueError(f"unverified buffer unit {path}")
            definitions.update((path, obj) for obj in sections.verified_buffers[path])
    return definitions


def symbol_rows(selected, sections):
    """Keep local functions and objects together under their source file."""
    private, exported = defaultdict(list), []
    for file, obj in object_rows(selected, sections):
        target = private[file] if obj.local else exported
        target.append((obj.name, obj.address, obj.size, 1 if obj.local else 0x11, obj.section))
    for r in selected:
        item = r.item
        target = private[item.file] if r.private else exported
        target.append((item.symbol, item.address, item.size, 2 if r.private else 0x12, ".text"))
        for name, addr in r.labels:
            if not r.assembly or not item.address < addr < item.address + item.size or addr % 4:
                raise ValueError(f"invalid interior entry {name}")
            exported.append((name, addr, 0, 0x10, ".text"))
    if len({name for name, *_ in exported}) != len(exported):
        raise ValueError("duplicate global ELF symbol")
    local = []
    for file, rows in sorted(private.items()):
        local.append((file, 0, 0, 4, None))  # STT_FILE, SHN_ABS
        local.extend(sorted(rows, key=lambda row: (row[1], row[0])))
    return local + sorted(exported, key=lambda row: (row[1], row[0])), 1 + len(local)


def bss_ranges(selected, sections):
    spans = {sections[file, ".bss"] for file, obj in object_rows(selected, sections) if obj.section == ".bss"}
    # A sparse subset can end far below the end of the actual program.
    for address, size in spans:
        if not MAIN_END <= address < address + size <= RAM_END:
            raise ValueError(f"BSS outside PAL RAM at {address:08X}")
    return spans


def entry_point(selected):
    """Only expose the game entry when both the stub and its target are present."""
    if not any(r.item.symbol == "__start" for r in selected):
        return 0
    start, = (r for r in selected if r.item.symbol == "__start")
    if not start.assembly or start.item.address != BOOT or start.item.size != 20:
        raise ValueError("invalid assembler entry")
    return BOOT if any(r.item.symbol == "loadMain" and r.item.address == 0x800010C0
                       for r in selected) else 0


def build_elf(results, sections):
    """Produce a symbolized ELF for inspection and bounded execution."""
    selected = sorted((r for r in results if r.passed), key=lambda r: r.item.address)
    runs = ranges(selected, sections)
    if not runs:
        raise ValueError("no matching code to rebuild")
    count = len(runs)
    data = bytearray(HEADER.size + count * PROGRAM.size)
    headers = bytearray(SECTION.size)
    symbols = bytearray(SYMBOL.size)
    strings = bytearray(1)

    def label(name):
        index = len(strings)
        strings.extend(name.encode("ascii") + b"\0")
        return index

    def align():
        data.extend(bytes(-len(data) % 4))
        return len(data)

    layout = []
    for i, (address, kind, body) in enumerate(runs, 1):
        offset = align()
        size = len(body)
        alignment = 4 if address % 4 == 0 else 1
        flags = FLAGS[kind]
        PROGRAM.pack_into(data, HEADER.size + (i - 1) * PROGRAM.size, 1, offset, address,
                          address & 0x1FFFFFFF, size, size, flags, alignment)
        headers.extend(SECTION.pack(label(f"{kind}.{address:08X}"), 1, ATTRIBUTES[kind], address,
                                    offset, size, 0, 0, alignment, 0))
        data.extend(body)
        layout.append((address, address + size, kind))

    # A BSS definition describes RAM layout only. Do not extend a load
    # range or put initialized zeros in the file on its behalf.
    for address, size in sorted(bss_ranges(selected, sections)):
        if size <= 0 or address < layout[-1][1]:
            raise ValueError(f"overlapping or empty BSS at {address:08X}")
        headers.extend(SECTION.pack(label(f".bss.{address:08X}"), 8, ATTRIBUTES[".bss"], address,
                                    align(), size, 0, 0, 4 if address % 4 == 0 else 1, 0))
        layout.append((address, address + size, ".bss"))

    starts = [addr for addr, _, _ in layout]
    rows, first_global = symbol_rows(selected, sections)
    for name, address, size, info, kind in rows:
        index = 0xFFF1
        if kind:
            index = bisect_right(starts, address)
            if (not index or layout[index - 1][2] != kind
                    or not 0 < (4 if info == 0x10 else size) <= layout[index - 1][1] - address):
                raise ValueError(f"missing storage for ELF symbol {name}")
        symbols.extend(SYMBOL.pack(label(name), address, size, info, 0, index))

    string_index = len(layout) + 2
    headers.extend(SECTION.pack(label(".symtab"), 2, 0, 0, align(), len(symbols),
                                string_index, first_global, 4, SYMBOL.size))
    data.extend(symbols)
    headers.extend(SECTION.pack(label(".strtab"), 3, 0, 0, len(data), len(strings), 0, 0, 1, 0))
    data.extend(strings)
    # ET_EXEC, EM_MIPS, MIPS III with the O32 ABI. Section and symbol
    # names share the final string table.
    HEADER.pack_into(data, 0, b"\x7fELF\x01\x02\x01", 2, 8, 1, entry_point(selected), HEADER.size,
                     align(), MIPS_O32, HEADER.size, PROGRAM.size, count,
                     SECTION.size, string_index + 1, string_index)
    data.extend(headers)
    return bytes(data)


def load_elf(data, results, mapping):
    """Check all program bytes, including unnamed pools, before loading a sparse ELF."""
    selected = [r for r in results if r.passed]
    runs = ranges(selected, mapping)
    bss = sorted(bss_ranges(selected, mapping))
    count = len(runs)
    section_count = count + len(bss) + 3  # null, load runs, BSS, symbols, strings
    if len(data) < HEADER.size or not runs:
        raise ValueError("empty or incomplete rebuilt ELF")
    ident, kind, machine, version, entry, ph, sh, flags, *sizes = HEADER.unpack_from(data)
    if entry != entry_point(selected):
        raise ValueError("wrong rebuilt entry point")
    if (ident != b"\x7fELF\x01\x02\x01" + bytes(9)
            or (kind, machine, version, flags) != (2, 8, 1, MIPS_O32)
            or sizes != [HEADER.size, PROGRAM.size, count, SECTION.size, section_count, section_count - 1]
            or ph != HEADER.size or sh < ph + count * PROGRAM.size or sh % 4
            or sh + section_count * SECTION.size != len(data) or any(data[sh:sh+SECTION.size])):
        raise ValueError("invalid rebuilt ELF header or section count")

    def aligned(pos):
        limit = (pos + 3) & ~3
        if any(data[pos:limit]):
            raise ValueError(f"nonzero ELF alignment at {pos:#x}")
        return limit

    elf = ELFFile(BytesIO(data))
    sections = list(elf.iter_sections())
    image = {}
    end = ph + count * PROGRAM.size
    last = 0
    for i, (p, (addr, kind, expected)) in enumerate(zip(elf.iter_segments(), runs), 1):
        s = sections[i]
        size = len(expected)
        offset = aligned(end)
        align = 4 if addr % 4 == 0 else 1
        if (p["p_type"] != "PT_LOAD" or p["p_flags"] != FLAGS[kind]
                or p["p_vaddr"] != addr or p["p_paddr"] != addr & 0x1FFFFFFF
                or p["p_align"] != align or p["p_offset"] != offset or offset + size > sh
                or p["p_memsz"] != size or p["p_filesz"] != size
                or s["sh_type"] != "SHT_PROGBITS" or s.name != f"{kind}.{addr:08X}"
                or s["sh_flags"] != ATTRIBUTES[kind] or s["sh_addralign"] != align
                or s["sh_addr"] != addr or s["sh_offset"] != offset or s["sh_size"] != size
                or s["sh_link"] or s["sh_info"] or s["sh_entsize"]):
            raise ValueError(f"invalid rebuilt load range at {addr:08X}")
        image[addr] = p.data()
        if image[addr] != expected:
            raise ValueError(f"rebuilt {kind} bytes differ at {addr:08X}")
        end = offset + size
        last = addr + size

    # BSS has a verified extent and never contributes bytes to a load range.
    end = aligned(end)
    for i, (addr, size) in enumerate(bss, count + 1):
        s = sections[i]
        if (size <= 0 or addr < last or s.name != f".bss.{addr:08X}"
                or s["sh_type"] != "SHT_NOBITS" or s["sh_flags"] != ATTRIBUTES[".bss"]
                or s["sh_addr"] != addr or s["sh_size"] != size or s["sh_offset"] != end
                or s["sh_addralign"] != (4 if addr % 4 == 0 else 1)
                or s["sh_link"] or s["sh_info"] or s["sh_entsize"]):
            raise ValueError(f"invalid rebuilt BSS range at {addr:08X}")
        last = addr + size

    table, strings = sections[-2:]
    rows, first_global = symbol_rows(selected, mapping)
    if (table["sh_type"] != "SHT_SYMTAB" or table.name != ".symtab"
            or table["sh_offset"] != end or table["sh_link"] != section_count - 1
            or table["sh_entsize"] != SYMBOL.size or table["sh_info"] != first_global
            or table["sh_size"] != (len(rows) + 1) * SYMBOL.size or table["sh_addralign"] != 4
            or table["sh_flags"] or table["sh_addr"] or any(data[end:end + SYMBOL.size])
            or strings["sh_type"] != "SHT_STRTAB" or strings.name != ".strtab"
            or strings["sh_offset"] != end + table["sh_size"]
            or aligned(strings["sh_offset"] + strings["sh_size"]) != sh
            or strings["sh_flags"] or strings["sh_addr"] or strings["sh_addralign"] != 1
            or strings["sh_link"] or strings["sh_info"] or strings["sh_entsize"]):
        raise ValueError("invalid rebuilt string or symbol table")
    # The writer uses one string table, in section / symbol / table order.
    # Check that every byte belongs to a name, including the empty first entry.
    labels = strings.data()
    if not labels or labels[0]:
        raise ValueError("missing empty first ELF string")
    cursor = 1

    def label(offset, name):
        nonlocal cursor
        raw = name.encode("ascii") + b"\0"
        if offset != cursor or not labels.startswith(raw, cursor):
            raise ValueError(f"incorrect rebuilt label {name}")
        cursor += len(raw)

    for section in sections[1:-2]:
        label(section["sh_name"], section.name)
    for i, (name, address, size, info, kind) in enumerate(rows, 1):
        symbol = table.get_symbol(i)
        label(symbol["st_name"], name)
        binding = "STB_LOCAL" if info < 16 else "STB_GLOBAL"
        tag = SYMBOL_TYPES[info & 15]
        index = symbol["st_shndx"]
        if (symbol.name != name or symbol["st_value"] != address or symbol["st_size"] != size
                or data[table["sh_offset"] + i * SYMBOL.size + 13] != 0  # all of st_other
                or symbol["st_info"]["bind"] != binding or symbol["st_info"]["type"] != tag):
            raise ValueError(f"incorrect rebuilt symbol {name}")
        if kind is None and index == "SHN_ABS":
            continue
        if not kind or not isinstance(index, int) or not 0 < index < len(sections):
            raise ValueError(f"invalid section for {name}")
        home = sections[index]
        base = home["sh_addr"]
        if (home.name != f"{kind}.{base:08X}" or home["sh_flags"] != ATTRIBUTES[kind]
                or home["sh_type"] != ("SHT_NOBITS" if kind == ".bss" else "SHT_PROGBITS")
                or not base <= address < address + (4 if info == 0x10 else size) <= base + home["sh_size"]):
            raise ValueError(f"misplaced rebuilt symbol {name}")
    label(table["sh_name"], ".symtab")
    label(strings["sh_name"], ".strtab")
    if cursor != len(labels):
        raise ValueError("unused bytes in rebuilt ELF string table")
    return image


def verified_image(results, sections):
    return load_elf(build_elf(results, sections), results, sections)


def write_elf(path, results, sections):
    output_path(path)
    data = build_elf(results, sections)
    image = load_elf(data, results, sections)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        f.write(data)
    try:
        os.replace(f.name, path)
    finally:
        if os.path.exists(f.name):
            os.unlink(f.name)
    selected = [r for r in results if r.passed]
    code_size = sum(r.item.size for r in selected)
    objects = {obj for _, obj in object_rows(selected, sections)}
    bss = sum(size for _, size in bss_ranges(selected, sections))
    print(f"Built {path.name} with {len(image)} ranges, {code_size} code bytes and "
          f"{sum(map(len, image.values())) - code_size} initialized data bytes")
    print(f"Built {len(objects)} object symbols, including {sum(obj.section == '.bss' for obj in objects)} "
          f"in {bss} bytes of BSS layout with no load range")
    return image
