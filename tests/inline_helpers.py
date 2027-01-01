"""Verify the comparison of inlined helpers against independent caller fixtures."""
from dataclasses import replace
from pathlib import Path
import re
import struct
import tempfile

from quotes import addressed, named
from rom import BOOT, BUILD, ROOT


def _bank_with_helper(original, definition, target, replacement):
    """Replace the real func_800BFA60 in bank.c and plant a substitute helper."""
    # Move the old helper body to the tail of its only caller. The test
    # can now replace its row without adding an unindexed procedure.
    definition, target, replacement = map(named, (definition, target, replacement))
    start = original.index(named("static void func_800BFA60"))
    end = original.index(named("static void func_800BFA68"), start)
    body = original[original.index("{", start) + 1:original.index("\n}\n", start) + 1]
    direct = named("    func_800BFA60(s->wavetable, offset, table);")
    if original.count(direct) != 1 or original.count(target) != 1:
        raise ValueError(f"stale bank.c target: {target}")
    text = original[:start] + definition + "\n" + original[end:]
    text = text.replace(direct, "    { ALWaveTable *w = s->wavetable;" + body + "    }")
    return text.replace(target, replacement)


def _stub_rows(body, named, pc, image):
    """Rows and bare returns for the other private helpers of a fixture, as PAL has them."""
    from check import Item

    names = re.findall(r"^static [\w *]+?(\w+)\([^;{)]*\) \{", body, re.M)
    rows = [Item(f"func_{pc - 8 * n:08X}", pc - 8 * n, 8, "src/audio/example.c", name)
            for n, name in enumerate((x for x in names if x not in named), 1)]
    for row in rows:
        struct.pack_into(">2I", image, row.address - BOOT, 0x03E00008, 0)
    return rows


