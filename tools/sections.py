"""Verify the address maps and storage associated with PAL translation units."""
from functools import lru_cache
from typing import NamedTuple
import re
import struct
from rom import BOOT, BOOT_DATA, MAIN, MAIN_END, CODE_END
from rabbitizer import Instruction

WORD = struct.Struct(">I")
# Address formation (addiu) touches no bytes. The other widths are those
# of the integer and floating-point loads and stores in the IDO profiles.
LOAD = {0x09: 0, 0x20: 1, 0x21: 2, 0x23: 4, 0x24: 1, 0x25: 2,
        0x27: 4, 0x31: 4, 0x35: 8, 0x37: 8}
ACCESS = {**LOAD, 0x28: 1, 0x29: 2, 0x2B: 4, 0x39: 4, 0x3D: 8, 0x3F: 8}
DATA_NAME = re.compile(r"D_([0-9A-Fa-f]{8})(?:_([A-Za-z]\w*))?")


def linker_addresses(rows, memory, items=None):
    """Verify linker symbols, including coincident endpoints, against PAL."""
    if items is None:
        from check import INDEX, inventory, read_table
        items, _ = inventory(read_table(INDEX))
    data = {}
    seen = set()
    for row in rows:
        name = row["symbol"]
        hi, lo = int(row["hi"], 16), int(row["lo"], 16)
        form = row.get("form", "addiu")
        if (form not in ("addiu", "lw", "addu/lw")
                or not BOOT <= hi < lo < CODE_END or (hi | lo) & 3 or name in data or (hi, lo) in seen
                or not any(f.address <= hi < lo < f.address + f.size for f in items.values())):
            raise ValueError(f"invalid linker address for {name}")
        seen.add((hi, lo))
        opcodes = (9,) if form == "addiu" else (0x23,)
        data[name] = address_pair(name, hi, lo, memory, opcodes, indexed=form == "addu/lw")
    return data


def address_pair(name, hi, lo, memory, opcodes=(9,), *, indexed=False):
    """Recover the address formed by the high and low immediates of a pair."""
    upper, = WORD.unpack_from(memory, hi - BOOT)
    lower, = WORD.unpack_from(memory, lo - BOOT)
    register = (upper >> 16) & 31
    low, = struct.unpack_from(">h", memory, lo - BOOT + 2)
    value = (((upper & 0xFFFF) << 16) + low) & 0xFFFFFFFF
    address = DATA_NAME.fullmatch(name)
    if (upper >> 21 != 0x0F << 5 or not register or lower >> 26 not in opcodes
            or (lower >> 21) & 31 != register or not address
            or address[1] != f"{value:08X}"):
        raise ValueError(f"invalid linker address for {name} at {hi:08X}/{lo:08X}")
    if indexed:
        # LUI base, ADDU base,base,index, LW value,low(base). Only the
        # table base is named. The slot offset comes from the index.
        add, = WORD.unpack_from(memory, hi + 4 - BOOT)
        index = (add >> 16) & 31
        if (lo != hi + 8 or index in (0, register)
                or add != (register << 21 | index << 16 | register << 11 | 0x21)):
            raise ValueError(f"invalid linker address for {name}, wrong indexed load")
        return value
    for pc in range(hi + 4, lo, 4):
        word, = WORD.unpack_from(memory, pc - BOOT)
        insn = Instruction(word, pc)
        # A load in the delay slot of jr ra still uses this register
        # before returning. Nothing beyond the slot belongs to that path.
        if word == 0x03E00008 and pc + 4 == lo:
            continue
        if (insn.isFunctionCall() or insn.isJump() or insn.isUnconditionalBranch()
                or (insn.modifiesRd() and insn.rd.value == register)
                or (insn.modifiesRs() and insn.rs.value == register)
                or (insn.modifiesRt() and insn.rt.value == register)):
            raise ValueError(f"invalid linker address for {name}, register changed at {pc:08X}")
    return value


class SectionMap(dict):
    """Keep internal alignment separate from the byte ranges used for linking."""

    def __init__(self):
        super().__init__()
        self.padding = None
        self.buffers = {}
        self.buffer_units = {}
        self.verified_buffers = {}
        self.data_units = {}
        self.data_kinds = {}
        self.data_names = {}
        self.data_sites = {}
        self.data_words = {}
        self.verified_data = {}
        self.entrypoints = None


def bss_layout(sections, gaps, symbols):
    """Check all BSS owners, including the space between adjacent objects."""
    ranges = sorted((address, size, path) for (path, key), (address, size) in sections.items()
                    if key == ".bss")
    cursor = MAIN_END
    found = []
    for address, size, path in ranges:
        if address % 16:
            raise ValueError(f"unaligned BSS origin {address:08X} in {path}")
        if address < cursor or size <= 0:
            raise ValueError(f"invalid BSS range in {path}")
        # A longer gap is recorded from the last named byte's end. Keep
        # any alignment it contains visible, without assigning it an owner.
        if address != ((cursor + 15) & ~15):
            found.append((cursor, address - cursor))
        cursor = address + size
    if symbols.get("D_80198010") != cursor:
        raise ValueError(f"BSS ends at {cursor:08X} instead of the level load address")
    expected = [(int(r["vram"], 16), int(r["size"])) for r in gaps]
    if found != expected:
        actual = ", ".join(f"{a:08X}+{n}" for a, n in found)
        raise ValueError(f"unassigned BSS ranges differ, found {actual}")
    return len(found), sum(n for _, n in found)


