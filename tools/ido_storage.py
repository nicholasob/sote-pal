"""Measure IDO static objects, including the zero-filled tails missing from ELF sizes."""
from collections import defaultdict
import re

from variables import variable


WIDTH = {b".byte": 1, b".half": 2, b".word": 4, b".float": 4, b".double": 8, b".dword": 8}


def directive_size(op, args):
    """Count storage directives, never instruction or alignment padding."""
    if op in WIDTH:
        # IDO prints scalars as "value : count" and pointers as "symbol+offset".
        _, colon, count = args.rpartition(b":")
        return WIDTH[op] * (int(count) if colon else 1)
    if op == b".space":
        return int(args)
    if op == b".ascii" and args.startswith(b'"') and args.endswith(b'"'):
        # The IDO listing prints non-ASCII bytes and embedded quotes as \Xnn.
        return len(re.sub(rb"\\X[0-9A-Fa-f]{2}", b"x", args[1:-1]))
    raise ValueError(f"unknown IDO storage directive {op!r}")


def listing_sizes(listing, names):
    """Return lengths in declaration order. Local names can repeat in different blocks."""
    sizes = defaultdict(list)
    # IDO's anonymous copies of automatic initializers (e.g. $$4) have no
    # object symbol. Locate them by following .data alignment in the listing.
    anonymous = {}
    offset = 0
    section = current = None
    for raw in listing.splitlines():
        line = raw.strip()
        if not line or line.startswith(b"#"):
            continue
        fields = line.split(None, 1)
        op = fields[0]
        if op in (b".data", b".rdata", b".text"):
            section = {b".data": ".data", b".rdata": ".rodata"}.get(op)
            current = None
        elif op == b".lcomm":
            name, length = fields[1].split()
            sizes[".bss", variable(name.decode("ascii"))].append(int(length))
            current = None
        elif op == b".align" and section == ".data":
            mask = (1 << int(fields[1])) - 1
            offset = (offset + mask) & ~mask
            current = None
        elif op.endswith(b":") and section:
            key = section, variable(op[:-1].decode("ascii"))
            current = key if section == ".data" or key in names else None
            if section == ".data" and op.startswith(b"$$"):
                anonymous[offset] = key
            if current:
                sizes[current].append(0)
        elif op in (b".globl", b".extern", b".comm", b".align"):
            current = None
        elif current and op not in (b".file", b".loc"):
            if len(fields) != 2:
                raise ValueError(f"missing storage size for {current[1]}")
            length = directive_size(op, fields[1])
            sizes[current][-1] += length
            if section == ".data":
                offset += length
    return sizes, {pos: sizes[key][0] for pos, key in anonymous.items()}


def object_sizes(elf, symtab, storage, sections, file, listing):
    """Join the compiler's lengths to actual object offsets in the unmodified ELF."""
    # For "int values[4] = { 1 }" IDO reports size 5, counting its final
    # .byte directive once instead of twelve times. Locals have no st_size.
    objects = defaultdict(list)
    for section in (".rodata", ".data", ".bss"):
        if (file, section) not in sections:
            continue
        for offset, name in storage[section].items():
            objects[section, name].append((offset, 0))
    for sym in symtab.iter_symbols():
        index = sym["st_shndx"]
        if not isinstance(index, int) or sym["st_info"]["type"] != "STT_OBJECT":
            continue
        section = elf.get_section(index).name
        if (file, section) in sections and section in (".rodata", ".data", ".bss"):
            if section == ".bss" and not sym["st_size"]:
                raise ValueError(f"invalid .bss size of {sym.name} in {file}")
            objects[section, sym.name].append((sym["st_value"], sym["st_size"]))

    extents = {".rodata": {}, ".data": {}, ".bss": {}}
    if not objects and (file, ".data") not in sections:
        return extents
    sizes, anonymous = listing_sizes(listing(), objects)
    if (file, ".data") in sections:
        extents[".data"].update(anonymous)
    if (file, ".bss") in sections:
        for key in sizes:
            if key[0] == ".bss" and key not in objects:
                raise ValueError(f"missing .bss symbol {key[1]} in {file}")
    for key, entries in objects.items():
        section, name = key
        if len(entries) != len(sizes[key]):
            raise ValueError(f"cannot verify {section} size of {name} in {file}")
        # IDO can reorder procedures at -O3. Object placement within the
        # section still follows the listing, including repeated .lcomm names.
        for (offset, minimum), size in zip(sorted(entries), sizes[key]):
            # .lcomm carries the full BSS length, even for private
            # objects. A public symbol also has to agree with it.
            if section == ".bss" and minimum and size != minimum:
                raise ValueError(f"wrong .bss length of {name} in {file}")
            if size <= 0 or size < minimum or offset in extents[section]:
                raise ValueError(f"invalid {section} size of {name} in {file}")
            extents[section][offset] = size
    for section, objects in extents.items():
        if not objects:
            continue
        limit = elf.get_section_by_name(section).data_size
        for start in sorted(objects, reverse=True):
            if start + objects[start] > limit:
                raise ValueError(f"overlapping or truncated {section} objects in {file}")
            limit = start
    return extents
