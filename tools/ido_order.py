"""Verify complete instruction ranges from the IDO relocatable linker.

PAL comparisons include the whole text, alignment and every mapped
initialized byte. Mod builds can reclaim verified zero tails between units.
"""
from bisect import bisect_right
from collections import defaultdict
from io import BytesIO
from struct import Struct

from elftools.elf.elffile import ELFFile
from rom import BOOT, MAIN_END, RAM_END
from sections import DATA_NAME, numeric_offset

WORD = Struct(">I")

# Each section has one origin, or the map places its pieces individually.
CONTIGUOUS = "contiguous sections"
ORDERED = "aligned pieces"
PROJECTED = "separately placed pieces"
# Wider links also span objects with missing data around them. Only the
# declared data extent of each input is meaningful in this comparison.
TEXT = "text with mapped data"


def _layout(check, elf, files, inputs, runs, sections, placement, *, mod=False):
    """Keep actual linker offsets and the number of mapped bytes at each one."""
    if placement not in (CONTIGUOUS, ORDERED, PROJECTED, TEXT):
        raise ValueError(f"unknown IDO placement {placement}")
    alignment = 4 if mod else 16
    if not runs or any((a | b) % alignment or b <= a for a, b in runs):
        raise ValueError("merged text bounds are not aligned")
    if any(b > a for (_, b), (a, _) in zip(runs, runs[1:])):
        raise ValueError("merged text runs overlap")
    if placement == TEXT:
        # Even with separate origins, each kind of storage must follow
        # input order. Two string prefixes can precede both numeric tails.
        for key in (".strings", ".rodata", ".data", ".bss"):
            limit = 0
            for path in files:
                if (path, key) in sections:
                    start, length = sections[path, key]
                    if start < limit:
                        raise ValueError(f"merged {key} out of order before {path}")
                    limit = start + length
    # Keep all text offsets from ld. The loader, main program and
    # library are separated only by the explicitly unmapped intervals.
    layout, mapped = {".text": []}, {}
    offset, run = 0, 0
    cursor, end = runs[run]
    for owner, obj in enumerate(inputs):
        part = obj.get_section_by_name(".text")
        if not part or not part.data_size:
            continue
        if cursor == end and run + 1 < len(runs):
            run += 1
            cursor, end = runs[run]
        size = part.data_size
        if mod:
            # One destination per input. The linker still sees its full
            # aligned section. Only verified zero alignment may be omitted.
            size = end - cursor
            if size <= 0 or ((size + 15) & ~15) != part.data_size:
                raise ValueError(f"wrong mod text extent in {files[owner]}")
            mapped[".text", offset] = size
        if cursor + size > end:
            raise ValueError(f"merged .text crosses boundary at {end:08X}")
        layout[".text"].append((offset, offset + part.data_size, cursor, owner))
        offset += part.data_size
        cursor += size
    if cursor != end or run + 1 != len(runs):
        raise ValueError("unexpected merged .text length")
    for key in (".rodata", ".data", ".bss"):
        offset = 0
        parts = []
        for owner, (f, obj) in enumerate(zip(files, inputs, strict=True)):
            part = obj.get_section_by_name(key)
            address, length = sections.get((f, key), (0, 0))
            if key == ".bss" and (f, key) in sections and not MAIN_END <= address < address + length <= RAM_END:
                raise ValueError(f"merged BSS outside RAM for {f}")
            numeric = 0
            if key == ".rodata" and (f, ".strings") in sections:
                first, prefix = sections[f, ".strings"]
                if part and 0 < prefix < part.data_size:
                    storage = defaultdict(dict)
                    check.static_procedures(obj, storage)
                    numeric = numeric_offset(prefix, address, part.data(), obj,
                                             obj.get_section_by_name(".symtab"), storage[key].keys())
                if first + (numeric or prefix) == address:
                    # IDO may align the numbers. Compare the zeros in front
                    # of them as part of the section.
                    address, length, numeric = first, address + length - first, 0
                elif placement == TEXT and numeric:
                    # An earlier split may have left two string pools
                    # together in PAL, with their numbers after both.
                    mapped[key, offset] = prefix
                    parts.append((offset, offset + numeric, first, owner))
                else:
                    raise ValueError(f"merged string prefix is not contiguous in {f}")
            size = (numeric + length + 15) & ~15
            if (part.data_size if part else 0) != size:
                raise ValueError(f"{f} unexpected {key} size in link")
            if size:
                if (key == ".bss" or placement in (CONTIGUOUS, ORDERED)) and address % 16:
                    raise ValueError(f"merged {key} unaligned before {f}")
                if parts:
                    lo, hi, previous, _ = parts[-1]
                    limit = previous + hi - lo
                    if placement == CONTIGUOUS and address != limit:
                        raise ValueError(f"merged {key} discontinuity before {f}")
                    if placement != TEXT and address < limit:
                        raise ValueError(f"merged {key} out of order before {f}")
                mapped[key, offset + numeric] = length
                parts.append((offset + numeric, offset + size, address, owner))
                offset += size
        if parts:
            # Check for overlap between string prefixes and numeric tails.
            if placement == TEXT and key == ".rodata":
                limit = 0
                for lo, _, base, _ in sorted(parts, key=lambda p: p[2]):
                    if base < limit:
                        raise ValueError(f"merged {key} mapped ranges overlap")
                    limit = base + mapped[key, lo]
            layout[key] = parts
    for name in (".text", ".rodata", ".data", ".bss"):
        sec = elf.get_section_by_name(name)
        size = layout[name][-1][1] if name in layout else 0
        if (sec.data_size if sec else 0) != size:
            raise ValueError(f"unexpected merged {name} length")
        if size and (sec["sh_type"] == "SHT_NOBITS") != (name == ".bss"):
            raise ValueError(f"wrong merged {name} section type")
    return layout, mapped


