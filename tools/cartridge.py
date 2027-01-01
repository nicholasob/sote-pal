"""Assemble the PAL cartridge from verified ELF ranges and local external inputs."""
from dataclasses import dataclass
from hashlib import sha256
import os
import struct
import tempfile

import rom
from lzh import compress, main_block
from rom import BOOT, BOOT_DATA, MAIN, CODE_END, MAIN_END, ROM_HASH, ROM_SIZE

HEADER_SIZE = 0x1000
MAIN_OFFSET = HEADER_SIZE + (MAIN - BOOT)
NEXT_OFFSET = 0x84350
CART_SIZE = ROM_SIZE
ENTRY_SIZE = 20
EXTERNAL_KINDS = ("data", "rsp-code", "rsp-data")
# Verify both the destinations and the data, including the two ROM slices.
INPUT_HASH = "2b3c580fdc2b60da75ac449ebadaaf37731cdc4f0f991e3e923d19c554387ac8"


@dataclass(frozen=True)
class Plan:
    linked: tuple
    external: tuple
    gaps: tuple
    kinds: tuple

    def __post_init__(self):
        # The three sources must partition RAM. Validate before any slicing
        # so negative offsets, gaps and overlapping assignments cannot slip in.
        spans = [(a, n, name) for name, group in (
            ("ELF", self.linked), ("external", self.external), ("zero", self.gaps)
        ) for a, n in group]
        cursor = BOOT
        for addr, size, kind in sorted(spans):
            end = addr + size
            code = BOOT <= addr < end <= BOOT_DATA or MAIN <= addr < end <= CODE_END
            data = BOOT_DATA <= addr < end <= MAIN or CODE_END <= addr < end <= MAIN_END
            if kind == "external" and code:
                raise ValueError(f"external range enters CPU code at {addr:08X}")
            if addr != cursor or not (code or data):
                raise ValueError(f"invalid cartridge layout at {addr:08X}")
            cursor = end
        if cursor != MAIN_END:
            raise ValueError(f"incomplete cartridge layout ending at {cursor:08X}")
        if len(self.kinds) != len(self.external) or any(k not in EXTERNAL_KINDS for k in self.kinds):
            raise ValueError("invalid external labels")


@dataclass(frozen=True)
class Inputs:
    prefix: bytes
    data: dict
    suffix: bytes


def bundle(plan, assets):
    """Do not store any unpacked CPU code or the original compressed main block."""
    return b"".join([assets.prefix, *(assets.data[a] for a, _ in plan.external), assets.suffix])


def inputs(plan, raw):
    """The two ROM ranges enclose only the explicit, nonzero RAM inputs."""
    digest = sha256(struct.pack(">I", len(plan.external)))
    for (address, size), kind in zip(plan.external, plan.kinds, strict=True):
        digest.update(struct.pack(">II", address, size))
        digest.update(kind.encode("ascii") + b"\0")
    digest.update(raw)
    if digest.hexdigest() != INPUT_HASH:
        raise ValueError("external inputs differ from PAL, check the bundle and docs/rom-inputs.tsv")
    pos = HEADER_SIZE
    parts = {}
    for address, size in plan.external:
        parts[address] = raw[pos:pos + size]
        pos += size
    if len(raw) - pos != CART_SIZE - NEXT_OFFSET:
        raise ValueError("input table and bundle disagree")
    return Inputs(raw[:HEADER_SIZE], parts, raw[pos:])


def plan(items, sections, inputs):
    """Use explicit ranges for everything except natural 16-byte alignment."""
    spans = [(BOOT, ENTRY_SIZE, "code")]
    spans.extend((item.address, item.size, "code") for item in items)
    for (path, section), (addr, size) in sections.items():
        if section == ".bss":
            continue
        if section.startswith(".switch."):
            # The checker adds a view into an existing literal pool for each
            # verified jump table. Its bytes count once, with the parent.
            origin, length = sections.get((path, ".rodata"), (0, 0))
            if not origin <= addr < addr + size <= origin + length:
                raise ValueError(f"unmapped switch at {addr:08X}")
            continue
        if section not in (".strings", ".rodata", ".data"):
            raise ValueError(f"unsupported section {section}")
        spans.append((addr, size, "data" if section == ".data" else "rodata"))
    labels = {}
    for row in inputs:
        addr, size = int(row["vram"], 16), int(row["size"])
        if row["kind"] not in (*EXTERNAL_KINDS, "zero"):
            raise ValueError(f"invalid extra range at {addr:08X}")
        labels[addr] = row["kind"]
        spans.append((addr, size, "zero" if row["kind"] == "zero" else "external"))

    linked, external, gaps = [], [], []
    cursor = BOOT
    last = None
    for addr, size, kind in sorted(spans):
        end = addr + size
        code = BOOT <= addr < end <= BOOT_DATA or MAIN <= addr < end <= CODE_END
        if addr < cursor or size <= 0 or (kind != "zero" and (kind == "code") != code):
            raise ValueError(f"invalid cartridge range at {addr:08X}")
        if addr > cursor:
            if addr != ((cursor + 15) & ~15):
                raise ValueError(f"unassigned cartridge interval at {cursor:08X}")
            gaps.append((cursor, addr - cursor))
        if kind == "external":
            external.append((addr, size))
        elif kind == "zero":
            gaps.append((addr, size))
        elif addr == cursor and kind == last:
            base, previous = linked.pop()
            linked.append((base, previous + size))
        else:
            linked.append((addr, size))
        cursor, last = end, kind
    return Plan(tuple(linked), tuple(external), tuple(gaps), tuple(labels[a] for a, _ in external))


