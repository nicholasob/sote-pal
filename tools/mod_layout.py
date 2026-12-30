"""Fit edited IDO code into the loader and main program without moving data."""
from collections import defaultdict
from dataclasses import replace
from io import BytesIO

import cartridge
from rom import BOOT, BOOT_DATA, MAIN, CODE_END


def _procedures(path, group, sizes):
    """Keep the original identities, using IDO's new offsets and lengths."""
    names = {i.symbol for i in group}
    if sizes.keys() != names:
        missing = names - sizes.keys()
        extra = sizes.keys() - names
        change = f"missing {min(missing)}" if missing else f"unindexed {min(extra)}"
        raise ValueError(f"mod must keep the indexed function names in {path} ({change})")
    result = []
    cursor = 0
    for item in sorted(group, key=lambda x: sizes[x.symbol][0]):
        offset, size = sizes[item.symbol]
        if offset != cursor or size <= 0 or size % 4:
            raise ValueError(f"invalid procedure extent for {item.symbol} in {path}")
        result.append(replace(item, address=group[0].address + offset, size=size))
        cursor += size
    return result


def _fit(units, low, high, compact=False):
    """Reserve enough room for later objects, then stay near the PAL starts."""
    latest = {}
    limit = high
    for path, group in reversed(units):
        size = group[-1].address + group[-1].size - group[0].address
        # In a tight region C code can start on any instruction boundary.
        # Keep assembly units on their original 16-byte alignment.
        align = 4 if compact and path.endswith(".c") else 16
        limit = (limit - size) & -align
        latest[path] = limit, size, align
    if limit < low:
        if not compact:
            yield from _fit(units, low, high, True)
            return
        region = "loader" if low == BOOT else "main"
        raise ValueError(f"edited {region} code exceeds its {high - low:,}-byte region in RAM "
                         f"by {low - limit} bytes after alignment. Reduce compiled {region} code")
    cursor = low
    for path, group in units:
        limit, size, align = latest[path]
        first = (cursor + align - 1) & -align
        start = min(max(group[0].address, first), limit)
        if start < first or start % align:
            raise ValueError(f"cannot place code for {path}")
        yield path, group, start, size
        cursor = start + size


def arrange(files, procedures, sections, inputs):
    """Rebuild only the CPU intervals. All other PAL inputs stay in place."""
    import assembly

    code = [(BOOT, BOOT_DATA), (MAIN, CODE_END)]
    rows = [r for r in inputs if not any(a <= int(r["vram"], 16) < b for a, b in code)]
    # Keep assembly as complete units. inspect_object checks their internal
    # layout, including the thread return label in the exception handler.
    groups = {p: _procedures(p, g, procedures[p]) if p.endswith(".c") else g
              for p, g in files.items() if g}
    moved = files.copy()

    def gap(start, end):
        if end > start:
            rows.append({"kind": "zero", "vram": hex(start), "size": str(end - start)})

    for low, high in code:
        units = [(p, g) for p, g in groups.items() if low <= g[0].address < high]
        cursor = low
        for path, group, start, size in _fit(units, low, high):
            gap(cursor, start)
            delta = start - group[0].address
            result = [replace(i, address=i.address + delta) for i in group]
            if isinstance(group, assembly.Unit):
                unit = assembly.Unit()
                unit.extend(result)
                unit.entries = [replace(i, address=i.address + delta) for i in group.entries]
                result = unit
            moved[path] = result
            cursor = start + size
        gap(cursor, high)
    if not any(group and group[0].id == "__start" and group[0].address == BOOT
               for group in moved.values()):
        raise ValueError("the cartridge entry must stay at the start of the loader")
    items = [i for group in moved.values() for i in group if i.id != "__start"]
    return moved, cartridge.plan(items, sections, rows)


def _address(upper, lower):
    """Combine the high immediate with the sign-extended low immediate."""
    return ((upper << 16) + (lower & 0x7FFF) - (lower & 0x8000)) & 0xFFFFFFFF