def mapping(rows, switches, items, memory, alignment=None, asm_units=None, buffers=(), data_units=(),
            *, mod=False):
    """Reject ambiguous, overlapping and out-of-image maps before compiling."""
    files = {item.file for item in items.values()}
    # A separate BSS unit needs a pointer and a size from a real task
    # descriptor for every byte. It has no item, code or initial values.
    standalone = {row["storage"] for row in buffers} - files
    initialized = {row["storage"] for row in data_units}
    if initialized & (standalone | files | {row["file"] for row in buffers}):
        raise ValueError("a data-only file cannot also contain code or task buffers")
    loaders = {item.file for item in items.values() if BOOT <= item.address < BOOT_DATA}
    sections = SectionMap()
    ranges = []
    end = BOOT + len(memory)
    for row in rows:
        path, kind = key = row["file"], row["section"]
        origin, size = int(row["vram"], 16), int(row["size"])
        if key in sections:
            raise ValueError(f"duplicate mapping for {path} {kind}")
        if path.endswith(".s"):
            if asm_units is None:
                from assembly import INDEX, inventory
                from check import read_table
                _, asm_units = inventory(items, read_table(INDEX))
            if path not in asm_units or kind != ".rodata" or (origin | size) % 4:
                raise ValueError(f"unknown assembly mapping for {path} {kind}")
        elif path in initialized:
            if (kind not in (".data", ".rodata") or path in sections.data_kinds
                    or not re.fullmatch(r"src/(?:\w+/)*\w+\.c", path)):
                raise ValueError(f"invalid data-only file {path} {kind}")
            sections.data_kinds[path] = kind
        elif path in standalone:
            if kind != ".bss" or not re.fullmatch(r"src/(?:\w+/)*\w+\.c", path):
                raise ValueError(f"invalid buffer unit {path} {kind}")
        elif path not in files or kind not in (".rodata", ".strings", ".data", ".bss"):
            raise ValueError(f"unknown mapping for {path} {kind}")
        if kind == ".bss":
            lo, hi = end, 0x80400000
        elif path in loaders:
            lo, hi = BOOT_DATA, MAIN
        else:
            lo, hi = CODE_END, end
        if not lo <= origin < origin + size <= hi:
            raise ValueError(f"invalid mapped range for {path} {kind}")
        sections[key] = origin, size
        ranges.append((origin, origin + size, path, kind))
    ranges.sort()
    for prev, current in zip(ranges, ranges[1:]):
        if current[0] < prev[1]:
            raise ValueError(f"overlapping sections {prev[2]} and {current[2]}")
    for (path, kind), (addr, size) in sections.items():
        if kind == ".strings":
            pool = sections.get((path, ".rodata"))
            if (not pool or addr + size > pool[0] or (addr | size | pool[0]) & 3
                    or memory[addr - BOOT + size - 1]):
                raise ValueError(f"invalid string prefix in {path}")

    # A pointer and byte count in a task descriptor independently bound
    # a named buffer, even inside another object's BSS. Read both from PAL.
    for row in buffers:
        file, field, owner = row["file"], int(row["field"], 16), row["storage"]
        start, length = sections.get((file, ".data"), (0, 0))
        if field % 4 or not start <= field < field + 8 <= start + length or field in sections.buffers:
            raise ValueError(f"invalid buffer field {field:08X} in {file}")
        address, size = struct.unpack_from(">II", memory, field - BOOT)
        start, length = sections.get((owner, ".bss"), (0, 0))
        if not start <= address < address + size <= start + length:
            raise ValueError(f"invalid buffer bounds {address:08X} in {owner}")
        sections.buffers[field] = (owner, address, size)

    for file in sorted(standalone):
        base, length = sections[file, ".bss"]
        cursor = base
        for address, size in sorted({(a, n) for owner, a, n in sections.buffers.values() if owner == file}):
            if address != cursor:
                raise ValueError(f"invalid buffer coverage in {file}")
            cursor += size
        if cursor != base + length:
            raise ValueError(f"invalid buffer coverage in {file}")
        sections.buffer_units[file] = {r["file"] for r in buffers if r["storage"] == file}

    # A separate initialized fragment needs a real instruction pair
    # inside a named user. Check the original here and the relocations
    # of the rebuilt caller during instruction comparison.
    if data_units and asm_units is None:
        from assembly import INDEX, inventory
        from check import read_table
        _, asm_units = inventory(items, read_table(INDEX))
    asm_ids = {i.id for unit in (asm_units or {}).values() for i in unit}
    seen = set()
    for row in data_units:
        file, symbol = row["storage"], row["symbol"]
        user = items.get(row["id"])
        if row.get("word"):
            # A bounded, otherwise unused scalar must have independently
            # addressed neighbors. Check their extents in the compiled file.
            word = row["word"]
            if (not re.fullmatch(r"D_[0-9A-F]{8}", symbol) or row["id"] or row["hi"] or row["lo"]
                    or not re.fullmatch(r"0x[0-9A-F]{8}", word) or symbol in sections.data_words):
                raise ValueError(f"invalid bounded word {symbol}")
            addr = int(symbol[2:], 16)
            base, length = sections.get((file, ".data"), (0, 0))
            if (addr % 4 or not base < addr < addr + 4 < base + length
                    or WORD.unpack_from(memory, addr - BOOT)[0] != int(word, 16)):
                raise ValueError(f"wrong bounded word {symbol}")
            sections.data_words[symbol] = file
            continue
        # A mod keeps the definitions even if the last use is edited out.
        # The input objects supply the live relocations in that build.
        sections.data_names.setdefault(file, set()).add(symbol)
        if mod:
            match = DATA_NAME.fullmatch(symbol)
            base, length = sections.get((file, sections.data_kinds.get(file)), (0, 0))
            if not match or match[2] or not base <= int(match[1], 16) < base + length:
                raise ValueError(f"invalid data definition {symbol} in {file}")
            sections.data_units.setdefault(file, set())
            continue
        hi, lo = int(row["hi"], 16), int(row["lo"], 16)
        match = DATA_NAME.fullmatch(symbol)
        if (not user or user.id in asm_ids or not match or match[2]
                or not user.address <= hi < lo < user.address + user.size
                or (hi | lo) % 4 or (hi, lo) in seen):
            raise ValueError(f"invalid data reference {hi:08X}/{lo:08X} in {row['id']}")
        seen.add((hi, lo))
        address = address_pair(symbol, hi, lo, memory, ACCESS)
        lower, = WORD.unpack_from(memory, lo - BOOT)
        width = ACCESS[lower >> 26]
        kind = sections.data_kinds.get(file)
        if kind == ".rodata" and lower >> 26 not in LOAD:
            raise ValueError(f"store to read-only {symbol}")
        base, length = sections.get((file, kind), (0, 0))
        if not base <= address < address + max(width, 1) <= base + length:
            raise ValueError(f"{symbol} outside mapped data in {file}")
        sections.data_units.setdefault(file, set()).add(user.file)
        sections.data_sites.setdefault(user.id, []).append((hi - user.address, lo - user.address, file, symbol))

    if set(sections.data_units) != initialized:
        raise ValueError("initialized storage needs a direct CPU reference")

    # Consecutive tables can belong to the same switch statement's function.
    # Derive sizes from the PAL bounds, never from a run of code pointers.
    previous = CODE_END
    for row in switches:
        item = items[row["id"]]
        bound, load, addr = (int(row[k], 16) for k in ("bound", "load", "vram"))
        count = int(row["words"])
        stop = addr + count * 4
        if not (item.address <= bound < load < item.address + item.size
                and previous <= addr < stop <= end and not (bound | load | addr) & 3):
            raise ValueError(f"invalid switch range for {item.id}")
        check, = WORD.unpack_from(memory, bound - BOOT)
        read, = WORD.unpack_from(memory, load - BOOT)
        if (check >> 26 != 0x0B or check & 0xFFFF != count
                or read >> 26 != 0x23 or (read ^ addr) & 0xFFFF):
            raise ValueError(f"invalid switch bound or load at {load:08X}")
        for pos in range(addr, stop, 4):
            target, = WORD.unpack_from(memory, pos - BOOT)
            if target % 4 or not item.address <= target < item.address + item.size:
                raise ValueError(f"nonlocal switch target at {pos:08X}")
        pool = sections.get((item.file, ".rodata"))
        if pool and not pool[0] <= addr < stop <= pool[0] + pool[1]:
            raise ValueError(f"switch outside mapped pool in {item.file}")
        for start, finish, path, kind in ranges:
            if start < stop and addr < finish and not (
                    kind == ".rodata" and path == item.file and start <= addr < stop <= finish):
                raise ValueError(f"mapping at {start:08X} conflicts with switch at {addr:08X}")
        sections[item.file, f".switch.{item.address:08X}.{addr:08X}"] = addr, count * 4
        previous = stop
    if alignment is not None:
        sections.padding = {}
        for row in alignment:
            file, name = key = row["file"], row["section"]
            if name not in (".data", ".bss") or key not in sections or key in sections.padding:
                raise ValueError(f"invalid alignment row for {file} {name}")
            origin, size = sections[key]
            pads = []
            last = origin
            for entry in row["padding"].split():
                start, length = entry.split("+")
                addr, count = int(start, 16), int(length)
                if not (last < addr < addr + count < origin + size and count < 8):
                    raise ValueError(f"invalid alignment at {entry} in {file}")
                pads.append((addr, count))
                last = addr + count
            if not pads:
                raise ValueError(f"empty alignment row for {file}")
            sections.padding[key] = pads
    return sections


