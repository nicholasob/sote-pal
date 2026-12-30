"""Prove the cartridge boundary using poisoned inputs and deliberate omissions."""
import csv
from dataclasses import replace
from itertools import chain
from types import SimpleNamespace

import cartridge
from lzh import HISTORY, LIMIT, MAX_LENGTH, ROOT, SYMBOLS, Tree, compress, main_block, tokens
from rom import BOOT, BOOT_DATA, MAIN, MAIN_END, original


def check_tokens():
    # A match that reaches exactly to the oldest valid byte. The same
    # substring one byte further back must be unavailable.
    for back in (HISTORY, HISTORY + 1):
        message = b"abc" + bytes(back - 3) + b"abc"
        match = list(tokens(message))[-1]
        if match != ((256, HISTORY - 1) if back == HISTORY else (ord("c"), None)):
            raise ValueError(f"wrong history limit at distance {back}")
    if list(tokens(b"A" * (MAX_LENGTH + 1))) != [(65, None), (MAX_LENGTH + 253, 0)]:
        raise ValueError("the encoder missed an overlapping maximum-length match")
    for size in (0, 1, 2, 3, 60, 61, 62, 63, 4036, 4096, 8193):
        data = (b"axz-axq-" * ((size + 7) // 8))[:size]
        reconstructed = bytearray()
        for symbol, distance in tokens(data):
            if distance is None:
                reconstructed.append(symbol)
            else:
                if not 0 <= distance < min(len(reconstructed), HISTORY):
                    raise ValueError("match outside sliding history")
                for _ in range(symbol - 253):
                    reconstructed.append(reconstructed[-distance-1])
        if reconstructed != data:
            raise ValueError(f"failed to encode {size} bytes")
    tree = Tree()
    for _ in range(LIMIT - SYMBOLS):
        tree.encode(0)
    if tree.weight[ROOT] != LIMIT:
        raise ValueError("premature Huffman rebuild")
    tree.encode(0)
    if tree.weight[ROOT] >= LIMIT or sum(tree.weight[i] for i, leaf in enumerate(tree.child)
                                         if leaf < 0) != tree.weight[ROOT]:
        raise ValueError("Huffman rebuild failed")
    raw = bytes(range(128)) * 10
    stream = compress(raw)
    block = main_block(raw)
    if len(block) % 16 or block != stream + raw[len(stream):len(block)]:
        raise ValueError("wrong bytes after last encoded bit")


def check_report(layout, header):
    """Read both address spaces from the actual TSV, including the unlisted tail."""
    for source in ("ELF", "IDO"):
        report = cartridge.manifest(layout, header, source)
        cursor = {"ROM": 0, "RAM": BOOT}
        rom = {}
        for row in csv.DictReader(report.splitlines(), delimiter="\t"):
            space = row["space"]
            address, length = int(row["start"], 16), int(row["size"])
            if cursor[space] != address or length <= 0:
                raise ValueError(f"{space} discontinuity at {address:08X}")
            cursor[space] += length
            if space == "ROM":
                label = row["source"]
                if label in rom:
                    raise ValueError(f"duplicate ROM label {label}")
                rom[label] = address, length
        if cursor != {"ROM": cartridge.CART_SIZE, "RAM": MAIN_END}:
            raise ValueError("incomplete cartridge report")
        if len(rom) != 42 or rom["external-tail"] != (0xBFDDF0, 8720):
            raise ValueError("wrong number of PAL ranges or wrong tail")
        for name, pos in (("bank", 0x10), ("table", 0x18), ("archive", 0x30),
                          ("sprites", 0x20), ("textures", 0x28)):
            address, length = rom["external-" + name]
            if header[pos:pos+8] != address.to_bytes(4, "big") + (address + length).to_bytes(4, "big"):
                raise ValueError(f"wrong external range for {name}")
        for i in range(32):
            start = int.from_bytes(header[0x40 + i*4:0x44 + i*4], "big")
            size = int.from_bytes(header[0xC1 + i*4:0xC4 + i*4], "big")
            if rom[f"external-resource-{i:02}"] != (start, size):
                raise ValueError(f"wrong external resource {i}")


def exercise(items, sections, memory, inputs):
    check_tokens()
    layout = cartridge.plan(items.values(), sections, inputs)
    rom = original()
    assets = cartridge.extract(layout, rom, memory)
    # The extractor must not see the original compressed main block. Replace
    # it and every owned byte, as well as every CPU gap, independently.
    poison = bytearray(memory)
    for addr, size in chain(layout.linked, layout.gaps):
        poison[addr-BOOT:addr-BOOT+size] = b"\xA5" * size
    hidden = bytearray(rom)
    first, end = cartridge.HEADER_SIZE, cartridge.NEXT_OFFSET
    hidden[first:end] = b"\x5A" * (end - first)
    if cartridge.extract(layout, hidden, poison) != assets:
        raise ValueError("external data depend on assembled bytes")

    # Supply synthetic bytes in all linked ranges, including the entry.
    # An unowned byte in code space must always stay zero.
    built = {a: bytes([1 + i % 255]) * n for i, (a, n) in enumerate(layout.linked)}
    image = cartridge.program(layout, built, assets.data)
    if len(image) != MAIN_END - BOOT:
        raise ValueError("wrong unpacked program size")
    for a, body in chain(built.items(), assets.data.items()):
        if image[a-BOOT:a-BOOT+len(body)] != body:
            raise ValueError(f"incorrect input for {a:08X}")
    for a, n in layout.gaps:
        if any(image[a-BOOT:a-BOOT+n]) or any(memory[a-BOOT:a-BOOT+n]):
            raise ValueError(f"unexpected nonzero gap at {a:08X}")

    def without(parts, addr):
        return {k: v for k, v in parts.items() if k != addr}

    def place(elf=built, data=assets.data):
        return cartridge.program(layout, elf, data)

    header = assets.data[BOOT_DATA]
    check_report(layout, header)

    def wrong_word(offset, value):
        altered = bytearray(header)
        altered[offset:offset+4] = value.to_bytes(4, "big")
        return cartridge.file_ranges(altered)

    blank = bytearray(memory)
    blank[BOOT_DATA-BOOT:BOOT_DATA-BOOT+len(header)] = bytes(len(header))
    examples = [
        (lambda: cartridge.plan(items.values(), sections | {("extra", ".other"): (MAIN, 4)}, inputs),
         "unsupported section"),
        (lambda: cartridge.plan(items.values(), sections | {("extra", ".switch.0.0"): (MAIN, 4)}, inputs),
         "unmapped switch"),
        (lambda: cartridge.manifest(layout, header, "external"), "invalid linked source"),
        (lambda: cartridge.file_ranges(header[:0x13F]), "truncated boot directory"),
        (lambda: wrong_word(0x10, cartridge.NEXT_OFFSET + 16), "invalid external file range"),
        (lambda: wrong_word(0x14, cartridge.NEXT_OFFSET), "invalid external file range"),
        (lambda: wrong_word(0x34, cartridge.CART_SIZE + 16), "invalid external file range"),
        (lambda: wrong_word(0x40, cartridge.NEXT_OFFSET), "invalid external file range"),
        (lambda: wrong_word(0xC0, 0x02000010), "unexpected PAL reader type"),
        (lambda: wrong_word(0xC0, 0x01000001), "invalid external file range"),
        (lambda: wrong_word(0x13C, 0x01FFFFF0), "invalid external file range"),
        (lambda: cartridge.extract(layout, rom, blank), "all-zero external range"),
        (lambda: cartridge.plan([it for it in items.values() if it.address != MAIN], sections, inputs),
         "unassigned cartridge interval"),
        (lambda: cartridge.plan(items.values(), sections, inputs[1:]), "unassigned cartridge interval"),
        (lambda: cartridge.plan(items.values(), sections, inputs + [dict(inputs[0], kind="other")]),
         "invalid extra range"),
        (lambda: cartridge.extract(replace(layout, external=(*layout.external, (MAIN, 16))), rom, memory),
         "external range enters CPU code"),
        (lambda: cartridge.program(replace(layout, external=(*layout.external, (0x80001BD0, 16))),
                                   built, assets.data), "invalid cartridge layout"),
        (lambda: cartridge.program(replace(layout, external=(*layout.external, (MAIN_END - 4, 16))),
                                   built, assets.data), "invalid cartridge layout"),
        (lambda: cartridge.program(replace(layout, external=(*layout.external, (BOOT - 8, 8))),
                                   built, assets.data), "invalid cartridge layout"),
        (lambda: cartridge.extract(layout, rom[:-1], memory), "unexpected cartridge or unpacked image size"),
        (lambda: cartridge.assemble(layout, built, replace(assets, prefix=b"")), "incorrect external"),
        (lambda: place(without(built, BOOT)), "missing or wrong-sized ELF"),
        (lambda: place(without(built, MAIN)), "missing or wrong-sized ELF"),
        (lambda: place(built | {MAIN: built[MAIN][:-4]}), "missing or wrong-sized ELF"),
        (lambda: place(built | {BOOT + 20: bytes(4)}), "unexpected ELF"),
        (lambda: place(data=assets.data | {MAIN: bytes(4)}), "unexpected external"),
        (lambda: place(data=without(assets.data, BOOT_DATA)), "missing or wrong-sized external"),
        (lambda: place(data=assets.data | {BOOT_DATA: header[:8] + bytes(8) + header[16:]}),
         "unexpected compressed main boundaries"),
        (lambda: cartridge.plan([*items.values(), SimpleNamespace(address=BOOT, size=4)], sections, inputs),
         "invalid cartridge range"),
        (lambda: cartridge.assemble(layout, built, replace(assets, suffix=b"")), "incorrect external"),
        (lambda: cartridge.verify(rom[:-1], rom), "cartridge size differs"),
        (lambda: cartridge.verify(hidden, rom), "cartridge differs"),
        (lambda: cartridge.verify(hidden, hidden), "unexpected cartridge SHA-256"),
        (lambda: main_block(b"A"), "does not fit"),
    ]
    for attempt, reason in examples:
        try:
            attempt()
        except ValueError as exc:
            if reason not in str(exc):
                raise
        else:
            raise ValueError(f"cartridge test missed {reason}")
    print(f"Cartridge input separation and compression controls passed ({len(examples)} faults)")
    return len(examples)
