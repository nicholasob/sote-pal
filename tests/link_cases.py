"""Small objects that the IDO link comparison must accept or refuse.

They need no compiler and contain no PAL bytes. merge() stands in for ld -r:
it appends the sections and moves the section-relative addends.
"""
from io import BytesIO
import struct

from elftools.elf.elffile import ELFFile

from rom import BOOT, MAIN_END, RAM_END
import ido_link
import ido_order

TEXT, POOL, RAM = BOOT + 0x1000, BOOT + 0x2000, 0x80100000
A, B = "src/a.c", "src/b.c"
RETURN = 0x03E00008, 0
KINDS = {"STT_OBJECT": 1, "STT_FUNC": 2}


def words(*values):
    data = b"".join(struct.pack(">I", v & 0xFFFFFFFF) for v in values)
    return data + bytes(-len(data) % 16)


def pointer(value, use=0x24420000):
    """lui and addiu, or another use of the low half, then the return."""
    return words(0x3C020000 | (value + 0x8000) >> 16 & 0xFFFF, use | value & 0xFFFF, *RETURN)


def function(name, code=words(*RETURN), refs=(), private=False, names=(), **sections):
    """One object with a single 16-byte function. names: (name, section or None, offset)."""
    symbols = [(n, s, at, 4, "STT_OBJECT") for n, s, at in names]
    if not private:
        symbols.append((name, ".text", 0, 16, "STT_FUNC"))
    return {".text": code, **{"." + k: v for k, v in sections.items()}}, symbols, list(refs), [name] if private else []