def byte_difference(label, origin, actual, expected):
    """Report the first differing byte of an already bounded range."""
    if actual == expected:
        return ""
    for pos, (got, want) in enumerate(zip(actual, expected)):
        if got != want:
            return f"{label} differs at {origin + pos:08X} (PAL {want:02X}, compiled {got:02X})"
    return f"{label} length differs at {origin:08X}"


def numeric_offset(size, origin, data, elf, symtab, statics):
    """ELF byte position of the numeric tail after a separately mapped string prefix."""
    if not size % 8 or origin % 8 or data[size:size+4] != bytes(4):
        return size
    # A zero can be the first entry of an array. IDO records private
    # objects in ECOFF, global ones in the ELF symbol table. Prefer their
    # actual offsets over the addends of possibly one-based accesses.
    pool = elf.get_section_index(".rodata")
    objects = statics | {s["st_value"] for s in symtab.iter_symbols()
                         if s["st_shndx"] == pool and s["st_info"]["type"] == "STT_OBJECT"}
    if size in objects:
        return size
    # Anonymous doubles have no object symbol. Look for an eight-byte
    # load from the aligned location before treating the zero as padding.
    # IDO also uses two loads for integer arguments or a MIPS I FP pair.
    text = elf.get_section_index(".text")
    code = elf.get_section(text).data()
    aligned = size + 4 in objects
    pairs = set()
    for section in elf.iter_sections():
        if section["sh_type"] != "SHT_REL" or section["sh_info"] not in (pool, text):
            continue
        for r in section.iter_relocations():
            if section["sh_info"] == pool:
                if r["r_offset"] == size:
                    return size
                continue
            if r["r_info_type"] != 6 or symtab.get_symbol(r["r_info_sym"]).name != ".rodata":
                continue
            insn, = WORD.unpack_from(code, r["r_offset"])
            if insn >> 26 in (0x35, 0x37) and insn & 0xFFFF == size + 4:  # ldc1, ld
                aligned = True
            if insn >> 26 in (0x23, 0x31) and insn & 0xFFFF in (size + 4, size + 8):
                pairs.add((r["r_offset"], insn >> 21, (insn >> 16) & 31, insn & 0xFFFF))
    for pc, op_base, reg, pos in pairs:
        # Big endian words go into a2/a3, but the high word of an FP
        # pair goes in the odd register in 32-bit FP mode.
        if pos == size + 4 and reg % 2 == (op_base >> 5 == 0x31):
            if (pc + 4, op_base, reg ^ 1, pos + 4) in pairs:
                aligned = True
    if aligned:
        return size + 4
    return size