def verify_references(files, objects, sections, symbols, data_units, image):
    """Check current references to absolute names and data-only definitions.

    A source change can add uses, remove them or change the address offset.
    Compare the input instructions and their addends with the final image.
    No PAL instruction positions or counts are needed.
    """
    from bisect import bisect_right
    from elftools.elf.elffile import ELFFile
    from sections import ACCESS, DATA_NAME, LOAD, WORD

    targets = {n: a for n, a in symbols.items() if DATA_NAME.fullmatch(n)}
    bounds = {}
    for row in data_units:
        name, file = row["symbol"], row["storage"]
        kind = ".rodata" if (file, ".rodata") in sections else ".data"
        origin, size = sections[file, kind]
        targets[name] = int(name[2:], 16)
        bounds[name] = kind, origin, origin + size

    sites = defaultdict(list)
    for (path, group), obj in zip(files.items(), objects, strict=True):
        if not group:
            continue
        elf = ELFFile(BytesIO(obj))
        rel = elf.get_section_by_name(".rel.text")
        if not rel:
            continue
        if (rel["sh_info"] != elf.get_section_index(".text")
                or rel["sh_link"] != elf.get_section_index(".symtab")):
            raise ValueError(f"invalid text relocations in {path}")
        table = elf.get_section_by_name(".symtab")
        names = {i: s.name for i, s in enumerate(table.iter_symbols())
                 if s.name in targets and s["st_shndx"] == "SHN_UNDEF"}
        if not names:
            continue
        code = elf.get_section_by_name(".text").data()
        starts = [i.address for i in group]
        end = starts[-1] + group[-1].size
        pending, previous, seen = defaultdict(list), {}, set()
        for rec in rel.iter_relocations():
            index = rec["r_info_sym"]
            if index not in names:
                continue
            name, kind, offset = names[index], rec["r_info_type"], rec["r_offset"]
            pc = starts[0] + offset
            if offset % 4 or pc >= end or pc in seen or kind not in (5, 6):
                raise ValueError(f"invalid mod relocation for {name} at {pc:08X}")
            seen.add(pc)
            raw = WORD.unpack_from(code, offset)[0]
            linked = WORD.unpack_from(image, pc - BOOT)[0]
            if raw >> 16 != linked >> 16:
                raise ValueError(f"changed mod instruction for {name} at {pc:08X}")
            key = index, bisect_right(starts, pc) - 1
            if kind == 5:  # R_MIPS_HI16
                if raw >> 26 != 15:
                    raise ValueError(f"invalid high instruction for {name} at {pc:08X}")
                pending[key].append((pc, raw, linked))
                continue

            # R_MIPS_LO16. IDO may share a LUI across several loads/stores
            # or list multiple highs before one low in the same function.
            highs = pending.pop(key, [])
            if highs:
                previous[key] = highs[-1]
            elif key in previous:
                highs = [previous[key]]
            else:
                raise ValueError(f"missing high relocation for {name} at {pc:08X}")
            op = raw >> 26
            if op not in ACCESS:
                raise ValueError(f"invalid low instruction for {name} at {pc:08X}")
            for hi, before, after in highs:
                value = (targets[name] + _address(before, raw)) & 0xFFFFFFFF
                if _address(after, linked) != value:
                    raise ValueError(f"wrong mod address for {name} at {hi:08X}/{pc:08X}")
                if name in bounds:
                    section, start, limit = bounds[name]
                    if section == ".rodata" and op not in LOAD:
                        raise ValueError(f"store to read-only {name}")
                    if not start <= value <= value + ACCESS[op] <= limit:
                        raise ValueError(f"mod reference outside mapped data for {name} at {pc:08X}")
                sites[name].append((hi, pc))
        if pending:
            index, _ = next(iter(pending))
            raise ValueError(f"missing low relocation for {names[index]} in {path}")
    return sites


def main_entry(files):
    """The loader calls this indexed function after decompression."""
    for group in files.values():
        for item in group:
            if item.id == "func_80019120":
                return item.address
    raise ValueError("missing main entry function")


def report_space(files):
    """Include required alignment in the gaps. A future edit can change it."""
    for label, low, high in (("Loader", BOOT, BOOT_DATA), ("Main", MAIN, CODE_END)):
        size = sum(i.size for group in files.values() for i in group if low <= i.address < high)
        print(f"{label} instructions use {size:,} of {high - low:,} bytes in RAM. "
              f"The remaining {high - low - size:,} bytes include alignment.")


def report(original, files):
    before = {i.id: i for group in original.values() for i in group}
    rows = ["id\tsymbol\tfile\tpal_vram\tpal_size\tvram\tsize\n"]
    moved = resized = 0
    for path, group in files.items():
        for i in group:
            old = before[i.id]
            moved += old.address != i.address
            resized += old.size != i.size
            rows.append(f"{i.id}\t{i.symbol}\t{path}\t0x{old.address:08X}\t{old.size}\t"
                        f"0x{i.address:08X}\t{i.size}\n")
    print(f"Moved {moved} functions, resized {resized}. See build/mod-functions.tsv")
    return "".join(rows)