def elf(sections, symbols, refs, private, statics=()):
    """refs: (offset in .text, relocation type, symbol or section name)."""
    data, headers, names = bytearray(52), bytearray(40), bytearray(1)

    def add(name, kind, flags, body, link=0, info=0, entry=0):
        data.extend(bytes(-len(data) % 16))
        size = body if isinstance(body, int) else len(body)
        headers.extend(struct.pack(">10I", len(names), kind, flags, 0, len(data), size, link, info, 16, entry))
        names.extend(name.encode() + b"\0")
        data.extend(b"" if isinstance(body, int) else body)

    for name, body in sections.items():
        add(name, 8 if isinstance(body, int) else 1, 6 if name == ".text" else 3, body)
    order = list(sections)
    table, strings = bytearray(16), bytearray(1)
    for i, name in enumerate(order, 1):
        table += struct.pack(">IIIBBH", len(strings), 0, 0, 3, 0, i)
        strings += name.encode() + b"\0"
    for name, where, value, size, kind in symbols:
        table += struct.pack(">IIIBBH", len(strings), value, size, 0x10 | KINDS[kind], 0, order.index(where) + 1 if where else 0)
        strings += name.encode() + b"\0"
    number = {n: i for i, n in enumerate(order + [s[0] for s in symbols], 1)}
    add(".symtab", 2, 0, table, len(order) + 2, len(order) + 1, 16)
    add(".strtab", 3, 0, strings)
    if refs:
        add(".rel.text", 9, 0, b"".join(struct.pack(">II", at, number[n] << 8 | t) for at, t, n in refs), len(order) + 1, 1, 8)
    if private or statics:  # ECOFF names the private functions and BSS variables.
        start = len(data) + -len(data) % 16 + 96
        labels, rows = bytearray(1), bytearray()
        for name, pos in private:
            rows += struct.pack(">6I", len(labels), pos, 0x1C1 << 21,
                                len(labels), 16, (0x101 << 21) | (len(rows) // 12))
            labels += name.encode() + b"\0"
        for name, pos in statics:
            rows += struct.pack(">3I", len(labels), pos, 0x43 << 21)
            labels += name.encode() + b"\0"
        head, file = [0] * 24, [0] * 18
        head[0], head[8], head[9] = 0x7009 << 16, len(rows) // 12, start
        head[14], head[15] = len(labels), start + len(rows)
        head[18], head[19], file[3], file[5] = 1, head[15] + len(labels), len(labels), head[8]
        add(".mdebug", 0x70000005, 0, struct.pack(">24I", *head) + rows + labels + struct.pack(">18I", *file))
    add(".shstrtab", 3, 0, names + b".shstrtab\0")
    struct.pack_into(">16sHHIIIIIHHHHHH", data, 0, b"\x7fELF\x01\x02\x01", 1, 8, 1, 0, 0, len(data),
                     0x10000001, 52, 0, 0, 40, len(headers) // 40, len(headers) // 40 - 1)
    return bytes(data + headers)


def merge(objects):
    sections, symbols, refs, private = {}, {}, [], []
    for own, names, relocations, hidden in objects:
        base = {k: sections.get(k, 0) if isinstance(v, int) else len(sections.get(k, b"")) for k, v in own.items()}
        for k, v in own.items():
            sections[k] = base[k] + v if isinstance(v, int) else bytearray(sections.get(k, b"")) + v
        for name, where, value, size, kind in names:
            if where or name not in symbols:
                symbols[name] = name, where, value + base.get(where, 0), 0, kind
        for at, kind, name in relocations:
            at += base[".text"]
            if name in base and kind == 6:
                high, low = struct.unpack_from(">Hxxh", sections[".text"], at - 2)
                value = (high << 16) + low + base[name]
                struct.pack_into(">H", sections[".text"], at - 2, (value + 0x8000) >> 16 & 0xFFFF)
                struct.pack_into(">H", sections[".text"], at + 2, value & 0xFFFF)
            refs.append((at, kind, name))
        private += [(n, base[".text"]) for n in hidden]
    return elf(sections, symbols.values(), refs, private)


def cases():
    """Title, whether ld would reproduce the image, objects by file, section map and the code in the image."""
    name = f"D_{RAM:08X}"
    load = pointer(0), [(0, 5, name), (4, 6, name)]
    call = words(0x0C000000, 0, *RETURN), [(0, 4, "first")]
    back = words(*RETURN)
    jump = words(0x0C000000 | TEXT >> 2 & 0x3FFFFFF, 0, *RETURN)
    # A data label could otherwise encode exactly the intended address
    # without resolving the first function by its name.
    alias = f"D_{TEXT:08X}"
    yield "data alias for a linked function", False, {
        A: function("first"),
        B: function("second", pointer(0), [(0, 5, alias), (4, 6, alias)], names=[(alias, None, 0)])
    }, {}, back + pointer(TEXT), ()
    outside = TEXT + 0x100
    target = f"D_{outside:08X}"
    yield "jump to an external data symbol", False, {
        A: function("first"),
        B: function("second", call[0], [(0, 4, target)], names=[(target, None, 0)])
    }, {}, back + words(0x0C000000 | outside >> 2 & 0x3FFFFFF, 0, *RETURN), ()
    word = {(A, ".bss"): (RAM, 8)}
    apart = {(A, ".bss"): (RAM, 16), (B, ".bss"): (RAM + 0x100, 16)}
    for right, label in ((True, name), (False, "counter")):
        yield f"variable exported as {label}", right, {
            A: function("first", names=[(label, ".bss", 0)], bss=16),
            B: function("second", *load, names=[(name, None, 0)])}, word, back + pointer(RAM), ()
    for right in (True, False):
        user = function("second", *call)
        user[1].append(("first", None, 0, 0, "STT_FUNC"))
        yield f"call to a {'global' if right else 'private'} function", right, {
            A: function("first", private=not right), B: user}, {}, back + jump, ()
        yield f"exported variable {'at' if right else 'behind'} its address", right, {
            A: function("first", names=[(name, ".bss", 0 if right else 4)], bss=16), B: function("second")}, word, back * 2, ()
        # The objects leave a hole of 240 bytes between their private arrays.
        yield "end of a private array", right, {
            A: function("first", pointer(16), [(0, 5, ".bss"), (4, 6, ".bss")], bss=16),
            B: function("second", bss=16)}, apart, pointer(RAM + (16 if right else 256)) + back, ()
        yield "one-based index into a private array", right, {
            A: function("first", bss=16), B: function("second", pointer(-4), [(0, 5, ".bss"), (4, 6, ".bss")], bss=16)
        }, apart, back + pointer(RAM + (252 if right else 12)), ()
        # The image has zeros between the string and the double, which ldc1 reads.
        yield "alignment behind strings", right, {
            A: function("first", pointer(8, 0xD4400000), [(0, 5, ".rodata"), (4, 6, ".rodata")],
                        rodata=words(0x61626300, 0 if right else 1, 0x3FF00000, 0)), B: function("second")
        }, {(A, ".strings"): (POOL, 4), (A, ".rodata"): (POOL + 8, 8)}, pointer(POOL + 8, 0xD4400000) + back, words(
            0x61626300, 0, 0x3FF00000, 0)
    yield "unmapped small data", False, {
        A: function("first", sdata=words(1)), B: function("second")}, {}, back * 2, ()
    # No instruction refers to these variables. Only the symbols show the fault.
    for right in (True, False):
        yield f"unused variable {'at the end of' if right else 'behind'} the mapped bytes", right, {
            A: function("first", names=[("counter", ".bss", 4 if right else 8)], bss=16), B: function("second")
        }, word, back * 2, ()
        yield f"unused variable {'in one file' if right else 'defined by two files'}", right, {
            A: function("first", names=[("counter", ".bss", 0)], bss=16),
            B: function("second", names=[("other" if right else "counter", ".bss", 0)], bss=16)}, apart, back * 2, ()
    # The index gives the second function to the other file.
    both = {".text": back * 2}, [(n, ".text", 16 * i, 16, "STT_FUNC") for i, n in enumerate(("first", "second"))], [], []
    yield "function in another file's object", False, {A: both, B: ({".text": b""}, [], [], [])}, {}, back * 2, ()


def exercise(check):
    refused = 0
    for title, right, objects, sections, code, pool in cases():
        memory = bytearray(0x4000)
        memory[TEXT - BOOT:TEXT - BOOT + len(code)] = code
        memory[POOL - BOOT:POOL - BOOT + len(pool)] = pool
        files = [A, B]
        listed = [check.Item(f"func_{address:08X}", address, 16, f, symbol)
                  for f, symbol, address in ((A, "first", TEXT), (B, "second", TEXT + 16))]
        inputs = [elf(*x[:3], [(n, 0) for n in x[3]]) for x in objects.values()]
        linked = ELFFile(BytesIO(merge(objects.values())))
        try:
            for item, data in zip(listed, inputs):
                ido_link._inspect(check, item.file, data, [item], sections)
            imports = ido_link._externals(check, inputs, {i.symbol: i.address for i in listed}, listed, files, sections,
                                          merged=True)
            ido_link._definitions(check, linked, listed, TEXT)
            ido_order.verify(check, linked, files, inputs, TEXT, TEXT + len(code), sections, imports, bytes(memory))
        except ValueError as exc:
            if right:
                raise ValueError(f"refused {title} in an IDO link: {exc}") from exc
            refused += 1
        else:
            if not right:
                raise ValueError(f"accepted {title} in an IDO link")
    return refused + unused_function(check) + private_symbols(check) + section_order(check) + placements() + coverage(check)


def coverage(check):
    """Forgetting a group can leave every link we did run exactly right."""
    items = {name: check.Item(name, address, size, file, name)
             for name, address, size, file in (("first", TEXT, 16, A), ("second", TEXT + 16, 8, B))}
    sizes = {name: i.size for name, i in items.items()}
    files = {A, B, "src/storage.c"}
    strong = {"first": 16}
    if ido_link._coverage(items, sizes, strong, files, files) != {B: 1}:
        raise ValueError("wrong outstanding file count")
    if ido_link._coverage(items, sizes, sizes, files, files):
        raise ValueError("missed full section placement")
    wrong = (
        (strong, files, "missing function second"),
        (dict(sizes, extra=4), files, "unexpected function extra"),
        (dict(sizes, second=12), files, "wrong size for second"),
        (sizes, {A, B}, "missing object src/storage.c"),
        (sizes, files | {"src/extra.c"}, "unexpected object src/extra.c"),
    )
    for covered, linked, issue in wrong:
        try:
            ido_link._coverage(items, covered, strong, files, linked)
        except ValueError as exc:
            if issue not in str(exc):
                raise
        else:
            raise ValueError(f"unnoticed incomplete link check, {issue}")
    return len(wrong)


def private_symbols(check):
    """The instructions are identical in all these objects. No one reads the static."""
    def sample(proc=0, label=f"D_{RAM:08X}", offset=0, extra=()):
        return elf({".text": words(*RETURN), ".bss": 16}, [], [],
                   [("worker", proc)], [(label, offset), *extra])

    def verify(obj, result, base=RAM, placement=ido_order.ORDERED):
        ido_order.verify(check, ELFFile(BytesIO(result)), [A], [obj], TEXT, TEXT + 16,
                         {(A, ".bss"): (base, 8)}, {}, bytes(TEXT - BOOT) + words(*RETURN),
                         placement=placement)

    plain = sample()
    verify(plain, plain)
    other = sample(label=f"D_{RAM + 4:08X}")
    behind = sample(offset=8)
    duplicate = sample(extra=[("next", 0)])
    scratch = sample(label="scratch")
    verify(scratch, scratch)
    wrong = [
        ((plain, sample(proc=4)), "private procedures changed"),
        ((plain, sample(offset=4)), "private objects changed"),
        ((other, other), "merged private D_80100004 at"),
        ((behind, behind), "outside the mapped .bss"),
        ((duplicate, duplicate), "duplicate private definition"),
        ((scratch, scratch, MAIN_END - 16), "BSS outside RAM"),
        ((scratch, scratch, RAM_END), "BSS outside RAM"),
        ((scratch, scratch, RAM + 8, ido_order.TEXT), "merged .bss unaligned"),
    ]
    for args, reason in wrong:
        try:
            verify(*args)
        except ValueError as exc:
            if reason not in str(exc):
                raise
        else:
            raise ValueError(f"missed ECOFF error: {reason}")
    return len(wrong)


def unused_function(check):
    """ld gives another offset to a function that nothing calls."""
    first, second = function("first"), function("second")
    moved = second[0], [("second", ".text", 4, 16, "STT_FUNC")], [], []
    linked = ELFFile(BytesIO(merge([first, moved])))
    inputs = [elf(*x[:3], []) for x in (first, second)]
    memory = bytes(TEXT - BOOT) + words(*RETURN) * 2
    try:
        ido_order.verify(check, linked, [A, B], inputs, TEXT, TEXT + 32, {}, {}, memory)
    except ValueError as exc:
        if "merged second was moved" not in str(exc):
            raise
        return 1
    raise ValueError("accepted a moved function in an IDO link")


def section_order(check):
    """The same values at two addresses must still follow ld's input order."""
    values = words(0x41000000, 1)
    pair = [function(name, data=words(2), rodata=values, bss=16) for name in ("first", "second")]
    inputs = [elf(*part) for part in pair]
    joined = merge(pair)
    # As in the rail objects, both strings precede both numeric tails.
    memory = bytearray(POOL - BOOT + 24)
    memory[TEXT - BOOT:TEXT - BOOT + 32] = words(*RETURN) * 2
    memory[POOL - BOOT:] = values[:4] * 2 + values[4:8] * 2 + words(2)[:4] * 2
    sections = {}
    for i, f in enumerate((A, B)):
        sections[f, ".strings"] = POOL + i * 4, 4
        sections[f, ".rodata"] = POOL + 8 + i * 4, 4
        sections[f, ".data"] = POOL + 16 + i * 4, 4
        sections[f, ".bss"] = RAM + i * 16, 16

    def verify(mapping):
        ido_order.verify(check, ELFFile(BytesIO(joined)), [A, B], inputs, TEXT, TEXT + 32,
                         mapping, {}, memory, placement=ido_order.TEXT)

    verify(sections)
    for key in (".strings", ".rodata", ".data", ".bss"):
        wrong = dict(sections)
        wrong[A, key], wrong[B, key] = wrong[B, key], wrong[A, key]
        try:
            verify(wrong)
        except ValueError as exc:
            if f"merged {key} out of order" not in str(exc):
                raise
        else:
            raise ValueError(f"accepted reversed {key} addresses")
    return 4


def placements():
    """High-half carries of 1, -2 and 0, a shared high, and an absolute pointer."""
    from ido_pair import expected, references

    def example(refs):
        return elf(*function("read", refs=refs, data=words(1)))

    refs = [(0, 5, ".data"), (4, 6, ".data"), (8, 6, ".data"), (12, 2, ".data")]
    targets = references([example(refs)])
    if targets[".rodata"]:
        raise ValueError("unexpected constant reference in a data-only example")
    for x, y in ((0x80007FF8, 0x80008008), (0x80018008, 0x80007FF8), (0x80008008, 0x80008018)):
        def target(address):
            return pointer(address)[:8] + words(0x24430000 | ((address + 4) & 0xFFFF), address)[:8]

        memory = bytes(TEXT - BOOT) + target(x)
        actual = expected(memory, {".text": (TEXT, TEXT + 16)}, targets[".data"], y - x)
        if actual[".text"] != target(y):
            raise ValueError("wrong address or carry in a shifted final link")

    wrong = (
        ([example(refs[:1])], "missing low relocation"),
        ([example(refs + refs[-1:])], "two relocations"),
        ([example([(1, 2, ".data")])], "invalid relocation"),
        ([example([(16, 2, ".data")])], "invalid relocation"),
        ([example([(0, 4, ".data")])], "unexpected relocation"),
        ([example(refs)] * 2, "duplicate linked definition"),
    )
    for objects, error in wrong:
        try:
            references(objects)
        except ValueError as exc:
            if error not in str(exc):
                raise
        else:
            raise ValueError(f"accepted {error}")
    return len(wrong)