def literal_region(file, sections, pos, offset, *, pointer=False, bias=0):
    """Return PAL base minus ELF offset, and the ELF limits of this region."""
    prefix = sections.get((file, ".strings"))
    # A pointer just past the last string still belongs to the prefix.
    # An indexed numeric load can instead use a one-based subscript.
    if prefix and ((pos < prefix[1] and pos + bias < offset) or (pointer and pos == prefix[1])):
        return prefix[0], 0, prefix[1]
    origin, size = sections[file, ".rodata"]
    if prefix and pos + bias < offset:
        raise ValueError("literal in string alignment gap")
    return origin - offset, offset, offset + size


def initialized_data(file, elf, symtab, sections, extents, numeric_start, image_end,
                     symbols, entries, callbacks):
    """Relocate IDO pointer initializers and report any dependency on the numeric pool."""
    data = bytearray(elf.get_section_by_name(".data").data())
    index = elf.get_section_index(".data")
    origin, size = sections[file, ".data"]
    objects = extents[".data"]
    buffers = getattr(sections, "buffers", {})
    needs_pool = False
    used = set()
    for sec in elf.iter_sections():
        if sec["sh_type"] not in ("SHT_REL", "SHT_RELA") or sec["sh_info"] != index:
            continue
        if sec["sh_type"] != "SHT_REL":
            raise ValueError("unsupported relocations in .data")
        for r in sec.iter_relocations():
            at = r["r_offset"]
            sym = symtab.get_symbol(r["r_info_sym"])
            if at % 4 or at in used or at + 4 > size or r["r_info_type"] != 2:
                raise ValueError("invalid initializer relocation in .data")
            used.add(at)
            pos, = WORD.unpack_from(data, at)
            kind = sym["st_info"]["type"]
            storage = sym["st_shndx"]
            if kind == "STT_OBJECT" and storage == index:
                # The encoded addend is object-relative. C permits a
                # pointer just past the last element of an array.
                if pos > objects[sym["st_value"]]:
                    raise ValueError("pointer outside mapped object in .data")
                address = origin + sym["st_value"] + pos
            elif kind == "STT_SECTION" and storage in (index, elf.get_section_index(".bss")):
                # Private arrays use section-relative addends. Accept the
                # exclusive end too, but never storage outside the map.
                name = elf.get_section(storage).name
                if not any(start <= pos <= start + length for start, length in extents[name].items()):
                    raise ValueError(f"pointer outside mapped object in {name}")
                address = sections[file, name][0] + pos
            elif kind in ("STT_SECTION", "STT_OBJECT") and storage == elf.get_section_index(".rodata"):
                if (file, ".rodata") not in sections:
                    raise ValueError("unmapped initializer target in .rodata")
                constants = extents[".rodata"]
                if kind == "STT_OBJECT":
                    target = sym["st_value"]
                    if pos > constants[target]:
                        raise ValueError("pointer outside mapped object in .rodata")
                    pos += target
                else:
                    target = pos
                # Choose the pool by the named object before applying its
                # addend. For a section relocation a private constant can
                # begin at the same offset as the end of the last string.
                base, low, end = literal_region(file, sections, target, numeric_start,
                    pointer=kind == "STT_SECTION" and pos not in constants)
                if not low <= pos <= end:
                    raise ValueError("pointer outside mapped literals")
                # An anonymous literal at the end of the string prefix can
                # also be a second string omitted from the map.
                needs_pool |= low == numeric_start or (kind == "STT_SECTION" and pos == end)
                address = base + pos
            elif kind == "STT_OBJECT" and storage == elf.get_section_index(".bss"):
                # The graphics task holds direct pointers to its work buffers.
                # check_storage verifies the named definitions and their bounds.
                target = sections.get((file, ".bss"))
                if not target or pos or sym.name != f"D_{target[0] + sym['st_value']:08X}":
                    raise ValueError("invalid .bss initializer target in .data")
                address = target[0] + sym["st_value"]
            elif kind in ("STT_SECTION", "STT_FUNC") and storage == elf.get_section_index(".text"):
                # Private callbacks have a section addend, exported ones
                # have their own symbol. Both must identify a listed entry.
                target = pos if kind == "STT_SECTION" else sym["st_value"]
                if target not in entries or (kind == "STT_FUNC" and pos):
                    raise ValueError("invalid callback in .data")
                address = entries[target]
                callbacks.add(target)
            elif storage == "SHN_UNDEF" and kind == "STT_FUNC":
                # The inventory registers both the C name and the fixed ID
                # of each entry. A linker address or an interior pointer is
                # insufficient, even when its value matches the image.
                address = symbols.get(sym.name) if symbols else None
                if (pos or address is None or address % 4 or not MAIN <= address < CODE_END
                        or symbols.get(f"func_{address:08X}") != address):
                    raise ValueError(f"invalid callback in .data: {sym.name}")
                # The original index establishes identity. An edited build
                # can put that same function at a different entry point.
                if getattr(sections, "entrypoints", None) is not None:
                    address = sections.entrypoints.get(sym.name)
                    if address is None or address % 4 or not MAIN <= address < CODE_END:
                        raise ValueError(f"missing relocated callback in .data: {sym.name}")
            elif storage == "SHN_UNDEF" and kind in ("STT_NOTYPE", "STT_OBJECT"):
                # Only named buffers with independently checked bounds can
                # start partway through another file's BSS.
                match = DATA_NAME.fullmatch(sym.name)
                if not match or match[2] or pos:
                    raise ValueError("invalid initializer symbol in .data")
                address = int(match[1], 16)
                if address >= image_end:
                    target = buffers.get(origin + at)
                    if kind != "STT_OBJECT" or not target or target[0] == file or target[1] != address:
                        raise ValueError("invalid initializer target in .data")
                elif address < CODE_END or any(path == file and start <= address < start + length
                                               for (path, _), (start, length) in sections.items()):
                    raise ValueError("invalid initializer target in .data")
            else:
                raise ValueError("invalid initializer relocation in .data")
            WORD.pack_into(data, at, address)
    for field in buffers:
        if origin <= field < origin + size and field - origin not in used:
            raise ValueError(f"missing buffer relocation at {field:08X}")
    return data, needs_pool


