"""Storage must have a real IDO definition and a verified caller."""
from pathlib import Path
import tempfile
from types import SimpleNamespace

from quotes import named
from rebuild import data_fragments
from rom import BOOT, BUILD, ROOT


def exercise(check, tool, sections, memory, items, asm_units):
    file = "src/tie_muzzle.c"
    name = "D_800E3078"
    source = (ROOT / file).read_text()
    if source.count("-1.0f") != 1:
        raise ValueError("stale vector control")
    cases = (
        (source.replace("-1.0f", "1.0f"), ".data differs at 800E3080"),
        (source.replace(named(name), "D_800E307C"), "unmapped definition D_800E307C"),
        (f"float {named(name)} = 0, D_800E307C = 0, D_800E3080 = -1;", "unreferenced definition"),
        (source + "\nint other;", "unexpected .bss"),
        (source + "\nint other(void) {return 1;}", "unexpected .text"),
        (f"extern int x; int *{named(name)} = &x;", "unexpected .rel.data"),
    )
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        draft = Path(folder, "tie_muzzle.c")
        for text, reason in cases:
            draft.write_text(text, newline="\n")
            try:
                check.data_object(file, draft, tool, sections, memory)
            except ValueError as exc:
                if reason not in str(exc):
                    raise
            else:
                raise ValueError(f"data unit control missed {reason}")

    def read(name):
        return check.read_table(ROOT / "docs" / (name + ".tsv"))

    rows = read("data-units")
    row = next(r for r in rows if r["storage"] == file)
    faults = (
        ([*rows, row], "invalid data reference"),
        ([dict(row, symbol=name + "_wrong")], "invalid data reference"),
        ([dict(row, id="func_8009E630")], "invalid data reference"),
        ([dict(row, lo=row["hi"])], "invalid data reference"),
        ([dict(row, symbol="D_800E307C")], "invalid linker address"),
    )
    for bad, reason in faults:
        # Keep every other storage unit present when perturbing this one.
        if len(bad) == 1:
            bad = [r for r in rows if r["storage"] != file] + bad
        try:
            check.mapping(read("sections"), read("switches"), items, memory, read("alignment"),
                          asm_units, read("buffers"), bad)
        except ValueError as exc:
            if reason not in str(exc):
                raise
        else:
            raise ValueError(f"data reference control missed {reason}")

    item = items[row["id"]]
    code = memory[item.address - BOOT:item.address - BOOT + item.size]
    # Simulate each missing relocation in otherwise identical machine code.
    class External(dict):
        pass

    symbol = External(st_shndx="SHN_UNDEF")
    symbol.name = name
    refs = [(at, kind, symbol) for hi, lo, _, _ in sections.data_sites[item.id]
            for at, kind in ((hi, 5), (lo, 6))]
    if issue := check.data_references(item, 0, code, refs, sections):
        raise ValueError(issue)
    for i in range(len(refs)):
        issue = check.data_references(item, 0, code, refs[:i] + refs[i+1:], sections)
        if "missing reference" not in issue:
            raise ValueError("missing relocation accepted for standalone data")

    # A passed sibling is insufficient when the caller fails or is absent.
    def included(passed):
        results = [SimpleNamespace(item=items["func_8009E630"], passed=True)]
        if passed is not None:
            results.append(SimpleNamespace(item=item, passed=passed))
        return file in {f for f, *_ in data_fragments(results, sections)}

    if included(False) or included(None) or not included(True):
        raise ValueError("incorrect standalone data inclusion in the rebuilt ELF")
    count = state_faults(check, tool, sections, memory, items, asm_units)
    count += read_only_faults(check, tool, sections, memory)
    return len(cases) + len(faults) + len(refs) + 2 + count