def extract(layout, original, decoded):
    """Read only the two outer cartridge ranges and the unmapped data intervals."""
    if len(original) != CART_SIZE or len(decoded) != MAIN_END - BOOT:
        raise ValueError("unexpected cartridge or unpacked image size")
    data = {addr: decoded[addr-BOOT:addr-BOOT+size] for addr, size in layout.external}
    for address, payload in data.items():
        if not any(payload):
            raise ValueError(f"all-zero external range at {address:08X}")
    return Inputs(original[:HEADER_SIZE], data, original[NEXT_OFFSET:])


def require(parts, wanted, label):
    sizes = {addr: len(data) for addr, data in parts.items()}
    for addr, size in wanted:
        if sizes.pop(addr, None) != size:
            raise ValueError(f"missing or wrong-sized {label} range at {addr:08X}")
    if sizes:
        raise ValueError(f"unexpected {label} range at {min(sizes):08X}")


def program(layout, linked, data):
    """Place the linked sections and external data in fresh, zeroed address space."""
    require(linked, layout.linked, "ELF")
    require(data, layout.external, "external")
    buf = bytearray(MAIN_END - BOOT)
    for parts in (linked, data):
        for addr, part in parts.items():
            pos = addr - BOOT
            buf[pos:pos+len(part)] = part
    flag, start, end = struct.unpack_from(">HII", buf, BOOT_DATA - BOOT + 6)
    if (flag, start, end) != (1, MAIN_OFFSET, NEXT_OFFSET):
        raise ValueError("unexpected compressed main boundaries in loader data")
    return bytes(buf)


def assemble(layout, linked, assets, *, mod=False, main_entry=None):
    """Rebuild the loader and packed main program from the linked sections."""
    if len(assets.prefix) != HEADER_SIZE or len(assets.suffix) != CART_SIZE - NEXT_OFFSET:
        raise ValueError("incorrect external cartridge extent")
    image = program(layout, linked, assets.data)
    loader = image[:MAIN-BOOT]
    main = image[MAIN-BOOT:]
    if mod:
        # decodeHuffmanLzss stops at the decompressed byte count. Preserve the
        # directory, all file offsets and the original size of the DMA.
        block = compress(main, compact=True)
        room = NEXT_OFFSET - MAIN_OFFSET - len(block)
        if room < 0:
            raise ValueError(f"modified program exceeds the packed PAL slot by {-room} bytes")
        print(f"Packed {len(block)} bytes with {room} bytes free in the main program slot")
        body = b"".join((assets.prefix, loader, block, bytes(room), assets.suffix))
        if main_entry is None:
            raise ValueError("missing mod entry point")
        if rom.run_loader(body, main_entry) != main:
            raise ValueError("the compiled loader could not reproduce the modified program")
        return update_checksum(body)
    block = main_block(main)
    if len(block) != NEXT_OFFSET - MAIN_OFFSET:
        raise ValueError(f"packed main block has unexpected size {len(block)}")
    return b"".join((assets.prefix, loader, block, assets.suffix))


def update_checksum(body):
    """Recalculate the two cartridge header check words for a custom build."""
    import ipl3checksum

    checksum = ipl3checksum.calculateChecksumAutodetect(body)
    if checksum is None or len(body) != CART_SIZE:
        raise ValueError("could not calculate the N64 header checksum")
    return body[:0x10] + struct.pack(">II", *checksum) + body[0x18:]


