"""Small independent MIPS fixtures for addresses near relocation boundaries."""
from pathlib import Path
import struct
import tempfile

import quotes
from rom import BOOT, BUILD, ROOT


def wide_loads(by_name, sections, memory):
    """A MIPS III ld must compare the low word as well as the high one."""
    from check import compare, compiler

    tool = compiler()
    symbols = {name: item.address for name, item in by_name.items()}
    masks = (("func_800C3338", 0x800EEEF0), ("func_800C33D8", 0x800EEEF8))
    for name, address in masks:
        item = by_name[name]
        damaged = bytearray(memory)
        damaged[address + 7 - BOOT] ^= 1
        result, = compare([item], ROOT / item.file, tool, symbols, sections, damaged)
        if f"literal differs at {address + 7:08X}" not in result.error:
            raise ValueError(f"{name} missed low byte of ld mask: {result.error or 'no error'}")
    return len(masks)


def relocation_controls():
    from check import Item, compare, compiler

    tool = compiler()
    pc, table = 0x80002000, 0x800EA1B0
    image = bytearray(table - BOOT + 16)
    struct.pack_into(">4f", image, table - BOOT, 1, 2, 3, 4)
    failures = positives = 0
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        source = Path(folder, "boundary.c")

        def test(name, code, words, file, kind, base, expected="", size=16, prefix=None,
                 extra=None, symbols=None, whole=False):
            nonlocal failures, positives
            source.write_text(quotes.named(code), newline="\n")
            item = Item(f"func_{pc:08X}", pc, len(words) * 4, file, name)
            struct.pack_into(f">{len(words)}I", image, pc - BOOT, *words)
            sections = {(file, kind): (base, size)} if kind else {}
            if prefix:
                sections[file, ".strings"] = prefix
            if extra:
                sections.update({(file, k): v for k, v in extra.items()})
            # Most fixtures describe one relocation without supplying all
            # the functions or data of the file. A whole fixture also has
            # to account for every definition and every mapped literal.
            unit = [item] if whole else None
            result, = compare([item], source, tool, {name: pc, **(symbols or {})}, sections, image, unit)
            if expected:
                if expected not in result.error:
                    raise ValueError(f"{name} expected {expected}, got {result.error or 'no error'}")
                failures += 1
            elif result.passed:
                positives += 1
            else:
                raise ValueError(f"{name} failed: {result.error or result.differences}")
            return result

        # With one-based input, the effective address is table + 4*i - 4.
        array = "const float tab[4] = { 1.0f, 2.0f, 3.0f, 4.0f };\n"
        indexed = "static " + array + "float at(int i) { return tab[i - 1]; }\n"
        read = (0x00047080, 0x3C01800F, 0x002E0821, 0x03E00008, 0xC420A1AC)
        test("at", indexed, read, "src/example.c", ".rodata", table)
        test("at", indexed.replace("4.0f", "5.0f"), read, "src/example.c", ".rodata",
             table, "literal differs")
        # A constant subscript uses a relocation to the named object. A
        # correct first word does not establish that the object matches.
        direct = array + "float first(void) { return tab[0]; }\n"
        load_first = (0x3C01800F, 0x03E00008, 0xC420A1B0)
        test("first", direct, load_first, "src/example.c", ".rodata", table)
        test("first", direct.replace("4.0f", "5.0f"), load_first, "src/example.c",
             ".rodata", table, "literal differs at 800EA1BD")
        end = array + "const float *end(void) { return &tab[4]; }\n"
        address = (0x3C02800F, 0x03E00008, 0x2442A1C0)
        test("end", end, address, "src/example.c", ".rodata", table)
        test("end", end.replace("&tab[4]", "&tab[5]"), address, "src/example.c",
             ".rodata", table, "outside mapped section")
        # A biased index may reach back one element. It cannot grant an
        # arbitrary positive displacement into an unchecked part of the image.
        file = "src/example.c"
        test("at", "static const float tab[8] = {1, 2, 3, 4, 99, 99, 99, 99};\n"
             "float at(int i) { return tab[i + 4]; }\n", read[:-1] + (0xC420A1C0,),
             file, ".rodata", table, "object outside .rodata")
        # A state record can start with a pointer into an array in the
        # same .data. Both the base and the addend belong to the initializer.
        pair = 0x800D3E80
        # A zero-filled alignment tail is not a definition of a second
        # variable. The load alone can match with the name left external.
        struct.pack_into(">2I", image, pair - BOOT, 1, 0)
        load_second = (0x3C02800D, 0x03E00008, 0x8C423E84)
        zeros = ("int D_800D3E80 = 1;\nint D_800D3E84 = 0;\n"
                 "int read_second(void) { return D_800D3E84; }\n")
        missing = zeros.replace("int D_800D3E84 = 0", "extern int D_800D3E84")
        test("read_second", zeros, load_second, file, ".data", pair, size=8)
        # With IDO's trailing alignment, the same object file also has 16 bytes.
        test("read_second", zeros, load_second, file, ".data", pair, ".data size differs", size=16)
        test("read_second", missing, load_second, file, ".data", pair, size=4)
        test("read_second", missing, load_second, file, ".data", pair,
             "external reference to local .data", size=8)
        # A negative addend on the next symbol reaches the alignment
        # before the double. The declared objects still end at the bound.
        biased = ("int D_800D3E80 = 1;\ndouble D_800D3E88 = 0.0;\n"
                  "extern int D_800D3E90[];\n"
                  "int read_second(void) { return D_800D3E90[-3]; }\n")
        test("read_second", biased, load_second, file, ".data", pair,
             "external reference to local .data", size=16)
        # A loop can compare its cursor to a table's end at the start of
        # the next file's data (func_80021420, 80022E1C). Forming this
        # pointer is valid. Loading the next word through it is not.
        before = "int D_800D3E80 = 1; extern int D_800D3E70[4];\n"
        end = "int *end(void) { return D_800D3E70 + 4; }\n"
        endpoint = (0x3C02800D, 0x03E00008, 0x24423E80)
        test("end", before + end, endpoint, file, ".data", pair, size=4)
        test("end", before.replace("[4]", "[3]") + end, endpoint, file, ".data", pair,
             "external reference to local .data", size=4)
        test("load", before + "int load(void) { return D_800D3E70[4]; }\n",
             (0x3C02800D, 0x03E00008, 0x8C423E80), file, ".data", pair,
             "external reference to local .data", size=4)
        sibling = missing + "int first(void) { return D_800D3E80; }\n"
        test("first", sibling, (0x3C02800D, 0x03E00008, 0x8C423E80), file, ".data",
             pair, "external reference to local .data", size=8)
        counter = ("unsigned long long D_80197CE0;\nextern int D_80197CE8;\n"
                   "int read_counter(void) { return D_80197CE8; }\n")
        load_count = (0x3C028019, 0x03E00008, 0x8C427CE8)
        test("read_counter", counter, load_count, file, ".bss", 0x80197CE0, size=8)
        overlap = counter.replace("D_80197CE0;", "D_80197CE0[2];")
        test("read_counter", overlap, load_count, file, ".bss", 0x80197CE0,
             "external reference to local .bss", size=16)
        struct.pack_into(">3I", image, pair - BOOT, 11, 22, pair + 4)
        setup = ("int D_800D3E80[2] = { 11, 22 };\n"
                 "int *D_800D3E88 = &D_800D3E80[1];\n"
                 "int *pick(void) { return D_800D3E88; }\n")
        fetch = (0x3C02800D, 0x03E00008, 0x8C423E88)
        ok = test("pick", setup, fetch, file, ".data", pair, size=12)
        if (pair, bytes(image[pair - BOOT:pair - BOOT + 12])) not in ok.initialized:
            raise ValueError("the pointer in .data was not relocated for the rebuilt image")
        test("pick", setup.replace("[1]", "[0]"), fetch, file, ".data", pair,
             ".data differs at 800D3E8B", size=12)
        private = ("static int tab[2] = { 11, 22 };\nstatic int *p = &tab[1];\n"
                   "int *pick(void) { return p; }\n")
        test("pick", private, fetch, file, ".data", pair, size=12)
        struct.pack_into(">I", image, pair - BOOT + 8, pair + 8)
        test("pick", setup.replace("[1]", "[2]"), fetch, file, ".data", pair, size=12)
        struct.pack_into(">I", image, pair - BOOT + 8, pair + 12)
        test("pick", setup.replace("[1]", "[3]"), fetch, file, ".data", pair,
             "pointer outside mapped object", size=12)

        # A table of callbacks must resolve to indexed entry points. Even
        # an in-range symbol or an addend landing on a second entry is
        # insufficient without the corresponding function ID.
        vector = ("typedef int (*Handler)(void *);\nextern int act(void *);\n"
                  "Handler D_800D3E80[2] = {0, act};\n"
                  "Handler pick(void) { return D_800D3E80[1]; }\n")
        proc = 0x80002100
        callbacks = {"act": proc, "func_80002100": proc, "func_80002110": proc + 16}
        struct.pack_into(">2I", image, pair - BOOT, 0, proc)
        test("pick", vector, load_second, file, ".data", pair, size=8, symbols=callbacks)
        for absent in ({}, {"act": proc}, {"act": pair, "func_800D3E80": pair}):
            test("pick", vector, load_second, file, ".data", pair,
                 "invalid callback", size=8, symbols=absent)
        struct.pack_into(">I", image, pair - BOOT + 4, proc + 16)
        test("pick", vector, load_second, file, ".data", pair,
             ".data differs", size=8, symbols=callbacks)
        test("pick", vector.replace("0, act", "0, (Handler)((char *)act + 16)"),
             load_second, file, ".data", pair, "invalid callback", size=8, symbols=callbacks)
        # A local string can be in an unsplit pool. A .data pointer to
        # it is safe only when the target pool has also been checked.
        pick = (0x3C02800D, 0x03E00008, 0x8C423E80)
        local_text = ('const char *D_800D3E80 = "abcdefg";\n'
                      'const char *pick(void) { return D_800D3E80; }\n')
        struct.pack_into(">I", image, pair - BOOT, table)
        struct.pack_into(">8s", image, table - BOOT, b"abcdefg")
        test("pick", local_text, pick, file, ".data", pair, size=4, extra={".rodata": (table, 8)})
        test("pick", local_text.replace("abcdefg", "abcdefh"), pick, file, ".data", pair,
             "literal differs", size=4, extra={".rodata": (table, 8)})
        test("pick", local_text, pick, file, ".data", pair, "unmapped", size=4)
        # The hint table uses external data symbols. The rebuilt image
        # includes their addresses, never the objects of an unverified file.
        target = 0x800D4384
        struct.pack_into(">I", image, pair - BOOT, target)
        struct.pack_into(">8s", image, target - BOOT, b"sample")
        hint = ("extern char D_800D4384[];\nchar *D_800D3E80 = D_800D4384;\n"
                "char *pick(void) { return D_800D3E80; }\n")
        result = test("pick", hint, pick, file, ".data", pair, size=4)
        if result.initialized != ((pair, struct.pack(">I", target)),):
            raise ValueError("unverified external data in the linked image")
        test("pick", hint.replace("D_800D4384", "D_800D4388"), pick, file, ".data", pair,
             ".data differs", size=4)
        for bad in ("D_80002000", "D_80190000", "D_800D4384_end", "D_800D3E81"):
            test("pick", hint.replace("D_800D4384", bad), pick, file, ".data", pair,
                 "invalid initializer", size=4)
        test("pick", hint.replace("= D_800D4384", "= D_800D4384 + 1"), pick,
             file, ".data", pair, "invalid initializer", size=4)
        test("pick", hint, pick, file, ".data", pair, "invalid initializer", size=4,
             extra={".rodata": (target, 8)})
        struct.pack_into(">4f", image, table - BOOT, 1, 2, 3, 4)
        struct.pack_into(">I", image, 0x800D3E80 - BOOT, 1)
        test("at", "int D_800D3E80 = 1;\nint at(int i) { return (&D_800D3E80)[i+197092]; }\n",
             (0x00047080, 0x3C028019, 0x004E1021, 0x03E00008, 0x8C424610),
             file, ".data", 0x800D3E80, "reference outside .data", 4)
        external = "external reference to local literal"
        test("at", "extern float D_800EA1AC[];\nfloat at(int i) { return D_800EA1AC[i]; }\n",
             read, file, ".rodata", table, external)
        reverse = "extern float D_800EA1B4[];\nfloat rev(int i) { return D_800EA1B4[-i]; }\n"
        test("rev", reverse, (0x00047023, 0x000E7880, 0x3C01800F, 0x002F0821, 0x03E00008, 0xC420A1B4),
             file, ".rodata", table, external, size=4)
        # A forward subscript of the next object does not back up into ours.
        test("rev", reverse.replace("-i", "i"), (*read[:-1], 0xC420A1B4),
             file, ".rodata", table, size=4)
        test("end", "extern float D_800EA1C0[];\nfloat *end(void) { return D_800EA1C0; }\n",
             address, file, ".rodata", table, external)
        test("leak", "extern float D_800DA1B0[];\n"
             "float leak(void) { return D_800DA1B0[0x3FFF] + D_800DA1B0[0x4000]; }\n",
             (0x3C0E800E, 0x25CEA1B0, 0x3C010001, 0x002E0821, 0xC4240000,
              0x3C010001, 0x002E0821, 0xC426FFFC, 0x03E00008, 0x46062000),
             "src/os/example.c", ".rodata", table, external)
        scheduled = ("extern float D_800DA1B0[];\nfloat at(int x) {\n"
                     "    int y = x + 1;\n"
                     "    return D_800DA1B0[0x3FFF] + (float)y + D_800DA1B0[0x4000];\n}\n")
        # mtc1 and cvt.s.w are independent of the effective address.
        words = (0x27BDFFF8, 0x248E0001, 0xAFAE0004, 0x8FB80004, 0x3C0F800E, 0x25EFA1B0,
                 0x44983000, 0x3C010001, 0x002F0821, 0x46803220, 0xC424FFFC, 0x3C010001,
                 0x002F0821, 0xC4300000, 0x27BD0008, 0x46082280, 0x03E00008, 0x460A8000)
        test("at", scheduled, words, "src/os/example.c", ".rodata", table, external)
        test("at", scheduled.replace("D_800DA1B0", "D_800DA1AC"),
             (*words[:5], 0x25EFA1AC, *words[6:]), "src/os/example.c", ".rodata", table)
        # A single address relocation can feed several independent loads.
        # Only the last one overlaps this file's numeric pool.
        base_reads = ("extern float D_800EA1A0[];\nfloat at(void) { "
                      "return D_800EA1A0[0] + D_800EA1A0[1] + D_800EA1A0[4]; }\n")
        words = (0x3C02800F, 0x2442A1A0, 0xC4440000, 0xC4460004, 0xC44A0010,
                 0x46062200, 0x03E00008, 0x46085000)
        test("at", base_reads, words, file, ".rodata", table, external)
        test("at", base_reads.replace("[4]", "[3]"), (*words[:4], 0xC44A000C, *words[5:]),
             file, ".rodata", table)

        # Starting and ending at the same object offset need not resolve
        # to the same virtual address when the linker separates two pools.
        strings = table - 64
        struct.pack_into(">8s", image, strings - BOOT, b"abcdefg")
        test("at", 'const char *msg(void) { return "abcdefg"; }\n' + indexed,
             read, file, ".rodata", table, prefix=(strings, 8))
        # A private constant following the prefix starts at the same
        # ELF offset as a one-past pointer to the final string.
        msg8 = 'const char *msg(void) { return "abcdefg"; }\n'
        ptr = msg8 + "static " + array + "const float *get_tab(void) { return tab; }\n"
        test("get_tab", ptr, (0x3C02800F, 0x03E00008, 0x2442A1B0),
             file, ".rodata", table, prefix=(strings, 8))
        test("get_tab", ptr.replace("4.0f", "5.0f"), (0x3C02800F, 0x03E00008, 0x2442A1B0),
             file, ".rodata", table, "literal differs", prefix=(strings, 8))
        struct.pack_into(">f", image, table - BOOT, 1.2345)
        test("ch", 'int ch(int i) { return "abcdefg"[i + 7]; }\n'
             'float number(void) { return 1.2345f; }\n',
             (0x3C02800F, 0x00441021, 0x03E00008, 0x9042A177),
             file, ".rodata", table, size=4, prefix=(strings, 8))
        independent = test("msg", msg8 + "float other(void) { return 9.0f; }\n",
                           (0x3C02800F, 0x03E00008, 0x2442A170),
                           file, ".rodata", table, size=4, prefix=(strings, 8))
        if independent.initialized != ((strings, b"abcdefg\0"),):
            raise ValueError("isolated string reference leaked a bad sibling")
        test("end", 'const char *end(void) { return "abcdefg" + 8; }\n'
             'float number(void) { return 1.2345f; }\n',
             (0x3C02800F, 0x03E00008, 0x2442A178), file, ".rodata", table,
             size=4, prefix=(strings, 8))
        # Two independent literal loads. A file with a fully verified pool
        # contributes both values even when we check just the first function.
        # A bad sibling must leave the good load usable, without contributing
        # any unchecked bytes from the other function to the linked image.
        floats = "float first(void) { return 1.2345f; }\nfloat second(void) { return -3000.0f; }\n"
        struct.pack_into(">f", image, table - BOOT + 4, -3000.0)
        for source_text, width in ((floats, 8), (floats.replace("-3000", "-3004"), 4)):
            result = test("first", source_text, load_first, file, ".rodata", table, size=8)
            expected = bytes(image[table - BOOT:table - BOOT + width])
            if result.initialized != ((table, expected),):
                raise ValueError(f"expected {width} verified bytes for an isolated load")
        struct.pack_into(">12s", image, strings - BOOT, b"hello world")
        struct.pack_into(">f", image, table - BOOT, 0.12345)
        test("add", 'float add(const char **o, float x) { *o = "hello world"; return x + 0.12345f; }\n',
             (0x3C0E800F, 0x25CEA170, 0xAC8E0000, 0x3C01800F, 0xC424A1B0,
              0x44856000, 0x03E00008, 0x46046000), file, ".rodata", table,
             size=4, prefix=(strings, 12))

        # A leading zero in an int table is data. Skipping it and reading
        # trailing alignment instead would turn {0,1,2,3} into {1,2,3,0}.
        msg = 'const char *msg(void) { return "hello world"; }\n'
        first_zero = msg + "static const int tab[4] = {0,1,2,3};\nint at(int i) { return tab[i]; }\n"
        fetch = (0x00047080, 0x3C02800F, 0x004E1021, 0x03E00008, 0x8C42A1B0)
        struct.pack_into(">4I", image, table - BOOT, 1, 2, 3, 0)
        wrong = test("at", first_zero, (*fetch[:-1], fetch[-1] - 4), file, ".rodata",
                     table, "literal differs", prefix=(strings, 12))
        if wrong.initialized:
            raise ValueError("unverified split pool in the linked image")
        struct.pack_into(">4I", image, table - BOOT, 0, 1, 2, 3)
        test("at", first_zero, fetch, file, ".rodata", table, prefix=(strings, 12))
        struct.pack_into(">2d", image, table - BOOT, 0, 1)
        test("at", msg + "static const double tab[2] = {0,1};\ndouble at(int i) { return tab[i]; }\n",
             (0x000470C0, 0x3C01800F, 0x002E0821, 0x03E00008, 0xD420A1B0),
             file, ".rodata", table, prefix=(strings, 12))

        # IDO also materializes a double with two word loads, including
        # the reversed FPU register order of the MIPS I profile.
        struct.pack_into(">d", image, table - BOOT, 1.23456789)
        arg = "extern void g(int a, double x);\n" + msg + "void f(void) { g(1, 1.23456789); }\n"
        call = (0x27BDFFE8, 0xAFBF0014, 0x3C01800F, 0x8C26A1B0, 0x8C27A1B4, 0x0C000840,
                0x24040001, 0x8FBF0014, 0x27BD0018, 0x03E00008, 0)
        test("f", arg, call, file, ".rodata", table, size=8, prefix=(strings, 12),
             symbols={"g": 0x80002100})
        test("f", msg + "double f(double x) { return x + 1.23456789; }\n",
             (0x3C01800F, 0xC425A1B0, 0xC424A1B4, 0x03E00008, 0x46246000),
             "src/os/pak_id.c", ".rodata", table, size=8, prefix=(strings, 12))
        image[table - BOOT + 7] ^= 1
        test("f", arg, call, file, ".rodata", table, "literal differs at 800EA1B7",
             size=8, prefix=(strings, 12), symbols={"g": 0x80002100})

        test("rd", "int D_80190000[0x2001]; int D_80198004;\n"
             "int rd(void) { return (&D_80198004)[-0x2001]; }\n",
             (0x3C028019, 0x03E00008, 0x8C420000), file, ".bss", 0x80190000, size=0x8008)
        # IDO sometimes completes the biased address before adding
        # the scaled subscript. Check both the prologue and the loop.
        biased = ("static int tab[4];\nint sum(int n) {\n"
                  "    int *p = tab - 1;\n    int s = 0, i;\n"
                  "    for (i = 1; i <= n; i++) s += p[i];\n    return s;\n}\n")
        sums = (0x00001825, 0x1880001F, 0x24020001, 0x30870003, 0x10E0000C,
                0x24E50001, 0x3C0F8019, 0x25EFFAEC, 0x00027080, 0x01CF3021,
                0x8CD80000, 0x24420001, 0x24C60004, 0x14A2FFFC, 0x00781821,
                0x24990001, 0x13220010, 0x3C098019, 0x2529FAEC, 0x00024080,
                0x01093021, 0x8CCA0000, 0x8CCB0004, 0x8CCC0008, 0x006A1821,
                0x8CCD000C, 0x006B1821, 0x24420004, 0x248E0001, 0x006C1821,
                0x24C60010, 0x15C2FFF5, 0x006D1821, 0x03E00008, 0x00601025)
        test("sum", biased, sums, file, ".bss", 0x8018FAF0)
        test("sum", biased.replace("tab - 1", "tab - 2"), sums, file, ".bss",
             0x8018FAF0, "reference outside .bss")
        test("bad", "static int tab[4];\nint *bad(void) { return tab - 1; }\n",
             (0x3C028019, 0x03E00008, 0x2442FAEC), file, ".bss", 0x8018FAF0,
             "reference outside .bss")
        struct.pack_into(">Q", image, table - BOOT, 1)
        test("wide", "static unsigned long long v = 1;\n"
             "unsigned long long wide(unsigned long long x) { v += x; return v; }\n",
             (0xAFA40000, 0xAFA50004, 0x3C0E800F, 0xDDCEA1B0, 0xDFAF0000, 0x3C01800F,
              0x01CFC02D, 0x0018183C, 0x0003183F, 0xFC38A1B0, 0x03E00008, 0x0018103F),
             "src/libc/wide_integer.c", ".data", table, size=8)

        # A MIPS I-style sequence of two word stores may share an upper half.
        # At 0x7FFC the second signed offset has crossed the 0x8000 boundary.
        # The ELF section is rounded to 16 in both builds. A private array
        # can end at byte 12 only when IDO actually declared that extent.
        clear = "static float v[3];\nvoid clear(void) { v[2] = 0; }\n"
        store = (0x44802000, 0x3C018019, 0x03E00008, 0xE424FAF8)
        test("clear", clear, store, file, ".bss", 0x8018FAF0, size=12)
        test("clear", clear, store, file, ".bss", 0x8018FAF0, ".bss size differs", size=16)
        test("clear", clear.replace("v[3]", "v[4]"), store, file, ".bss",
             0x8018FAF0, ".bss size differs", size=12)
        test("clear", clear, store, file, ".bss", 0x8018FAF0, ".bss size differs", size=8)
        for static in (True, False):
            for low in (0x7FF8, 0x7FFC):
                base = 0x80190000 + low
                obj = "pair" if static else f"D_{base:08X}"
                decl = "static " if static else ""
                code = (f"{decl}unsigned long long {obj};\n"
                        f"void clear_pair(void) {{ {obj} = 0; }}\n")
                words = (0x240E0000, 0x240F0000, 0x3C018019, 0xAC2E0000 + low,
                         0x03E00008, 0xAC2F0004 + low)
                test("clear_pair", code, words, "src/os/example.c", ".bss", base,
                     "shared HI16" if low == 0x7FFC else "", size=8)

        # IDO gives the 24-byte partially initialized structure an ELF
        # st_size of five. Neither the accessed field nor that number
        # describes all the bytes of the constant.
        image.extend(bytes(16))
        # The stride of a Vec3 subscript is 12 even when the load is four
        # bytes. The one-based bias reaches the address of the string pool
        # in the object, and the numeric pool after relocation.
        vectors = ("typedef struct { float x, y, z; } V;\n"
                   "const V tab[2] = { {1,2,3}, {4,5,6} };\n"
                   "float get_y(int i) { return tab[i - 1].y; }\n")
        struct.pack_into(">6f", image, table - BOOT, 1, 2, 3, 4, 5, 6)
        get_y = (0x00047080, 0x01C47023, 0x000E7080, 0x3C01800F, 0x002E0821, 0x03E00008, 0xC420A1A8)
        for storage in ("const", "static const"):
            code = vectors.replace("const", storage)
            test("get_y", code, get_y, file, ".rodata", table, size=24)
            test("get_y", msg + code, get_y, file, ".rodata", table, size=24, prefix=(strings, 12))
        record = ("typedef struct { int a, b, c, d, e, f; } Six;\n"
                  "const Six tab = { 1 };\n")
        get_a = "int get_a(void) { return tab.a; }\n"
        get_c = "int get_c(void) { return tab.c; }\n"
        first = (0x3C02800F, 0x03E00008, 0x8C42A1B0)
        third = (0x3C02800F, 0x03E00008, 0x8C42A1B8)
        for storage in ("const", "static const"):
            decl = record.replace("const", storage)
            struct.pack_into(">6I", image, table - BOOT, 1, 0, 0, 99, 0, 0)
            test("get_a", decl + get_a, first, file, ".rodata", table,
                 "literal differs at 800EA1BF", size=24)
            struct.pack_into(">6I", image, table - BOOT, 1, 0, 0, 0, 0, 0)
            test("get_c", decl + get_c, third, file, ".rodata", table, size=24)
            # A different object has an incorrect initializer. The first
            # one can still be compared and emitted in full on its own.
            ok = test("get_a", decl + "const int sibling[1] = { 99 };\n" + get_a,
                      first, file, ".rodata", table, size=28)
            if ok.initialized != ((table, struct.pack(">6I", 1, 0, 0, 0, 0, 0)),):
                raise ValueError(f"{storage} object's verified extent was truncated")
        test("get_a", record + get_a, first, file, ".rodata", table,
             "object outside .rodata", size=16)
        partial = ("int D_800D3E80[4] = { 1 };\n"
                   "int *D_800D3E90 = &D_800D3E80[2];\n"
                   "int *pick(void) { return D_800D3E90; }\n")
        struct.pack_into(">5I", image, pair - BOOT, 1, 0, 0, 0, pair + 8)
        test("pick", partial, (0x3C02800D, 0x03E00008, 0x8C423E90),
             file, ".data", pair, size=20)

        # Block-local statics may have the same spelling and different
        # lengths. IDO starts the second one at offset 16 even at -O3.
        two = ("void f(float x) { static float v[3]; v[2] = x; }\n"
               "void g(float x) { static float v[2]; v[1] = x; }\n")
        for profile in (file, "src/audio/example.c"):
            test("clear", clear, store, profile, ".bss", 0x8018FAF0, size=12)
            store_g = (0x3C018019, 0x03E00008, 0xE42CFB04)
            test("g", two, store_g, profile, ".bss", 0x8018FAF0, size=24)
            test("g", two, store_g, profile, ".bss", 0x8018FAF0, ".bss size differs", size=28)
        # A pointer initializer can refer to the end of a string even when
        # that ELF offset doubles as the start of the numeric pool.
        pick = "const char *pick(void) { return D_800D3E80; }\n"
        load_pointer = (0x3C02800D, 0x03E00008, 0x8C423E80)
        number = "float number(void) { return 1.2345f; }\n"
        named = ("const char D_800EA170[8] = {'a','b','c','d','e','f','g',0};\n"
                 "const char *D_800D3E80 = D_800EA170 + 8;\n")
        literal = 'const char *D_800D3E80 = "abcdefg" + 8;\n'
        struct.pack_into(">8s", image, strings - BOOT, b"abcdefg")
        struct.pack_into(">f", image, table - BOOT, 1.2345)
        for decl in (named, literal):
            struct.pack_into(">I", image, pair - BOOT, table)
            test("pick", decl + pick + number, load_pointer, file, ".data", pair,
                 ".data differs", size=4, prefix=(strings, 8), extra={".rodata": (table, 4)})
            struct.pack_into(">I", image, pair - BOOT, strings + 8)
            test("pick", decl + pick + number, load_pointer, file, ".data", pair,
                 size=4, prefix=(strings, 8), extra={".rodata": (table, 4)})
        # A section relocation to a private array at the same offset
        # belongs to the numeric pool and must check all its bytes.
        to_array = (msg8 + "static const int tab[2] = {1, 2};\n"
                    "const int *D_800D3E80 = tab;\n"
                    "const int *pick(void) { return D_800D3E80; }\n")
        struct.pack_into(">2I", image, table - BOOT, 1, 2)
        test("pick", to_array, load_pointer, file, ".data", pair, ".data differs",
             size=4, prefix=(strings, 8), extra={".rodata": (table, 8)})
        struct.pack_into(">I", image, pair - BOOT, table)
        test("pick", to_array, load_pointer, file, ".data", pair,
             size=4, prefix=(strings, 8), extra={".rodata": (table, 8)})
        test("pick", to_array.replace("{1, 2}", "{1, 3}"), load_pointer, file, ".data",
             pair, "literal differs", size=4, prefix=(strings, 8), extra={".rodata": (table, 8)})
        # The next pool may start after a four-byte alignment gap.
        aligned = ('const char *D_800D3E80 = "hello world" + 12;\n' + pick +
                   "double num(double x) { return x + 1.23456789; }\n")
        struct.pack_into(">12s", image, strings - BOOT, b"hello world")
        struct.pack_into(">d", image, table - BOOT, 1.23456789)
        struct.pack_into(">I", image, pair - BOOT, strings + 12)
        test("pick", aligned, load_pointer, file, ".data", pair, size=4,
             prefix=(strings, 12), extra={".rodata": (table, 8)})
        test("pick", aligned.replace("+ 12", "+ 13"), load_pointer, file, ".data", pair,
             "string alignment gap", size=4, prefix=(strings, 12), extra={".rodata": (table, 8)})

        # IDO gives a global .ascii array an ELF size of zero. Verify its
        # actual extent, including the terminator, from the storage listing.
        for kind, base, qualifier in ((".data", pair, ""), (".rodata", table, "const ")):
            text = (f'{qualifier}char D_{base:08X}[] = "abcdefg";\n'
                    f'{qualifier}char *p(void) {{ return D_{base:08X}; }}\n')
            ptr = (0x3C020000 | ((base + 0x8000) >> 16), 0x03E00008, 0x24420000 | (base & 0xFFFF))
            struct.pack_into(">8s", image, base - BOOT, b"abcdefg")
            test("p", text, ptr, file, kind, base, size=8)
            test("p", text, ptr, file, kind, base, "object outside", size=7)

        # A one-based index can also count down. A reverse word load may
        # start from the exclusive end, but no further beyond the array.
        for kind, base, decl in ((".data", pair, "int D_800D3E80[4] = {1,2,3,4};"),
                                 (".bss", 0x8018FAF0, "int D_8018FAF0[4];"),
                                 (".rodata", table, "static const int tab[4] = {1,2,3,4};"),
                                 (".rodata", table, "const int tab[4] = {1,2,3,4};")):
            if kind != ".bss":
                struct.pack_into(">4I", image, base - BOOT, 1, 2, 3, 4)
            obj = "tab" if kind == ".rodata" else f"D_{base:08X}"
            rev = decl + f"\nint rev(int i) {{ return {obj}[4 - i]; }}\n"
            words = (0x00047080, 0x000E7823, 0x3C020000 | ((base + 16 + 0x8000) >> 16),
                     0x004F1021, 0x03E00008, 0x8C420000 | ((base + 16) & 0xFFFF))
            test("rev", rev, words, file, kind, base)
            test("rev", rev.replace("4 - i", "5 - i"), (*words[:-1], words[-1] + 4),
                 file, kind, base, "outside")

        # Full files. An unused constant can be read by a different file.
        # Dropping it from the image must never turn a wrong file into a match.
        one = "int one(void) { return 1; }\n"
        ret_one = (0x03E00008, 0x24020001)
        struct.pack_into(">4f", image, table - BOOT, 1, 2, 3, 4)
        test("one", array + one, ret_one, file, ".rodata", table, whole=True)
        test("one", array.replace("4.0f", "5.0f") + one, ret_one, file, ".rodata", table,
             "literal differs at 800EA1BD", whole=True)
        test("one", one, ret_one, file, ".rodata", table, "missing literal pool", whole=True)
        for decl, kind in (("int spare = 5;", ".data"), ("int spare[4];", ".bss"),
                           ("const int spare[2] = {5, 6};", ".rodata")):
            test("one", decl + "\n" + one, ret_one, file, None, 0, "unmapped " + kind, whole=True)
        # Contrast a real one-past pointer with the start of an extra string
        # at the same address, both in code and in a .data initializer.
        test("end", array + "const float *end(void) { return tab + 4; }\n",
             address, file, ".rodata", table, whole=True)
        more = 'const char *end(void) { return "WRONG!!"; }\n'
        test("end", array + more, address, file, ".rodata", table, "unmapped literal", whole=True)
        struct.pack_into(">I", image, pair - BOOT, table + 16)
        for target, reason in (("tab + 4", ""), ('"WRONG!!"', "unmapped literal")):
            decl = f"const void *D_800D3E80 = {target};\n"
            test("one", array + decl + one, ret_one, file, ".data", pair, reason, size=4,
                 extra={".rodata": (table, 16)}, whole=True)

        # A local declaration of another file's symbol, or the indexed
        # function's old name, must not inherit its link address.
        for qualifier, name, addr in (("static ", "twice", pc + 0x80), ("", "twice", pc + 0x80),
                                      ("", "func_80002000", pc)):
            duplicate = f"{qualifier}int {name}(int x) {{ return x * 3; }}\n"
            test("one", one + duplicate, ret_one, file, None, 0, "defined outside",
                 symbols={name: addr}, whole=True)
        test("one", one + "int extra(int x) { return x * 3; }\n", ret_one, file,
             None, 0, "unindexed function", whole=True)

        # Same-unit callbacks can have a named function relocation or a
        # .text addend. An interior target cannot stand for a callback.
        for qualifier in ("", "static "):
            act = qualifier + "int act(int x) { return x + 1; }\n"
            decl = "int (*D_800D3E80)(int) = act;\n"
            ret_x = (0x03E00008, 0x24820001)
            struct.pack_into(">I", image, pair - BOOT, pc)
            test("act", act + decl, ret_x, file, ".data", pair, size=4, whole=True)
            struct.pack_into(">I", image, pair - BOOT, pc + 4)
            test("act", act + decl, ret_x, file, ".data", pair, ".data differs", size=4, whole=True)
            inside = decl.replace("= act", "= (int (*)(int))((char *)act + 4)")
            test("act", act + inside, ret_x, file, ".data", pair, "invalid callback", size=4, whole=True)
        bss = 0x8018FAF0
        for offset, reason in ((0, ""), (2, ""), (4, ""), (5, "pointer outside mapped object")):
            struct.pack_into(">I", image, pair - BOOT, bss + offset * 4)
            pointer = f"static int buf[4];\nint *D_800D3E80 = buf + {offset};\n"
            test("one", pointer + one, ret_one, file, ".data", pair, reason, size=4,
                 extra={".bss": (bss, 16)}, whole=True)

        # Both inputs have the same scale before the final addition. A
        # one-based access is in range, a two-record displacement is not.
        for fields, stride, scale in (
            ("a,b,c", 12, (0x00047080, 0x00057880, 0x01E57823, 0x01C47023, 0x000E7080, 0x000F7880)),
            ("a,b,c,d", 16, (0x00047100, 0x00057900)),
        ):
            decl = "typedef struct { float " + fields + "; } Vec;\nstatic Vec tab[4];\n"
            for index in (1, 2):
                fetch = f"float get(int i, int j) {{ return tab[i + j - {index}].b; }}\n"
                lo = (bss + 4 - stride * index) & 0xFFFF
                words = (*scale, 0x01CFC021, 0x3C018019, 0x00380821, 0x03E00008, 0xC4200000 | lo)
                test("get", decl + fetch, words, file, ".bss", bss,
                     "reference outside" if index == 2 else "", size=4 * stride, whole=True)
    return positives, failures