def state_faults(check, tool, sections, memory, items, asm_units):
    """Check shared state, including one explicitly bounded word in the input layout."""
    faults = (
        ("src/pause_state.c", "D_800D3EF0 = 1;", "D_800D3EF0 = 0;", ".data differs at 800D3EF3"),
        ("src/pause_state.c", "int D_800D3EF8 = 0;", "int D_800D3EF8 = 1;", ".data differs at 800D3EFB"),
        ("src/pause_state.c", "int D_800D3EF8 = 0;", "", "unmapped definition D_800D3EFC at 800D3EF8"),
        ("src/pause_state.c", "float D_800D3EFC = 0.0f;", "float D_800D3EFC = 1.0f;", ".data differs at 800D3EFC"),
        ("src/pause_state.c", "signed char D_800D3EE8 = 1;", "signed char D_800D3EE8 = 0;", ".data differs at 800D3EE8"),
        ("src/overlay_state.c", "int D_800D12E0 = 0;", "", "unmapped definition D_800D12E4 at 800D12E0"),
        ("src/overlay_state.c", "D_800D12E0 = 0;", "D_800D12E0 = 1;", ".data differs at 800D12E3"),
        ("src/overlay_state.c", "D_800D12D4 = { 75, 75 }", "D_800D12D4 = { 45, 75 }", ".data differs at 800D12D5"),
        ("src/bike_state.c", "short D_800DE000 = 0;", "short D_800DE000 = 1;", ".data differs at 800DE001"),
        ("src/bike_state.c", "-827.0f", "-826.0f", ".data differs at 800DDF12"),
        ("src/menu_state.c", "short D_800DE2B8 = MENU_PAGE_NONE;", "short D_800DE2B8 = MENU_PAGE_TITLE;", ".data differs at 800DE2B8"),
        ("src/control_layouts.c", "LAYOUT_3(1),", "LAYOUT_3(0),", ".data differs at 800E7E69"),
        ("src/control_layouts.c", ", LAYOUT_4(1)", "", ".data differs at 800E7F29"),
    )
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        for file, old, new, reason in faults:
            old, new = named(old), named(new)
            draft = Path(folder) / Path(file).name
            source = (ROOT / file).read_text()
            if source.count(old) != 1:
                raise ValueError(f"stale state storage control in {file}")
            draft.write_text(source.replace(old, new), newline="\n")
            try:
                check.data_object(file, draft, tool, sections, memory)
            except ValueError as exc:
                if reason not in str(exc):
                    raise
            else:
                raise ValueError(f"state storage control missed {reason}")

    def read(name):
        return check.read_table(ROOT / "docs" / (name + ".tsv"))

    rows = read("data-units")
    known = next(row for row in rows if row["symbol"] == "D_800D3EF8")
    others = [row for row in rows if row is not known]
    bad = (
        (others, "unreferenced definition"),
        (others + [dict(known, word="0x00000001")], "wrong bounded word"),
        (others + [dict(known, word="0")], "invalid bounded word"),
        (rows + [known], "invalid bounded word"),
        ([row for row in rows if row["symbol"] != "D_800D3EF4"], "unbounded scalar"),
        ([row for row in rows if row["symbol"] != "D_800D3EFC"], "unbounded scalar"),
    )
    for table, reason in bad:
        try:
            changed = check.mapping(read("sections"), read("switches"), items, memory, read("alignment"),
                                    asm_units, read("buffers"), table)
            file = known["storage"]
            check.data_object(file, ROOT / file, tool, changed, memory)
        except ValueError as exc:
            if reason not in str(exc):
                raise
        else:
            raise ValueError(f"unused scalar control missed {reason}")
    return len(faults) + len(bad)


def read_only_faults(check, tool, sections, memory):
    """Preserve the read-only section, exact payload and the delay-slot boundary."""
    from sections import ACCESS, address_pair

    file = "src/math/nan.c"
    name = "D_800EF1A0"
    header = "typedef union { unsigned int bits; float value; } FloatBits;\n"
    definition = "const FloatBits D_800EF1A0 = { 0x7F810000U };\n"
    faults = (
        (definition.replace("7F81", "7FC0"), "literal differs at 800EF1A1"),
        (definition.replace(name, "D_800EF1A4"), "unmapped definition D_800EF1A4"),
        (definition.removeprefix("const "), "invalid initialized data unit"),
        (definition.replace(name, name + "[2]"), "object outside .rodata"),
    )
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        draft = Path(folder) / "nan.c"
        for code, reason in faults:
            draft.write_text(header + named(code), newline="\n")
            try:
                check.data_object(file, draft, tool, sections, memory)
            except ValueError as exc:
                if reason not in str(exc):
                    raise
            else:
                raise ValueError(f"unnoticed read-only storage error: {reason}")

    hi, lo = 0x800C01F0, 0x800C01F8
    if address_pair(name, hi, lo, memory, ACCESS) != 0x800EF1A0:
        raise ValueError("missed load in return delay slot")
    shifted = bytearray(memory)
    offset = lo - BOOT
    shifted[offset:offset+8] = bytes(4) + memory[offset:offset+4]
    try:
        address_pair(name, hi, lo + 4, shifted, ACCESS)
    except ValueError as exc:
        if "register changed" not in str(exc):
            raise
    else:
        raise ValueError("load beyond return delay slot accepted")
    return len(faults) + 1
