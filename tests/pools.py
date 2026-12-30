"""Separate a string user from a switch owner in a tiny synthetic PAL image."""
from pathlib import Path
import struct
import tempfile

from rom import ROOT, BUILD, BOOT


def mixed_pool():
    from check import Item, compare, compiler
    from rebuild import verified_image

    source = ROOT / "tests/mixed_pool.c"
    tool = compiler()
    file = "src/example.c"
    # The two functions are adjacent in the object, apart in the test image.
    label = Item("func_80002000", 0x80002000, 12, file, "label")
    choose = Item("func_80002800", 0x80002800, 92, file, "choose")
    pool = 0x800E9F10
    sections = {(file, ".rodata"): (pool, 32),
                (file, ".switch.80002800.800E9F18"): (pool + 8, 24)}
    symbols = {"label": label.address, "choose": choose.address}
    image = bytearray(pool - BOOT + 32)
    # label returns the string via LUI and ADDIU, with the low half negative.
    struct.pack_into(">3I", image, label.address - BOOT, 0x3C02800F, 0x03E00008, 0x24429F10)
    # Six case blocks, each a return and a delay slot, start 36 bytes into choose.
    targets = [choose.address + 36 + i * 8 for i in range(6)]
    struct.pack_into(">8s6I", image, pool - BOOT, b"marker", *targets)

    def test(path, mappings, expected=""):
        result, = compare([label], path, tool, symbols, mappings, image, [label, choose])
        if (result.differences or (expected and expected not in result.error)
                or (not expected and not result.passed)):
            raise ValueError(f"mixed literal pool, expected {expected or 'match'}, "
                             f"got {result.error or result.differences or 'match'}")
        if not expected:
            data = {addr + i: byte for addr, body in result.initialized for i, byte in enumerate(body)}
            start = mappings[file, ".rodata"][0] + (0 if (file, ".strings") in mappings else 8)
            want = {pool + i: b for i, b in enumerate(b"marker\0\0")}
            want.update({start + i: b for i, b in enumerate(struct.pack(">6I", *targets))})
            if data != want:
                raise ValueError("linked pool lost bytes or included unmapped padding")

    test(source, sections)
    # The string comparison verifies the targets but the synthetic image
    # has no matching instructions for choose. Omit its switch from the ELF.
    results = compare([label, choose], source, tool, symbols, sections, image, [label, choose])
    linked = verified_image(results, sections)
    if results[1].passed or linked != {label.address: results[0].actual, pool: b"marker\0\0"}:
        raise ValueError("the ELF contains a switch table for an omitted function")
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        draft = Path(folder, "example.c")
        draft.write_text(source.read_text().replace("marker", "market"), newline="\n")
        test(draft, sections, "literal differs")
    test(source, {(file, ".rodata"): (pool, 32)}, "unsupported relocated literal")
    # IDO emits string literals before switch tables. Other translation
    # units can have their own strings between these two mapped ranges.
    numeric = pool + 64
    image.extend(bytes(64))
    struct.pack_into(">6I", image, numeric - BOOT, *targets)
    split = {(file, ".strings"): (pool, 8), (file, ".rodata"): (numeric, 24),
             (file, ".switch.80002800.800E9F50"): (numeric, 24)}
    test(source, split)
    struct.pack_into(">I", image, numeric - BOOT + 20, targets[0])
    test(source, split, "switch target at 800E9F64 differs")
    struct.pack_into(">I", image, pool - BOOT + 8, targets[1])
    test(source, sections, "switch target at 800E9F18 differs")
    return 5
