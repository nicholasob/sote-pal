"""A readable name must lead to its own variable. Try public, private and imported ones."""
from pathlib import Path
import tempfile
from unittest.mock import patch

from quotes import named
from rom import BUILD, ROOT
import variables

# Public variables in .data and .bss, an import and a private variable.
FILES = (
    ("func_800CACE0", {"D_80197CE8": "counterBase", "D_800E9E90": "timerList", "D_80197CC0": "firstTimer"}),
    ("func_800CB6A0", {"D_80197CE8": "counterBase"}),
    ("func_8002B818", {"D_800DE0B4": "wheelReach"}),
)
PRIVATE = {"wheelReach"}  # needs no row, because nothing links to it, but a row has to be right

# item, address, what the draft says instead of its name, rows for tools/variables.py, reason
HIDDEN = (
    ("func_800CB6A0", "D_80197CE8", "D_80197CE8", {"D_80197CE8": "counterBase"}, "obsolete reference"),
    ("func_800CB6A0", "D_80197CE8", "D_80197ce8", {}, "unmapped symbol"),
    ("func_800CB6A0", "D_80197CE8", named("D_80197CE8"), {"D_80197CE0": named("func_800CB6A0")}, "is a function"),
)


def refuse(reason, attempt):
    try:
        attempt()
    except ValueError as exc:
        if reason not in str(exc):
            raise
    else:
        raise ValueError(f"variable names passed in spite of: {reason}")


def exercise(check, items, compare):
    mistakes = 0
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        for key, names in FILES:
            item = items[key]
            draft = Path(folder, Path(item.file).name)
            text = (ROOT / item.file).read_text()
            for address, name in names.items():
                if named(address) not in text:
                    raise ValueError(f"stale variable control {address} in {item.file}")
                text = f"#define {named(address)} {name}\n" + text
            draft.write_text(text, newline="\n")
            right = {name: address for address, name in names.items()}
            with patch.dict(variables.VARIABLES, right):
                result, = compare([item], draft)
            if not result.passed:
                raise ValueError(f"refused the names in {item.file}: {check.describe(result)}")
            # Let one name mean the next word, or leave it out of the table.
            for name, address in right.items():
                tables = [dict(right, **{name: f"D_{int(address[2:], 16) + 4:08X}"})]
                if name not in PRIVATE:
                    tables.append({n: a for n, a in right.items() if n != name})
                for table in tables:
                    with patch.dict(variables.VARIABLES, table):
                        result, = compare([item], draft)
                    if result.passed:
                        raise ValueError(f"accepted {name} as {table.get(name)} in {item.file}")
                    mistakes += 1

        # What the words of the source cannot tell, for example because a macro builds the name.
        for key, address, word, table, reason in HIDDEN:
            item = items[key]
            draft = Path(folder, Path(item.file).name)
            draft.write_text(f"#define {named(address)} {word}\n" + (ROOT / item.file).read_text(), newline="\n")

            def attempt():
                result, = compare([item], draft)
                raise ValueError(result.error)
            with (patch.dict(variables.NAMES, table),
                  patch.dict(variables.VARIABLES, {name: address for address, name in table.items()})):
                refuse(reason, attempt)
        mistakes += len(HIDDEN)

        src = Path(folder, "src")
        src.mkdir()
        Path(src, "a.h").write_text("extern int timeLeft;\n")
        Path(src, "b.c").write_text("int D_80100000;\n")
        examples = [
            ("invalid name", lambda rows=rows: variables.load([dict(variable=v, name=n) for v, n in rows]))
            for rows in ([("D_80100000", "a"), ("D_80100000", "b")], [("D_80100000", "a"), ("D_80100004", "a")],
                         [("D_80100000", "D_80100004")], [("D_80100000", "func_80100000")],
                         [("D_80100000", "two words")], [("80100000", "a")])]
        with patch.object(variables, "ROOT", Path(folder)):
            for reason, table in (("b.c uses D_80100000", {"D_80100000": "timeLeft"}),
                                  ("no source uses score", {"D_80100004": "score"})):
                with patch.dict(variables.NAMES, table, clear=True):
                    refuse(reason, lambda: variables.check_sources(src))
            for _, attempt in examples:
                refuse("invalid name", attempt)
        with patch.object(variables, "FOUND", set(variables.VARIABLES)):
            variables.check_found()
            with patch.dict(variables.VARIABLES, score="D_80100004"):
                refuse("no object file has a variable score", variables.check_found)
        refuse("obsolete reference", lambda: check.canonical_imports(
            {"func_80100000"}, {"func_80100000": 0x80100000, "func_getCount": 0x80100000}))
        mistakes += 4 + len(examples)

    rows = check.read_table(check.INDEX)
    with patch.dict(variables.VARIABLES, {rows[0]["symbol"]: "D_80114A10"}):
        refuse("invalid symbol", lambda: check.inventory(rows))
    # A tool that reads the object files itself would see names where it expects addresses.
    direct = [path.name for folder in ("tools", "tests") for path in (ROOT / folder).glob("*.py")
              if "from elftools.elf" in path.read_text(encoding="utf-8")]
    if sorted(direct) != ["setup.py", "variable_cases.py", "variables.py"]:
        raise ValueError(f"read the object files through tools/variables.py: {direct}")
    print(f"Names of variables led to their addresses, {mistakes + 1} wrong ones were refused")
    return mistakes + 1