@lru_cache(maxsize=1)
def direct_accesses(code):
    """Find adjacent lui and memory operations, including those in other units."""
    found = {}
    before = upper = 0
    instructions = memoryview(code)[:min(len(code), CODE_END - BOOT) & ~3]
    for i, (word,) in enumerate(WORD.iter_unpack(instructions)):
        if upper >> 21 == 0x0F << 5 and ACCESS.get(word >> 26):
            reg = upper >> 16 & 31
            if reg and word >> 21 & 31 == reg and not Instruction(before).hasDelaySlot():
                address = ((upper << 16) + (word & 65535) - ((word >> 15 & 1) << 16)) & 0xFFFFFFFF
                found.setdefault(address, BOOT + 4 * i)
        before, upper = upper, word
    return found


def indexed_access(pos, width, stride, first, end):
    """Allow one stride of bias for a one-based index, in its actual direction."""
    return first - max(0, stride) <= pos <= end - width - min(0, stride)


def private_bss_targets(elf, table):
    """Section offsets, access widths and index steps for private BSS."""
    bss = elf.get_section_index(".bss")
    symbols = {i for i, s in enumerate(table.iter_symbols())
               if s["st_shndx"] == bss and s["st_info"]["type"] == "STT_SECTION"}
    for section in elf.iter_sections():
        if section["sh_type"] != "SHT_REL":
            continue
        data = elf.get_section(section["sh_info"]).data()
        pending, registers = [], {}
        for record in section.iter_relocations():
            if record["r_info_sym"] not in symbols:
                continue
            pos, kind = record["r_offset"], record["r_info_type"]
            word, = WORD.unpack_from(data, pos)
            half = (word & 32767) - (word & 32768)
            if kind == 2:  # R_MIPS_32, including an end pointer
                yield word, 0, 0
            elif kind == 5:  # R_MIPS_HI16
                pending.append((pos, half << 16))
            elif kind == 6:  # R_MIPS_LO16
                # Several highs can share one low. A later load or store
                # can also reuse the high already in its base register.
                base = word >> 21 & 31
                if not pending and base in registers:
                    pending.append(registers[base])
                width = ACCESS.get(word >> 26, 0)
                for at, high in pending:
                    upper, = WORD.unpack_from(data, at)
                    registers[upper >> 16 & 31] = at, high
                    yield high + half, width, index_stride(data, at, pos, width)
                pending.clear()