def _symbols(check, elf, inputs, layout, mapped):
    """Check IDO's public ELF and private ECOFF symbols after ld -r.

    A symbol can move without changing a single instruction if nothing
    references it. A split literal pool has two distinct address ranges.
    """
    pieces = defaultdict(list)
    for key, spans in layout.items():
        for lo, hi, addr, owner in spans:
            pieces[owner, key].append((lo, lo + mapped.get((key, lo), hi - lo), addr))

    def locate(owner, section, name, offset, size):
        spans = pieces[owner, section]
        if spans:
            pos = spans[0][0] + offset
            for lo, hi, addr in spans:
                if lo <= pos < pos + max(size, 1) <= hi:
                    return pos, addr + pos - lo
        raise ValueError(f"merged {name} lies outside the mapped {section}")

    linked = {}
    for symbol in elf.get_section_by_name(".symtab").iter_symbols():
        if symbol["st_info"]["bind"] == "STB_GLOBAL" and symbol["st_shndx"] != "SHN_UNDEF":
            if symbol.name in linked:
                raise ValueError(f"merged duplicate definition of {symbol.name}")
            linked[symbol.name] = symbol
    functions, storage = {}, defaultdict(dict)
    for owner, obj in enumerate(inputs):
        for sym in obj.get_section_by_name(".symtab").iter_symbols():
            index, name = sym["st_shndx"], sym.name
            if sym["st_info"]["bind"] != "STB_GLOBAL" or index == "SHN_UNDEF":
                continue
            key = obj.get_section(index).name if isinstance(index, int) else index
            pos, _ = locate(owner, key, name, sym["st_value"], sym["st_size"])
            actual = linked.pop(name, None)
            if (actual is None or not isinstance(actual["st_shndx"], int) or actual["st_value"] != pos
                    or elf.get_section(actual["st_shndx"]).name != key):
                raise ValueError(f"merged {name} was moved or defined twice")
        labels = defaultdict(dict)
        for name, (offset, size) in check.static_procedures(obj, labels).items():
            if name in functions:
                raise ValueError(f"merged duplicate private procedure {name}")
            pos, _ = locate(owner, ".text", name, offset, size)
            functions[name] = pos, size
        for key, names in labels.items():
            for offset, name in names.items():
                # ECOFF has offsets only. Check lengths in the compiler listing.
                pos, address = locate(owner, key, name, offset, 1)
                label = DATA_NAME.fullmatch(name)
                if label and int(label[1], 16) != address:
                    raise ValueError(f"merged private {name} at {address:08X}")
                storage[key][pos] = name
    if linked:
        raise ValueError(f"merged output has unexpected export {min(linked)}")
    labels = defaultdict(dict)
    if check.static_procedures(elf, labels) != functions:
        raise ValueError("merged private procedures changed")
    if labels != storage:
        raise ValueError("merged private objects changed")