def inline_controls(check, by_name):
    from check import Item, compare, compiler

    tool = compiler()
    pc, addr = 0x80002000, 0x800E9F10
    image = bytearray(addr - BOOT + 16)
    struct.pack_into(">I", image, addr - BOOT, 1)
    count = 0
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        source = Path(folder, "inline.c")
        bank = by_name["func_800BFA60"]
        original = (ROOT / bank.file).read_text(encoding="utf-8")
        # Erasing a helper in a private compiler directory must keep using
        # the same local header as the draft beside it.
        local = source.with_name("sound.h")
        local.write_text('#include "audio/sound.h"\ntypedef ALWaveTable DraftWaveTable;\n',
                         encoding="utf-8", newline="\n")
        source.write_text(original.replace("ALWaveTable *", "DraftWaveTable *"),
                          encoding="utf-8", newline="\n")
        result, = check([bank], source)
        if not result.passed or not result.private:
            raise ValueError(f"private inline helper with a draft header: {result.error or result.differences}")
        count += 1
        local.unlink()
        decl = named("static void func_800BFA60(ALWaveTable *w, int offset, int table)")
        for form in (named("static void func_800BFA60(w, offset, table)\nALWaveTable *w;\nint offset, table;"),
                     decl.replace("static void", "void static"),
                     "typedef void Empty;\n" + decl.replace("static void", "static Empty"),
                     decl + ";\n" + decl.removeprefix("static ")):
            if original.count(decl) != 1:
                raise ValueError("the inline declaration fixture is stale")
            source.write_text(original.replace(decl, form), encoding="utf-8", newline="\n")
            result, = check([bank], source)
            if not result.passed:
                raise ValueError(f"{form}: {result.error or result.differences}")
            count += 1

        def test(body, caller, storage=False, *, helper_name="helper", caller_name="use"):
            nonlocal count
            file = "src/audio/example.c"
            source.write_text(body, encoding="utf-8", newline="\n")
            helper = Item(f"func_{pc:08X}", pc, 8, file, helper_name)
            use = Item(f"func_{pc + 8:08X}", pc + 8, len(caller) * 4, file, caller_name)
            unit = [helper, use, *_stub_rows(body, {helper_name, caller_name}, pc, image)]
            symbols = {x.symbol: x.address for x in unit}
            sections = {(file, ".data"): (addr, 4)} if storage else {}
            struct.pack_into(f">{2 + len(caller)}I", image, pc - BOOT, 0x03E00008, 0, *caller)
            results = compare([helper, use], source, tool, symbols, sections, image, unit)
            for result in results:
                if not result.passed:
                    raise ValueError(f"inline {result.item.symbol}: {result.error or result.differences}")
                count += 1
            return helper, unit, symbols, sections

        # A two-instruction leaf already performs the addition in its delay slot at -O2.
        test("static int helper(int n) { return n + 1; }\n"
             "int use(int n) { return helper(n) * 3; }\n",
             (0x24820001, 0x00027080, 0x01C27023, 0x03E00008, 0x01C01025))
        # A call inside a braced condition is not a second definition.
        test("static int helper(int n) { return n * 3 + 1; }\n"
             "int use(int n) { if (helper(n) > 9) { return n; } return 0; }\n",
             (0x00041080, 0x00441023, 0x24420001, 0x2841000A, 0x14200003,
              0x00001025, 0x03E00008, 0x00801025, 0x03E00008, 0))
        # Removing the increment also removes the helper's only initialized word.
        test("static int helper(int n) { static int x = 1; x += n; return x; }\n"
             "int use(int n) { return helper(n) + 3; }\n",
             (0x3C03800F, 0x8C639F10, 0x3C01800F, 0x00641821, 0x24620003, 0x03E00008, 0xAC239F10),
             storage=True)
        test("typedef struct { int a, b; } Pair;\n"
             "static Pair helper(int x) { Pair p; p.a = x + 1; p.b = x + 2; return p; }\n"
             "int use(int x) { Pair p = helper(x); return p.a + p.b; }\n",
             (0x27BDFFE8, 0x248E0001, 0x248F0002, 0xAFAF0004, 0xAFAE0000, 0x27B90000,
              0x8F210000, 0x27B80010, 0xAF010000, 0x8F2A0004, 0xAF0A0004, 0x8FAC0014,
              0x8FAB0010, 0x27BD0018, 0x03E00008, 0x016C1021))
        Path(folder, "helper.h").write_text(
            "static int helper(int x) { int y = x * 3; return y + 7; }\n",
            encoding="utf-8", newline="\n")
        test('#include "helper.h"\nint use(int x) { return helper(x) + 1; }\n',
             (0x00041080, 0x00441023, 0x03E00008, 0x24420008))

        # Legitimate runtime boolean, multi-return, pointer, float, side-effect and multi-call helpers.
        test("static int helper(int n) { return n > 5; }\n"
             "int use(int n) { if (helper(n)) return n; return 0; }\n",
             (0x28820006, 0x54400004, 0x00001025, 0x03E00008,
              0x00801025, 0x00001025, 0x03E00008, 0))
        test("static int helper(int n) { return n > 5; }\n"
             "int use(int n) { if (helper(n) == 0) return n; return 0; }\n",
             (0x28820006, 0x50400004, 0x00001025, 0x03E00008,
              0x00801025, 0x00001025, 0x03E00008, 0))
        test("static int helper(int n) { if (n > 0) return 1; return 2; }\n"
             "int use(int n) { return helper(n) + 5; }\n",
             (0x18800004, 0x24020002, 0x00001025, 0x03E00008,
              0x24420006, 0x03E00008, 0x24420005))
        test("static int helper(int n) { if (n > 0) return 1; return 3; }\n"
             "int use(int n) { if (helper(n) == 1) return n + 5; return 0; }\n",
             (0x18800003, 0x24010001, 0x10000002, 0x24020001, 0x24020003, 0x54410004,
              0x00001025, 0x03E00008, 0x24820005, 0x00001025, 0x03E00008, 0))
        test("static void *helper(void *q) { return q; }\n"
             "void *use(void *q) { return (char *)helper(q) + 4; }\n",
             (0x03E00008, 0x24820004))
        test("static int *helper(int *q, int i) { return q + i; }\n"
             "int use(int *q, int i) { return *helper(q, i); }\n",
             (0x00057080, 0x01C41021, 0x03E00008, 0x8C420000))
        test("static float helper(float x) { return x * 2.0f + 1.0f; }\n"
             "float use(float x) { return helper(x) + 3.0f; }\n",
             (0x460C6100, 0x3C013F80, 0x44813000, 0x3C014040,
              0x44814000, 0x46062000, 0x03E00008, 0x46080000))
        test("static int helper(int *q) { (*q)++; return 1; }\n"
             "int use(int *q) { return helper(q) + 5; }\n",
             (0x8C8E0000, 0x24020006, 0x25CF0001, 0x03E00008, 0xAC8F0000))
        test("static int helper(int x) { return x * 3 + 1; }\n"
             "int use(int n) { return helper(n) + helper(0); }\n",
             (0x00041080, 0x00441023, 0x03E00008, 0x24420002))

        # A helper inlined through another one, which has its own bare return.
        leaf, unit, symbols, sections = test(
            "static int leaf(int x) { return x * 3 + 1; }\n"
            "static int mid(int x) { return leaf(x) + 5; }\n"
            "int root(int x) { return mid(x) ^ 7; }\n",
            (0x00041080, 0x00441023, 0x24420006, 0x384E0007, 0x03E00008, 0x01C01025),
            helper_name="leaf", caller_name="root")
        # Requesting only the leaf must still verify it via mid -> root.
        single, = compare([leaf], source, tool, symbols, sections, image, unit)
        if not single.passed:
            raise ValueError(f"single-item leaf: {single.error or single.differences}")
        count += 1

        # Two-hop chain: root -> mid2 -> mid1 -> leaf.
        test("static int leaf(int x) { return x * 3 + 1; }\n"
             "static int mid1(int x) { return leaf(x) + 5; }\n"
             "static int mid2(int x) { return mid1(x) * 2; }\n"
             "int root(int x) { return mid2(x) ^ 7; }\n",
             (0x00041080, 0x00441023, 0x24420006, 0x00027040, 0x03E00008, 0x39C20007),
             helper_name="leaf", caller_name="root")

        # Void side-effecting chain: vroot -> vmid -> vleaf.
        test("static void vleaf(int *q) { *q += 3; }\n"
             "static void vmid(int *q) { vleaf(q); *q ^= 1; }\n"
             "void vroot(int *q) { vmid(q); }\n",
             (0x8C8E0000, 0x25CF0003, 0xAC8F0000, 0x39F90001, 0x03E00008, 0xAC990000),
             helper_name="vleaf", caller_name="vroot")

        # Mixed DAG: root1 -> mid -> leaf and root2 -> leaf.
        file = "src/audio/example.c"
        body = (
            "static int leaf(int x) { return x * 3 + 1; }\n"
            "static int mid(int x) { return leaf(x) + 5; }\n"
            "int root1(int x) { return mid(x) ^ 7; }\n"
            "int root2(int x) { return leaf(x) + 9; }\n")
        source.write_text(body, encoding="utf-8", newline="\n")
        r1_words = (0x00041080, 0x00441023, 0x24420006, 0x384E0007, 0x03E00008, 0x01C01025)
        r2_words = (0x00041080, 0x00441023, 0x03E00008, 0x2442000A)
        leaf_i = Item("func_80002000", pc, 8, file, "leaf")
        r1_i = Item("func_80002008", pc + 8, len(r1_words) * 4, file, "root1")
        r2_pc = pc + 8 + len(r1_words) * 4
        r2_i = Item(f"func_{r2_pc:08X}", r2_pc, len(r2_words) * 4, file, "root2")
        struct.pack_into(f">{2 + len(r1_words) + len(r2_words)}I", image, pc - BOOT,
                         0x03E00008, 0, *r1_words, *r2_words)
        dag_unit = [leaf_i, r1_i, r2_i, *_stub_rows(body, {"leaf"}, pc, image)]
        dag_syms = {x.symbol: x.address for x in dag_unit}
        for result in compare(dag_unit, source, tool, dag_syms, {}, image, dag_unit):
            if not result.passed:
                raise ValueError(f"dag {result.item.symbol}: {result.error or result.differences}")
            count += 1
    return count