def check_gaps(file, name, origin, size, objects, memory, padding):
    """A missing definition can leave an aligned neighbour at its old address."""
    end = 0
    gaps = []
    for offset, length in sorted(objects.items()):
        if offset > end:
            gaps.append((origin + end, offset - end))
            reads = direct_accesses(bytes(memory))
            for address in range(origin + end, origin + offset):
                if address in reads:
                    raise ValueError(f"access to {name} padding at {address:08X} from {reads[address]:08X}")
        end = offset + length
    if end != size:
        raise ValueError(f"{name} size differs in {file}, objects end at {origin + end:08X}")
    if padding is not None and gaps != padding.get((file, name), []):
        actual = " ".join(f"0x{addr:08X}+{count}" for addr, count in gaps) or "none"
        raise ValueError(f"{name} alignment differs in {file}, found {actual}")


class DataObject(NamedTuple):
    name: str
    address: int
    size: int
    section: str
    local: bool


def check_buffers(file, elf, sections):
    """Match all public BSS extents to the descriptors. Credit no functions."""
    origin, length = sections[file, ".bss"]
    bss = elf.get_section_by_name(".bss")
    if (elf.elfclass != 32 or elf.little_endian or elf["e_machine"] != "EM_MIPS" or elf["e_type"] != "ET_REL"
            or not bss or bss["sh_type"] != "SHT_NOBITS" or bss["sh_flags"] != 3
            or bss.data_size != ((length + 15) & ~15)):
        raise ValueError(f"invalid buffer object in {file}")
    for section in elf.iter_sections():
        if section["sh_type"] in ("SHT_REL", "SHT_RELA") or (
                section["sh_flags"] & 2 and section.name not in (".bss", ".reginfo") and section.data_size):
            raise ValueError(f"unexpected {section.name} in buffer unit {file}")
    expected = {DataObject(f"D_{a:08X}", a, n, ".bss", False)
                for owner, a, n in sections.buffers.values() if owner == file}
    objects = []
    index = elf.get_section_index(".bss")
    for sym in elf.get_section_by_name(".symtab").iter_symbols():
        if not sym.name or sym["st_info"]["type"] in ("STT_SECTION", "STT_FILE"):
            continue
        if (sym["st_info"]["type"] != "STT_OBJECT" or sym["st_info"]["bind"] != "STB_GLOBAL"
                or sym["st_shndx"] != index):
            raise ValueError(f"unexpected buffer symbol {sym.name}")
        objects.append(DataObject(sym.name, origin + sym["st_value"], sym["st_size"], ".bss", False))
    if len(objects) != len(expected) or set(objects) != expected:
        raise ValueError(f"missing or wrong-sized buffer in {file}")
    return tuple(objects)