def _relocate(elf, layout, imports, *, mod_labels=None):
    """Resolve the four MIPS relocation kinds used by these links."""
    data = {k: bytearray(elf.get_section_by_name(k).data()) for k in layout if k != ".bss"}
    symtab = elf.get_section_by_name(".symtab")

    def address(index, addend, owner=None):
        sym = symtab.get_symbol(index)
        section = sym["st_shndx"]
        if section == "SHN_UNDEF":
            if sym.name not in imports:
                raise ValueError(f"unknown IDO link import {sym.name}")
            return imports[sym.name] + addend
        if not isinstance(section, int):
            raise ValueError(f"unexpected IDO link symbol {sym.name}")
        name = elf.get_section(section).name
        # IDO puts a section number in st_value for section symbols.
        # A named object's addend can point one past its end. Locate the
        # object first, so that the limit of the Pak buffer stays at
        # 80197D60 even though debug_io follows it in the merged BSS.
        parts = layout.get(name, ())
        if sym["st_info"]["type"] == "STT_SECTION":
            # The addend counts from the start of the private object's own
            # section and can lie outside, as the limit of an array does.
            parts = [p for p in parts if p[3] == owner]
            if parts:
                lo, _, base, _ = parts[bisect_right([p[0] for p in parts[1:]], addend)]
                return (base + addend - lo) & 0xFFFFFFFF
        offset = sym["st_value"]
        for lo, hi, base, _ in parts:
            if lo <= offset < hi:
                return base + offset - lo + addend
        raise ValueError(f"outside merged {name} at {offset:#x}")

    for rel in elf.iter_sections():
        if rel["sh_type"] == "SHT_RELA":
            raise ValueError("unexpected RELA in IDO output")
        if rel["sh_type"] != "SHT_REL":
            continue
        name = elf.get_section(rel["sh_info"]).name
        blob = data[name]
        starts = [p[0] for p in layout[name]]
        pending = {}
        uppers = {}
        for record in rel.iter_relocations():
            pos, kind, symbol = record["r_offset"], record["r_info_type"], record["r_info_sym"]
            word, = WORD.unpack_from(blob, pos)
            owner = layout[name][bisect_right(starts, pos) - 1][3]
            if kind == 2:  # R_MIPS_32
                word = address(symbol, word, owner)
            elif kind == 4:  # R_MIPS_26
                target = address(symbol, (word & 0x03FFFFFF) << 2, owner)
                word = (word & 0xFC000000) | ((target >> 2) & 0x03FFFFFF)
            elif kind == 5:  # R_MIPS_HI16
                pending.setdefault(symbol, []).append((pos, word))
                continue
            elif kind == 6:  # R_MIPS_LO16
                pairs = pending.pop(symbol, [])
                low = (word & 0x7FFF) - (word & 0x8000)
                # Several instructions may use one high half. The stores
                # of the two words of D_80197CE0 have separate LO16 records.
                if not pairs:
                    # One LUI may feed several stores to a local array. The
                    # first pair gives the section addend and the register.
                    # Later lows must still use that relocated upper half.
                    if symtab.get_symbol(symbol)["st_info"]["type"] == "STT_SECTION":
                        key = (symbol, word >> 21 & 31)
                        if key not in uppers:
                            raise ValueError("missing high addend for merged section")
                        high, fixed = uppers[key]
                        target = address(symbol, (high << 16) + low, owner)
                        if ((target + 0x8000) >> 16) & 0xFFFF != fixed:
                            raise ValueError("inconsistent shared high addend for merged section")
                    else:
                        target = address(symbol, low, owner)
                for at, high in pairs:
                    target = address(symbol, ((high & 0xFFFF) << 16) + low, owner)
                    upper = ((target + 0x8000) >> 16) & 0xFFFF
                    if high >> 26 == 15:  # lui rt, %hi(symbol)
                        uppers[symbol, high >> 16 & 31] = high & 0xFFFF, upper
                    WORD.pack_into(blob, at, (high & 0xFFFF0000) | upper)
                word = (word & 0xFFFF0000) | (target & 0xFFFF)
            else:
                raise ValueError(f"unexpected IDO link relocation {kind}")
            WORD.pack_into(blob, pos, word)
        if pending:
            raise ValueError("unpaired high relocation in merged link")
    # Nothing in this link may refer to an exported variable, so that its
    # position would show in no instruction. Its name states the address.
    for index, sym in enumerate(symtab.iter_symbols()):
        label = DATA_NAME.fullmatch(sym.name)
        if label and isinstance(sym["st_shndx"], int):
            expected = int(label[1], 16)
            if mod_labels and elf.get_section(sym["st_shndx"]).name == ".text":
                expected = mod_labels.get(sym.name, expected)
            if address(index, 0) != expected:
                raise ValueError(f"merged {sym.name} lies at {address(index, 0):08X}")
    return data


def placed(check, elf, files, objects, runs, sections, imports, placement, *, mod_labels=None):
    """Relocate IDO's output. With mod labels, runs give one destination per object."""
    if elf["e_type"] != "ET_REL":
        raise ValueError("expected an IDO relocatable object")
    inputs = [ELFFile(BytesIO(obj)) for obj in objects]
    layout, mapped = _layout(check, elf, files, inputs, runs, sections, placement,
                             mod=mod_labels is not None)
    _symbols(check, elf, inputs, layout, mapped)
    for name, blob in _relocate(elf, layout, imports, mod_labels=mod_labels).items():
        for lo, hi, addr, owner in layout[name]:
            if placement == TEXT and (name, lo) in mapped:
                # Never borrow bytes from the next object to explain IDO's
                # trailing zeros. No PAL storage is claimed for this tail.
                stop = lo + mapped[name, lo]
                if any(blob[stop:hi]):
                    raise ValueError(f"merged {name} has nonzero unmapped bytes at {addr:08X}")
                hi = stop
            yield files[owner], name, addr, bytes(blob[lo:hi])


def verify(check, elf, files, objects, start, end, sections, imports, memory, *, placement=ORDERED):
    for _, name, addr, data in placed(check, elf, files, objects, [(start, end)], sections, imports, placement):
        expected = memory[addr - BOOT:addr - BOOT + len(data)]
        problem = check.byte_difference(f"merged {name}", addr, data, expected)
        if problem:
            raise ValueError(problem)
