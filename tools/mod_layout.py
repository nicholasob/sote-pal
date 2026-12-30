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
        raise ValueError(f"edited {region} code exceeds available RAM by {low - limit} bytes")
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


def _pairs(obj, base):
    """Yield named HI16/LO16 records in the original input object.

    IDO can place several highs before one low. Pair by symbol index, not
    instruction proximity. The linked instructions are checked separately.
    """
    from elftools.elf.elffile import ELFFile

    elf = ELFFile(BytesIO(obj))
    rel = elf.get_section_by_name(".rel.text")
    if not rel:
        return
    if (rel["sh_info"] != elf.get_section_index(".text")
            or rel["sh_link"] != elf.get_section_index(".symtab")):
        raise ValueError("invalid mod text relocation table")
    table = elf.get_section_by_name(".symtab")
    highs = defaultdict(list)
    for record in rel.iter_relocations():
        kind, index = record["r_info_type"], record["r_info_sym"]
        at = base + record["r_offset"]
        if kind == 5:
            highs[index].append(at)
        elif kind == 6 and index in highs:
            symbol = table.get_symbol(index)
            pending = highs.pop(index)
            if symbol["st_shndx"] == "SHN_UNDEF" and symbol["st_info"]["bind"] == "STB_GLOBAL":
                for hi in pending:
                    yield symbol.name, hi, at


class References:
    """Follow cited symbols inside their named users, even after scheduling."""
    def __init__(self, original, files, objects):
        self.owners = [(path, i) for path, group in original.items() for i in group]
        self.items = {i.id: i for group in files.values() for i in group}
        self.files = files
        self.objects = dict(zip(files, objects, strict=True))
        self.pairs = {}

    def resolve(self, rows, image):
        from sections import ACCESS, address_pair

        result, used = [], set()
        for row in rows:
            if row.get("word"):
                result.append(row)
                continue
            hi, lo = int(row["hi"], 16), int(row["lo"], 16)
            name = row["symbol"]
            owner = next(((p, i) for p, i in self.owners
                          if i.address <= hi < lo < i.address + i.size), None)
            if owner is None:
                raise ValueError(f"invalid PAL reference for {name}")
            path, old = owner
            if row.get("id", old.id) != old.id:
                raise ValueError(f"wrong PAL user of {name}")
            item = self.items[old.id]
            if path not in self.pairs:
                pairs = defaultdict(list)
                for target, a, b in _pairs(self.objects[path], self.files[path][0].address):
                    pairs[target].append((a, b))
                self.pairs[path] = pairs
            form = row.get("form")
            ops = ACCESS if form is None else (9,) if form == "addiu" else (0x23,)
            # Prefer the same relative site, then try other relocations to
            # this name in the same function if the compiler rescheduled it.
            shift = item.address - old.address
            expected = hi + shift, lo + shift
            for a, b in sorted(self.pairs[path][name], key=lambda pair: pair != expected):
                if (a, b) in used or (a | b) & 3 or not item.address <= a < b < item.address + item.size:
                    continue
                try:
                    address_pair(name, a, b, image, ops, indexed=form == "addu/lw")
                except ValueError:
                    continue
                used.add((a, b))
                result.append(dict(row, hi=hex(a), lo=hex(b)))
                break
            else:
                raise ValueError(f"missing valid relocation pair for {name} in {item.symbol} ({path})")
        return result


def main_entry(files):
    """The loader calls this indexed function after decompression."""
    for group in files.values():
        for item in group:
            if item.id == "func_80019120":
                return item.address
    raise ValueError("missing main entry function")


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
