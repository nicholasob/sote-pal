"""Measure C constant expressions on the target ABI."""
from io import BytesIO
import struct

from elftools.elf.elffile import ELFFile
from rom import ROOT


def measure(tool, file, source, expressions):
    """Ask the target compiler for the layout, including its 32-bit pointers."""
    from check import compile_file

    values = ", ".join(expressions)
    probe = source + f"\nunsigned int probeLayout[] = {{ {values} }};\n"
    obj = compile_file(ROOT / file, file, tool, variant=probe)
    elf = ELFFile(BytesIO(obj))
    symbol, = elf.get_section_by_name(".symtab").get_symbol_by_name("probeLayout")
    data = elf.get_section(symbol["st_shndx"]).data()
    return struct.unpack_from(f">{len(expressions)}I", data, symbol["st_value"])