def check_storage(file, elf, symtab, sections, memory, extents, private, symbols, entries, callbacks):
    """Verify contents and derive names and sizes from the same object layout."""
    initialized = []
    objects = []
    start = 0
    needs_pool = False
    prefix = sections.get((file, ".strings"))
    if prefix:
        origin, size = prefix
        pool = elf.get_section_by_name(".rodata")
        if not pool or pool["sh_type"] != "SHT_PROGBITS" or pool.data_size < size:
            raise ValueError(f"short string prefix in {file}")
        data = pool.data()
        start = numeric_offset(size, sections[file, ".rodata"][0], data, elf, symtab,
                               extents[".rodata"].keys())
        offset = origin - BOOT
        error = byte_difference("literal", origin, data[:size], memory[offset:offset+size])
        if error:
            raise ValueError(error)
        initialized.append((origin, data[:size]))
        index = elf.get_section_index(".rodata")
        for sec in elf.iter_sections():
            if (sec["sh_type"] in ("SHT_REL", "SHT_RELA") and sec["sh_info"] == index
                    and any(r["r_offset"] < start for r in sec.iter_relocations())):
                raise ValueError("relocation in string prefix")
    for section in (".rodata", ".data"):
        for offset, length in extents[section].items():
            if section == ".rodata":
                _, low, end = literal_region(file, sections, offset, start)
            else:
                low, end = 0, sections[file, section][1]
            if not low <= offset < offset + length <= end:
                raise ValueError(f"object outside {section} in {file}")
    external_objects = []
    for sym in symtab.iter_symbols():
        idx = sym["st_shndx"]
        if idx == "SHN_UNDEF":
            # Even an unselected sibling can refer to an omitted zero
            # variable. Do not emit its would-be padding as verified data.
            external = DATA_NAME.fullmatch(sym.name)
            if external and not external[2]:
                external_objects.append((int(external[1], 16), sym.name))
        if not isinstance(idx, int) or sym["st_info"]["type"] != "STT_OBJECT":
            continue
        name = elf.get_section(idx).name
        key = file, name
        if key not in sections:
            if DATA_NAME.fullmatch(sym.name):
                raise ValueError(f"unmapped definition {sym.name}")
            continue
        origin, size = sections[key]
        offset = sym["st_value"]
        low = 0
        if name == ".rodata":
            origin, low, size = literal_region(file, sections, offset, start)
        # IDO can report zero for .ascii and undercount repeated bytes.
        # object_sizes already checked each initialized definition against
        # the ELF minimum and the next object in the compiler's listing.
        length = sym["st_size"] if name == ".bss" else extents[name][offset]
        if not low <= offset < offset + length <= size:
            raise ValueError(f"object outside {name}: {sym.name}")
        if name == ".bss":
            extents[name][offset] = length
        if name != ".rodata" or DATA_NAME.fullmatch(sym.name):
            if sym.name != f"D_{origin + offset:08X}":
                raise ValueError(f"unmapped definition {sym.name} at {origin + offset:08X}")
        objects.append(DataObject(sym.name, origin + offset, length, name, False))
    # IDO records private definitions in .mdebug, including function-local
    # statics. Anonymous copies of automatic initializers have no such name.
    for section, labels in private.items():
        for offset, label in labels.items():
            address = DATA_NAME.fullmatch(label)
            if (file, section) not in sections:
                if address:
                    raise ValueError(f"unmapped private definition {label}")
                continue
            origin = sections[file, section][0]
            if section == ".rodata":
                origin, _, _ = literal_region(file, sections, offset, start)
            if address and int(address[1], 16) != origin + offset:
                raise ValueError(f"private definition {label} at {origin + offset:08X}")
            objects.append(DataObject(label, origin + offset, extents[section][offset], section, True))
    for name in (".data", ".bss"):
        if (file, name) not in sections:
            continue
        origin, size = sections[file, name]
        pool = elf.get_section_by_name(name)
        # IDO rounds both sections to 16. Verify the last object separately.
        extent = (size + 15) & ~15
        if not pool or pool.data_size != extent:
            raise ValueError(f"{name} size differs in {file}")
        index = elf.get_section_index(name)
        if name == ".bss" and any(s["sh_type"] in ("SHT_REL", "SHT_RELA") and s["sh_info"] == index
                                  for s in elf.iter_sections()):
            raise ValueError(f"unsupported relocations in {name}")
        if name == ".data":
            pos = origin - BOOT
            expected = memory[pos:pos+size] + bytes(extent - size)
            if pool["sh_type"] != "SHT_PROGBITS" or pos < 0:
                raise ValueError(f".data differs at {origin:08X}")
            data, needs_pool = initialized_data(file, elf, symtab, sections, extents,
                                                start, BOOT + len(memory), symbols, entries, callbacks)
            error = byte_difference(".data", origin, data[:size], expected[:size])
            if error:
                raise ValueError(error)
            if data[size:] != expected[size:]:
                raise ValueError(f".data differs at {origin:08X} (nonzero alignment padding)")
            initialized.append((origin, bytes(data[:size])))
        elif (pool["sh_type"] != "SHT_NOBITS" or origin < BOOT + len(memory)
              or origin + size > 0x80400000):
            raise ValueError(f"invalid BSS at {origin:08X}")
        for address, symbol in external_objects:
            if origin <= address < origin + size:
                raise ValueError(f"external reference to local {name} {symbol}")
        check_gaps(file, name, origin, size, extents[name], memory, getattr(sections, "padding", None))
    # A private name has no address in .symtab. Require a reference into
    # the object or an explicit address for unreferenced, guessed storage.
    if private.get(".bss") and (file, ".bss") in sections:
        targets = set(private_bss_targets(elf, symtab))
        size = sections[file, ".bss"][1]
        if not all(indexed_access(*use, 0, size) for use in targets):
            raise ValueError(f"reference outside .bss in {file}")
        for offset, label in private[".bss"].items():
            end = offset + extents[".bss"][offset]
            if not DATA_NAME.fullmatch(label) and not any(indexed_access(*use, offset, end) for use in targets):
                raise ValueError(f"unreferenced private BSS {label} without an address in {file}")
    for owner, address, length in getattr(sections, "buffers", {}).values():
        if owner == file and DataObject(f"D_{address:08X}", address, length, ".bss", False) not in objects:
            raise ValueError(f"missing or wrong-sized buffer at {address:08X} in {file}")
    return tuple(initialized), start, needs_pool, tuple(objects)


def written_register(insn):
    """Return the integer register overwritten by this instruction, if any."""
    if insn.modifiesRd():
        return insn.rd.value
    if insn.modifiesRt():
        return insn.rt.value
    if insn.modifiesRs():
        return insn.rs.value
    return None


def index_scale(code, reg, end):
    """Recognize IDO's short shift and add/subtract sequences for array indices."""
    # Track one input per product. For example i*12 is ((i << 2) - i) << 2.
    # Separate identities keep unrelated values from being folded together.
    terms = {r: (r, 1) for r in range(1, 32)}
    for pos in range(max(0, end - 32), end, 4):
        word, = WORD.unpack_from(code, pos)
        op = word & 0xFC00003F
        rs, rt, rd = (word >> 21) & 31, (word >> 16) & 31, (word >> 11) & 31
        if not op and rd and rt:  # sll
            src, k = terms[rt]
            terms[rd] = (src, k << ((word >> 6) & 31))
        elif op in (0x20, 0x21, 0x22, 0x23, 0x2D, 0x2F) and rd:
            left, a = terms.get(rs, (None, 0))
            right, b = terms.get(rt, (None, 0))
            if left and right and left != right:
                # IDO may scale both inputs before adding i + j. Their
                # common step is one record, not the sum of two strides.
                if op in (0x22, 0x23, 0x2F):
                    b = -b
                terms[rd] = (pos + 32, a if a == b else 1)
            else:
                terms[rd] = (left or right, a - b if op in (0x22, 0x23, 0x2F) else a + b)
        else:
            insn = Instruction(word)
            if insn.hasDelaySlot():
                terms = {r: (r, 1) for r in range(1, 32)}
            dst = written_register(insn)
            if dst:
                terms[dst] = (pos + 32, 1)
    return terms.get(reg, (None, 0))[1]


