"""Reject invented helpers, including those folded to a constant through a caller."""
from dataclasses import replace
from pathlib import Path
import struct
import tempfile

from inline_test import constant_return, fixed_arguments
from quotes import named
from rom import BOOT, BUILD, ROOT


def inline_units(check, by_name, sections, memory):
    from check import Item, compare, compiler

    # mid(a, b) returns leaf() + a, with a kept in its frame during the call. A fixed a makes
    # the result fixed. That ends when b, which is unknown, goes into the same slot.
    leaf = (0x03E00008, 0x24020039)
    for store, wanted in ((0, True), (0xAFA50018, False)):
        words = (0x27BDFFE8, 0xAFBF0014, 0xAFA40018, 0x0C000000, store, 0x8FA40018, 0x00441021,
                 0x8FBF0014, 0x27BD0018, 0x03E00008, 0)
        text = struct.pack(">13I", *leaf, *words)
        if bool(constant_return(text, 8, 52, {4}, {20: (0, 8)})) != wanted or constant_return(text, 8, 52, (), {20: (0, 8)}):
            raise ValueError("wrong verdict on a fixed value kept in the frame")
    # A conditional overwrite or a loop may change an outer constant.
    for words, call in (
            ((0x04810002, 0, 0x00802825, 0x0C000000, 0), 12),
            ((0x04810001, 0, 0x0C000000, 0, 0x1000FFFD, 0), 8),
            ((0x0C000000, 0, 0x0C000000, 0), 8)):
        text = struct.pack(f">{len(words)}I", *words)
        if 5 in fixed_arguments(text, 0, len(text), call, set(), {5}):
            raise ValueError("incoming argument incorrectly treated as fixed")
    accepted, mistakes = 5, 0
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        source = Path(folder, "unit.c")

        def expect(label, results, wanted):
            nonlocal accepted, mistakes
            found = {r.item.symbol: r.error if r.error or not r.passed else "match" for r in results}
            for name, text in wanted.items():
                if not (found[name] == text if text == "match" else text in found[name]):
                    raise ValueError(f"{label}: {name} expected {text!r}, got {found[name]!r}")
            if any(reason != "match" for reason in wanted.values()):
                mistakes += 1
            else:
                accepted += 1

        def draft(file, *edits, also=None):
            text = (ROOT / file).read_text(encoding="utf-8")
            if also:
                text += "\n" + (ROOT / also).read_text(encoding="utf-8")
            for old, new in edits:
                old, new = named(old), named(new)
                if text.count(old) != 1:
                    raise ValueError(f"stale {file} target: {old}")
                text = text.replace(old, new)
            source.write_text(text, encoding="utf-8", newline="\n")

        # The helper disappears from its only caller. PAL has no bare return for it.
        draft("src/audio/filter_init.c",
              ("void func_800CCEA0", "static int spare(ALFilter *f)\n{\n    return f->type * 3 + 1;\n}\n\nvoid func_800CCEA0"),
              ("    filter->source = 0;", "    spare(filter);\n    filter->source = 0;"))
        caller = by_name["func_800CCEA0"]
        expect("ignored helper", check([caller], source), {caller.symbol: "unindexed function spare"})

        # Combine the exact removal routine and two C models in a fixture.
        # An extra helper has to be used, even in a partially matching file.
        done = by_name["func_800C4C20"]
        models = [by_name["func_800C5330"], by_name["func_800C5378"]]
        unit = [done] + [replace(x, file=done.file) for x in models]
        names = {x.symbol: x.address for x in unit}
        above = "/* Put a thread"
        for label, edits, wanted in (
                ("unused function", [(above, "int spare(int x)\n{\n    return x * 3 + 1;\n}\n\n" + above)],
                 "unindexed function spare"),
                ("helper of an open row", [(above, "static int precedes(OSThread *t, int priority)\n"
                                           "{\n    return t->priority >= priority;\n}\n\n" + above),
                                          ("current->priority >= priority", "precedes(current, priority)")],
                 "match")):
            draft(done.file, *edits, also=models[0].file)
            for group in (unit, [done]):
                found = compare(group, source, compiler(), names, sections, memory, unit)
                expect(label, found, {done.symbol: wanted})

        # Both rows only pass on the literal 1. The real helpers were left without a row.
        leaf, mid = by_name["func_800BF3CC"], by_name["func_800BF3D4"]
        text = (ROOT / leaf.file).read_text(encoding="utf-8")
        call, above = named("mask = func_800C85A0(CPU_INTR_MASK_NONE);"), named("static void func_800BF350")
        if text.count(call) != 1 or text.count(above) != 1:
            raise ValueError("stale dispatch.c target")
        text = text.replace(leaf.symbol, "scaleTime").replace(mid.symbol, "handleEvent")
        text = text.replace(call, named("mask = func_800C85A0(func_800BF3D4(0));"))
        text = text.replace(above, named("static int func_800BF3CC(int a)\n{\n    return a + 1;\n}\n\n"
                                  "static int func_800BF3D4(int a)\n{\n    return func_800BF3CC(a);\n}\n\n") + above)
        source.write_text(text, encoding="utf-8", newline="\n")
        expect("literal through two rows", check([leaf, mid], source),
               {leaf.symbol: "unverified inline caller", mid.symbol: "no inline effect established"})

        # Only the call of mid fixes the argument of leaf, and mid itself is not constant.
        source.write_text("extern int use(int x, int n);\nstatic int leaf(int a) { return a + 57; }\n"
                          "static int mid(int x, int a) { return use(x, leaf(a)); }\nint root(int x) { return mid(x, 0); }\n",
                          encoding="utf-8", newline="\n")
        pc, file = 0x80002000, "src/audio/example.c"
        unit = [Item("func_80002000", pc, 8, file, "leaf"), Item("func_80002008", pc + 8, 32, file, "root")]
        image = bytearray(pc - BOOT + 40)
        struct.pack_into(">10I", image, pc - BOOT, 0x03E00008, 0, 0x27BDFFE8, 0xAFBF0014, 0x0C000C00, 0x24050039,
                         0x8FBF0014, 0x27BD0018, 0x03E00008, 0)
        symbols = {"leaf": pc, "root": pc + 8, "use": 0x80003000}
        expect("literal through mid", compare(unit, source, compiler(), symbols, {}, image, unit),
               {"leaf": "no inline effect established", "root": "unindexed function mid"})

        # mid's first branch depends on x. It leaves a untouched. Its
        # only call to leaf receives zero via the caller's delay slot.
        source.write_text("extern int use(int x, int n);\nstatic int leaf(int a) { return a + 57; }\n"
                          "static int mid(int x, int a) { if (x < 0) return 0; return use(x, leaf(a)); }\n"
                          "int root(int x) { return mid(x, 0); }\n", encoding="utf-8", newline="\n")
        unit = [unit[0], Item("func_80002008", pc + 8, 8, file, "mid"),
                Item("func_80002010", pc + 16, 44, file, "root")]
        symbols.update(mid=pc + 8, root=pc + 16)
        # IDO output for "if (x < 0) return 0; return use(x, 57);" and the two stubs.
        image = bytearray(pc - BOOT + 60)
        struct.pack_into(">15I", image, pc - BOOT, 0x03E00008, 0, 0x03E00008, 0, 0x27BDFFE8, 0x04810003,
                         0xAFBF0014, 0x10000003, 0x00001025, 0x0C000C00, 0x24050039, 0x8FBF0014,
                         0x27BD0018, 0x03E00008, 0)
        expect("literal past a branch", compare(unit, source, compiler(), symbols, {}, image, unit),
               {"leaf": "no inline effect established", "mid": "match", "root": "match"})
    return accepted, mistakes