def verify(output, reference):
    if len(output) != len(reference):
        raise ValueError(f"cartridge size differs ({len(output)} vs {len(reference)})")
    if output != reference:
        pos = next(i for i, (x, y) in enumerate(zip(output, reference)) if x != y)
        raise ValueError(f"cartridge differs at ROM offset {pos:#x}")
    digest = sha256(output).hexdigest()
    if digest != ROM_HASH:
        raise ValueError(f"unexpected cartridge SHA-256 {digest}")
    return digest


def file_ranges(header):
    """Read the five start/end pairs and the 32 slots of src/boot.h."""
    if len(header) < 0x140:
        raise ValueError("truncated boot directory")
    # guess: names follow the uses in sound_driver.c and resource_load.c.
    names = ("bank", "table", "sprites", "textures", "archive")
    runs = [(*struct.unpack_from(">II", header, 0x10 + 8*i), name)
            for i, name in enumerate(names)]
    for i in range(32):
        address, = struct.unpack_from(">I", header, 0x40 + 4*i)
        descriptor, = struct.unpack_from(">I", header, 0xC0 + 4*i)
        kind, size = descriptor >> 24, descriptor & 0xFFFFFF
        if kind != 1:
            raise ValueError(f"unexpected PAL reader type in slot {i}")
        runs.append((address, address + size, f"resource-{i:02}"))

    # The archive precedes the sprites on the cartridge. Preserve the
    # directory indices even when walking by increasing ROM address.
    cursor = NEXT_OFFSET
    rows = []
    for address, end, name in sorted(runs):
        if address != cursor or not address < end <= CART_SIZE or (address | end) & 15:
            raise ValueError(f"invalid external file range for {name} at {address:08X}")
        rows.append((address, end - address, "external-" + name))
        cursor = end
    if cursor < CART_SIZE:
        rows.append((cursor, CART_SIZE - cursor, "external-tail"))
    return rows


def manifest(layout, header, source="ELF", *, mod=False):
    if source not in ("ELF", "IDO"):
        raise ValueError("invalid linked source")
    if mod:
        rows = [("ROM", 0, 16, "external-header"),
                ("ROM", 16, 8, "computed-checksum"),
                ("ROM", 24, 40, "external-header")]
    else:
        rows = [("ROM", 0, 64, "external-header")]
    rows.extend([("ROM", 64, HEADER_SIZE - 64, "external-boot"),
                 ("ROM", HEADER_SIZE, MAIN_OFFSET - HEADER_SIZE, "loader"),
                 ("ROM", MAIN_OFFSET, NEXT_OFFSET - MAIN_OFFSET, "recompressed")])
    rows.extend(("ROM", *row) for row in file_ranges(header))
    for spans, label in ((layout.linked, source), (layout.gaps, "zero")):
        rows.extend(("RAM", a, n, label) for a, n in spans)
    rows.extend(("RAM", a, n, "external-" + kind)
                for (a, n), kind in zip(layout.external, layout.kinds, strict=True))
    return "space\tstart\tsize\tsource\n" + "".join(
        f"{space}\t0x{addr:08X}\t{size}\t{label}\n" for space, addr, size, label in sorted(rows))


def write_verified(path, body):
    """Replace a generated file only after checking its complete readback."""
    rom.output_path(path)
    temp = tempfile.NamedTemporaryFile(dir=path.parent, delete=False)
    try:
        with temp:
            temp.write(body)
        with open(temp.name, "rb") as f:
            if f.read() != body:
                raise ValueError(f"failed readback of {path.name}")
        os.replace(temp.name, path)
    finally:
        if os.path.exists(temp.name):
            os.unlink(temp.name)


def write(path, layout, linked, original, decoded):
    assets = extract(layout, original, decoded)
    output = assemble(layout, linked, assets)
    digest = verify(output, original)
    report = manifest(layout, assets.data[BOOT_DATA])
    write_verified(path.with_suffix(".tsv"), report.encode("ascii"))
    write_verified(path, output)
    print(f"Program: {sum(map(len, linked.values()))} ELF bytes, "
          f"{sum(map(len, assets.data.values()))} external data and microcode bytes, "
          f"{sum(n for _, n in layout.gaps)} unassigned zero bytes")
    print(f"Cartridge: retained {len(assets.prefix)} header and boot bytes and "
          f"{len(assets.suffix)} bytes after the {NEXT_OFFSET - MAIN_OFFSET}-byte recompressed main block")
    print(f"Built {path.name}, {len(output)} bytes, byte-for-byte identical, SHA-256 {digest}")
