"""Readable names for the variables of the game.

docs/variables.tsv says which variable a name means, for example D_800E2330. The other tables, the
comparisons and the messages keep that form, because it states where PAL has the variable. Names are
translated where an object file or a listing is read, and back where the tools write a symbol.
"""
import csv
import re

from elftools.elf import elffile, sections
from rom import CODE_END, ROOT

INDEX = ROOT / "docs/variables.tsv"
ADDRESS = re.compile(r"D_[0-9A-F]{8}(?:_[A-Za-z]\w*)?")


def load(rows):
    """Accept one name for each variable, in a form that cannot be taken for an address."""
    names, used = {}, set()
    for row in rows:
        variable, name = row["variable"], row["name"]
        if (not ADDRESS.fullmatch(variable) or variable in names or name in used
                or not re.fullmatch(r"[A-Za-z_]\w*", name) or re.match(r"(?:D|func)_[0-9A-Fa-f]{8}", name)):
            raise ValueError(f"invalid name {name} for {variable} in {INDEX.name}")
        names[variable] = name
        used.add(name)
    return names


with INDEX.open(encoding="utf-8", newline="") as f:
    NAMES = load(csv.DictReader(f, delimiter="\t"))
VARIABLES = {name: variable for variable, name in NAMES.items()}
FOUND = set()


def variable(name):
    """The address form of a name found in an object file or a listing."""
    if name not in VARIABLES:
        return name
    FOUND.add(name)
    return VARIABLES[name]


def source_name(symbol):
    """The name that the source uses for an address form."""
    return NAMES.get(symbol, symbol)


def check_sources(folder=ROOT / "src"):
    """The linker sees two variables if one file uses the name and another one the address."""
    words = {}
    for path in sorted(folder.rglob("*")):
        if path.suffix in (".c", ".h", ".s"):
            for word in set(re.findall(r"\w+", path.read_text(encoding="utf-8"))):
                words.setdefault(word, path)
    for symbol, name in NAMES.items():
        if symbol in words:
            raise ValueError(f"{words[symbol].relative_to(ROOT).as_posix()} uses {symbol} instead of {name}")
        if name not in words:
            raise ValueError(f"no source uses {name} from {INDEX.name}")


def check_found():
    """Call it when every object file has been read. The word in the source may be something else."""
    if missing := sorted(VARIABLES.keys() - FOUND):
        raise ValueError(f"no object file has a variable {missing[0]} from {INDEX.name}")


class SymbolTable(sections.SymbolTableSection):
    def get_symbol(self, n):
        symbol = super().get_symbol(n)
        name = symbol.name
        if name in NAMES:  # a macro or a draft can hide it from check_sources
            raise ValueError(f"obsolete reference {name}, use {NAMES[name]}")
        # A label in the code of an assembly file has this type too.
        if (symbol["st_info"]["type"] == "STT_FUNC" and name in VARIABLES
                and int(VARIABLES[name][2:10], 16) >= CODE_END):
            raise ValueError(f"{name} from {INDEX.name} is a function")
        symbol.source, symbol.name = name, variable(name)
        return symbol


class ELFFile(elffile.ELFFile):
    """An ELF file whose symbols carry the address form. Symbol.source keeps the name in the file."""

    def _make_symbol_table_section(self, section_header, name):
        table = super()._make_symbol_table_section(section_header, name)
        return SymbolTable(section_header, name, elffile=self, stringtable=table.stringtable)