def index_stride(code, high, low, width):
    """Return zero for a direct load or the signed step of a register index."""
    access, = WORD.unpack_from(code, low)
    base = (access >> 21) & 31
    upper = (WORD.unpack_from(code, high)[0] >> 16) & 31
    for offset in range(low - 4, high, -4):
        instruction, = WORD.unpack_from(code, offset)
        if (instruction >> 11) & 31 == base and (instruction & 0xFC00003F) in (0x20, 0x21, 0x2D):
            rs, rt = (instruction >> 21) & 31, (instruction >> 16) & 31
            if upper not in (rs, rt):
                return 0
            scale = index_scale(code, rt if rs == upper else rs, offset)
            return scale if abs(scale) >= max(1, width) else width
    # A loop can use lui/addiu for a one-based table and only then
    # add the first index. Require the scaled register and its use in
    # an actual memory access. An unindexed pointer gets no allowance.
    if access >> 26 == 9 and low + 16 <= len(code):
        shift, add, load = struct.unpack_from(">III", code, low + 4)
        pointer = (access >> 16) & 31
        index = (shift >> 11) & 31
        address = (add >> 11) & 31
        if (pointer and index and index != pointer and address
                and shift & 0xFFE0003F == 0 and shift >> 16 & 31
                and add & 0xFC00003F in (0x20, 0x21, 0x2D)
                and {(add >> 21) & 31, (add >> 16) & 31} == {pointer, index}
                and (load >> 21) & 31 == address and load & 0xFFFF == 0
                and load >> 26 in (0x20, 0x21, 0x23, 0x24, 0x25, 0x31, 0x35, 0x37)):
            return 1 << ((shift >> 6) & 31)
    return 0


def check_switch(function, start, length, table, pool, pos, addr, width, memory, linked):
    """Resolve every R_MIPS_32 local target in an indexed switch table."""
    if not width or width % 4 or pos + width > len(pool):
        raise ValueError(f"invalid switch extent at {addr:08X}")
    targets = bytearray(width)
    for offset in range(0, width, 4):
        at = pos + offset
        if table.get(at) != (2, ".text"):
            raise ValueError(f"missing local switch target at {addr+offset:08X}")
        word, = WORD.unpack_from(pool, at)
        if not start <= word < start + length or word % 4:
            raise ValueError(f"switch target outside func_{function:08X}")
        expected, = WORD.unpack_from(memory, addr + offset - BOOT)
        actual = function + word - start
        if expected != actual:
            return f"switch target at {addr+offset:08X} differs ({actual:08X} vs {expected:08X})"
        WORD.pack_into(targets, offset, actual)
    linked.append((addr, bytes(targets)))
    return ""


def unmapped_storage(file, elf, sections):
    """Find allocated storage the linker would silently leave out."""
    for section in elf.iter_sections():
        name, size = section.name, section["sh_size"]
        if (section["sh_flags"] & 2 and size and name not in (".text", ".reginfo")
                and (file, name) not in sections):
            return f"unmapped {name} of {size} bytes in {file}"
    if (file, ".rodata") in sections and elf.get_section_index(".rodata") is None:
        return f"missing literal pool at {sections[file, '.rodata'][0]:08X}"
    return ""


def check_pool(file, pool, sections, functions, table, memory, linked, offset):
    """Compare all bytes reachable through a pointer, including other functions' switches."""
    origin, size = sections[file, ".rodata"]
    # An unlisted string can start at the apparent one-past address.
    # Only the trailing zeros needed for IDO's 16-byte rounding may follow.
    end = offset + size
    if len(pool) > ((end + 15) & ~15) or any(pool[end:]) or any(p >= end for p in table):
        raise ValueError(f"unmapped literal behind {origin + size:08X}")
    if offset:
        pool = pool[offset:]
        table = {pos - offset: value for pos, value in table.items()}
    expected = memory[origin - BOOT:origin - BOOT + size]
    if len(pool) < size or len(expected) != size:
        raise ValueError(f"short literal pool at {origin:08X}")
    switches = sorted((addr - origin, width, int(key.split(".")[2], 16))
                      for (path, key), (addr, width) in sections.items()
                      if path == file and key.startswith(".switch."))
    allowed = set()
    cursor = 0
    for pos, width, owner in switches:
        if pos < cursor or pos + width > size or owner not in functions:
            raise ValueError(f"unmapped switch owner at {origin + pos:08X}")
        error = byte_difference("literal", origin + cursor, pool[cursor:pos], expected[cursor:pos])
        if error:
            return error
        if cursor < pos:
            linked.append((origin + cursor, pool[cursor:pos]))
        start, length = functions[owner]
        error = check_switch(owner, start, length, table, pool, pos, origin + pos, width, memory, linked)
        if error:
            return error
        allowed.update(range(pos, pos + width, 4))
        cursor = pos + width
    if any(offset < size and offset not in allowed for offset in table):
        raise ValueError("unsupported relocated literal")
    error = byte_difference("literal", origin + cursor, pool[cursor:size], expected[cursor:])
    if not error and cursor < size:
        linked.append((origin + cursor, pool[cursor:size]))
    return error