def inline_rejections(check, by_name):
    """Reject stubs from fixed computations, ignored calls and unverified callers."""
    from check import Item, compare, compiler

    tool = compiler()
    count = 0

    pc = 0x80002000
    image = bytearray(pc - BOOT + 128)
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        draft = Path(folder, "bank_bad.c")
        bank = by_name["func_800BFA60"]
        caller_seq = by_name["func_800BFC68"]
        caller_vol = by_name["func_800BFCB0"]
        original = (ROOT / bank.file).read_text(encoding="utf-8")
        volume = (ROOT / caller_vol.file).read_text(encoding="utf-8")

        seq_loop = "    for (i = 0; i < f->seqCount;"
        bank_cases = (
            # An unused floating-point parameter still has an argument spill.
            ("float_arg", "static int func_800BFA60(float a) { return 1; }",
             seq_loop, "    if (func_800BFA60(1.0f) == 1) for (i = 0; i < f->seqCount;", caller_seq),
            ("double_arg", "static int func_800BFA60(double a) { return 1; }",
             seq_loop, "    if (func_800BFA60(1.0) == 1) for (i = 0; i < f->seqCount;", caller_seq),
            # call-site constant-folded guards (equality, inequality, truthiness, zero, compound).
            ("const_arg_eq1", "static int func_800BFA60(int a) { return a + 1; }",
             seq_loop, "    if (func_800BFA60(0) == 1) for (i = 0; i < f->seqCount;", caller_seq),
            ("const_arg_eq57", "static int func_800BFA60(int a) { return a + 57; }",
             seq_loop, "    if (func_800BFA60(0) == 57) for (i = 0; i < f->seqCount;", caller_seq),
            ("const_arg_gt56", "static int func_800BFA60(int a) { return a + 57; }",
             seq_loop, "    if (func_800BFA60(0) > 56) for (i = 0; i < f->seqCount;", caller_seq),
            ("const_arg_lt58", "static int func_800BFA60(int a) { return a + 57; }",
             seq_loop, "    if (func_800BFA60(0) < 58) for (i = 0; i < f->seqCount;", caller_seq),
            ("const_arg_truthy", "static int func_800BFA60(int a) { return a + 57; }",
             seq_loop, "    if (func_800BFA60(0)) for (i = 0; i < f->seqCount;", caller_seq),
            ("const_arg_eq0", "static int func_800BFA60(int a) { return a - 1; }",
             seq_loop, "    if (func_800BFA60(1) == 0) for (i = 0; i < f->seqCount;", caller_seq),
            ("const_arg_or", "static int func_800BFA60(int a) { return a + 57; }",
             seq_loop, "    if (func_800BFA60(0) == 57 || func_800BFA60(0) == 58) for (i = 0; i < f->seqCount;", caller_seq),
            ("voidp_guard", "static void *func_800BFA60(int a) { return (void *)(a + 1); }",
             seq_loop, "    if (func_800BFA60(0) == (void *)1) for (i = 0; i < f->seqCount;", caller_seq),
            ("branch_same", "static int func_800BFA60(int a) { if (a > 0) return 57; return 57; }",
             seq_loop, "    if (func_800BFA60(0) == 57) for (i = 0; i < f->seqCount;", caller_seq),
            ("macro_return", "#define RET(v) return (v)\nstatic int func_800BFA60(int a) { RET(a + 57); }",
             seq_loop, "    if (func_800BFA60(0) == 57) for (i = 0; i < f->seqCount;", caller_seq),
            # The caller can also fold a fixed result into an arithmetic expression.
            ("bank_sum", "static int func_800BFA60(int a) { int y = a * 3; return y - a * 3 + 1; }",
             seq_loop, "    for (i = func_800BFA60(offset) - 1; i < f->seqCount;", caller_seq),
            ("bank_sum_1", "static int func_800BFA60(int a) { return a + 1; }",
             seq_loop, "    for (i = func_800BFA60(0) - 1; i < f->seqCount;", caller_seq),
            ("bank_zero", "static int func_800BFA60(int a) { return a - 1; }",
             seq_loop, "    for (i = func_800BFA60(1); i < f->seqCount;", caller_seq),
            ("opaque_zero", "static int func_800BFA60(int a) { return a + 57; }",
             seq_loop, "    for (i = func_800BFA60(0) - 57; i < f->seqCount;", caller_seq),
            ("opaque_divisor", "static int func_800BFA60(int a) { return a + 126; }",
             "/ 127);", "/ func_800BFA60(1));", caller_vol),
            ("shifted_guard", "static int func_800BFA60(int a) { return a * 2 + 1; }",
             seq_loop, "    if (func_800BFA60(28) == 57) for (i = 0; i < f->seqCount;", caller_seq),
            ("bank_lit_127", "static int func_800BFA60(void) { return 127; }",
             "/ 127);", "/ func_800BFA60());", caller_vol),
        )
        for label, defn, target, repl, caller in bank_cases:
            pair = [bank, caller]
            if caller is caller_vol:
                # It has a file of its own. Plant the helper in front of it
                # and check the two as a unit.
                if volume.count(target) != 1:
                    raise ValueError(f"stale {caller.file} target: {target}")
                text = volume.replace(named("short func_800BFCB0"), named(defn + "\n\nshort func_800BFCB0"))
                text = text.replace(target, named(repl))
                pair = [replace(x, file="src/audio/example.c") for x in pair]
            else:
                text = _bank_with_helper(original, defn, target, repl)
            draft.write_text(text, encoding="utf-8", newline="\n")
            res_helper, res_caller = check(pair, draft)
            if not res_caller.passed:
                raise ValueError(f"{label}: expected caller {caller.symbol} to match PAL, got {res_caller.error or res_caller.differences}")
            if res_helper.passed or "no inline effect established for func_800BFA60" not in addressed(res_helper.error):
                raise ValueError(f"{label}: expected refusal, got passed={res_helper.passed} error={res_helper.error!r}")
            count += 1

        def test_reject(label, body, caller_words, expected_error, *,
                        helper_name="leaf", caller_name="root", expect_caller_pass=True):
            nonlocal count
            file = "src/audio/example.c"
            source = Path(folder, f"{label}.c")
            source.write_text(body, encoding="utf-8", newline="\n")
            helper = Item("func_80002000", pc, 8, file, helper_name)
            caller_item = Item("func_80002008", pc + 8, len(caller_words) * 4, file, caller_name)
            unit = [helper, caller_item, *_stub_rows(body, {helper_name, caller_name}, pc, image)]
            symbols = {x.symbol: x.address for x in unit}
            struct.pack_into(f">{2 + len(caller_words)}I", image, pc - BOOT, 0x03E00008, 0, *caller_words)
            res_helper, res_caller = compare([helper, caller_item], source, tool, symbols, {}, image, unit)
            if expect_caller_pass and not res_caller.passed:
                raise ValueError(f"{label}: caller failed unexpectedly: {res_caller.error or res_caller.differences}")
            if not expect_caller_pass and res_caller.passed:
                raise ValueError(f"{label}: caller passed unexpectedly")
            if res_helper.passed or expected_error not in res_helper.error:
                raise ValueError(f"{label}: expected {expected_error!r}, got passed={res_helper.passed} error={res_helper.error!r}")
            count += 1

        # A fixed result could have been a literal in the caller.
        test_reject("stride_refused",
                    "static int stride(void) { return 12; }\n"
                    "int use(int x) { return x + stride(); }\n",
                    (0x03E00008, 0x2482000C),
                    "no inline effect established for stride",
                    helper_name="stride", caller_name="use")

        # Immediate arithmetic in the delay slot and a conditional rounding step at -O2.
        for label, expr, arg in (("fixed_mul", "x * x + 3", "3"),
                                 ("fixed_halve", "x / 2", "24"),
                                 ("fixed_wide", "12LL", "0")):
            result = "long long" if label == "fixed_wide" else "int"
            test_reject(label,
                        f"static {result} leaf(int x) {{ return {expr}; }}\n"
                        f"int root(int x) {{ return x + (int)leaf({arg}); }}\n",
                        (0x03E00008, 0x2482000C), "no inline effect established for leaf")

        # A chain of helpers needs a verified root and a real effect.
        # The extra global function also refuses the finished root.
        test_reject("dead_mid",
                    "static int leaf(int x) { return x * 3 + 1; }\n"
                    "static int mid(int x) { return leaf(x) + 5; }\n"
                    "int root(int x) { return x ^ 7; }\n",
                    (0x03E00008, 0x38820007),
                    "unreferenced static function leaf")
        test_reject("unindexed_root",
                    "static int leaf(int x) { return x * 3 + 1; }\n"
                    "static int mid(int x) { return leaf(x) + 5; }\n"
                    "int unindexed_global(int x) { return mid(x); }\n"
                    "int root(int x) { return x ^ 7; }\n",
                    (0x03E00008, 0x38820007),
                    "unverified inline caller of leaf",
                    expect_caller_pass=False)
        test_reject("unindexed_cycle",
                    "static int leaf(int x) { return x * 3 + 1; }\n"
                    "static int mid2(int x);\n"
                    "static int mid1(int x) { return x > 0 ? mid2(x - 1) : leaf(x); }\n"
                    "static int mid2(int x) { return mid1(x - 1); }\n"
                    "int unindexed_global(int x) { return mid1(x); }\n"
                    "int root(int x) { return x ^ 7; }\n",
                    (0x03E00008, 0x38820007),
                    "unverified inline caller of leaf",
                    expect_caller_pass=False)
        test_reject("open_root",
                    "static int leaf(int x) { return x * 3 + 1; }\n"
                    "static int mid(int x) { return leaf(x) + 5; }\n"
                    "int root(int x) { return mid(x) ^ 7; }\n",
                    (0x00041080, 0x00441023, 0x24420006, 0x384E0009, 0x03E00008, 0x01C01025),
                    "unverified inline caller of leaf",
                    expect_caller_pass=False)
        test_reject("ignored_in_mid",
                    "static int leaf(int x) { return x * 3 + 1; }\n"
                    "static int mid(int x) { leaf(x); return x + 5; }\n"
                    "int root(int x) { return mid(x) ^ 7; }\n",
                    (0x24820005, 0x384E0007, 0x03E00008, 0x01C01025),
                    "no inline effect established for leaf")
        test_reject("fake_guard_in_mid",
                    "static int leaf(int a) { return a + 57; }\n"
                    "static int mid(int x) { if (leaf(0) == 57) return x + 5; return 0; }\n"
                    "int root(int x) { return mid(x) ^ 7; }\n",
                    (0x24820005, 0x384E0007, 0x03E00008, 0x01C01025),
                    "no inline effect established for leaf")
    return count
