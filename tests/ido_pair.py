"""Verify IDO final links of groups with both read-only and writable data.

IDO -N puts .data immediately after .rodata. PAL gives them independent
origins. Use two final links of exactly the same objects, once with each
section in place. In each link compare every byte, including the references
to the displaced section. Derive their expected values from the original
instructions and the distance moved. Never edit either linker output.
"""
from collections import defaultdict
from io import BytesIO
from struct import Struct

from elftools.elf.elffile import ELFFile
from ido_linker import link_objects
from rom import BOOT

WORD = Struct(">I")
SECTIONS = (".text", ".rodata", ".data")


def references(objects):
    """Partition data references by target, retaining MIPS high/low pairs."""
    inputs = [ELFFile(BytesIO(data)) for data in objects]
    home = {}
    for obj in inputs:
        for sym in obj.get_section_by_name(".symtab").iter_symbols():
            if sym["st_info"]["bind"] == "STB_GLOBAL" and isinstance(sym["st_shndx"], int):
                if sym.name in home:
                    raise ValueError(f"duplicate linked definition {sym.name}")
                home[sym.name] = obj.get_section(sym["st_shndx"]).name

    start = dict.fromkeys(SECTIONS, 0)
    refs = {".rodata": [], ".data": []}
    seen = set()
    for obj in inputs:
        for rel in obj.iter_sections():
            if rel["sh_type"] == "SHT_RELA":
                raise ValueError("unexpected RELA in final link inputs")
            if rel["sh_type"] != "SHT_REL":
                continue
            table = obj.get_section(rel["sh_link"])
            part = obj.get_section(rel["sh_info"])
            name = part.name
            pending = defaultdict(list)
            for record in rel.iter_relocations():
                offset, kind, key = record["r_offset"], record["r_info_type"], record["r_info_sym"]
                if name not in start or offset % 4 or offset + 4 > part.data_size:
                    raise ValueError(f"invalid relocation at {name}+{offset:#x}")
                pos = start[name] + offset
                if (name, pos) in seen:
                    raise ValueError(f"two relocations at {name}+{pos:#x}")
                seen.add((name, pos))
                sym = table.get_symbol(key)
                index = sym["st_shndx"]
                target = obj.get_section(index).name if isinstance(index, int) else home.get(sym.name)
                if target not in refs:
                    continue
                if kind == 2:  # R_MIPS_32
                    refs[target].append((name, pos, None))
                elif kind == 5:  # R_MIPS_HI16
                    pending[key].append(pos)
                elif kind == 6:  # R_MIPS_LO16. Several lows may share a LUI.
                    refs[target].append((name, pos, pending.pop(key, ())))
                else:
                    raise ValueError(f"unexpected relocation {kind} to {target}")
            if pending:
                raise ValueError("missing low relocation in final link inputs")
        for name in SECTIONS:
            part = obj.get_section_by_name(name)
            if part:
                start[name] += part.data_size
    return refs


def expected(memory, bounds, refs, delta):
    """Each affected word still has its unmodified PAL value in the other link."""
    data = {n: bytearray(memory[lo-BOOT:hi-BOOT]) for n, (lo, hi) in bounds.items() if n in SECTIONS}
    for name, pos, highs in refs:
        buf = data[name]
        word, = WORD.unpack_from(buf, pos)
        if highs is None:
            WORD.pack_into(buf, pos, (word + delta) & 0xFFFFFFFF)
            continue
        low = (word & 0x7FFF) - (word & 0x8000)
        carry = (low + delta + 0x8000) >> 16
        for at in highs:
            high, = WORD.unpack_from(buf, at)
            WORD.pack_into(buf, at, (high & 0xFFFF0000) | ((high + carry) & 0xFFFF))
        WORD.pack_into(buf, pos, (word & 0xFFFF0000) | ((low + delta) & 0xFFFF))
    return data


def place(check, tool, objects, imports, bases, entry, bounds, items, memory, verify):
    refs = references(objects)
    lo, hi = bounds[".rodata"]
    distance = hi - bounds[".data"][0]
    if not distance:
        raise ValueError("one final link would suffice")
    for moved, origin, delta in ((".data", bases[".rodata"], distance),
                                 (".rodata", bases[".data"] - (hi - lo), -distance)):
        elf = link_objects(check, tool, objects, imports, {**bases, ".rodata": origin}, entry)
        data = expected(memory, bounds, refs[moved], delta)
        verify(check, elf, bounds, items, memory, moved=moved, delta=delta, data=data)
