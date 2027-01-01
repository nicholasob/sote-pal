"""Use a single all-source IDO link, then check it against the separate reference."""
from copy import copy
from dataclasses import replace
from io import BytesIO
from pathlib import Path
import struct
import tempfile

import build
import cartridge
import mod_cases
import mod_layout
from quotes import named
import rom
from variables import ELFFile


def transfers(files, image, switches):
    """Check static control flow in the linked image. Count JALR sites without inferring their targets."""
    ends = {i.address: i.address + i.size for group in files.values() for i in group}
    direct = branches = calls = 0
    jumps = {}
    for start, end in ends.items():
        for pc in range(start, end, 4):
            word, = struct.unpack_from(">I", image, pc - rom.BOOT)
            op, rs, rt = word >> 26, word >> 21 & 31, word >> 16 & 31
            if op in (2, 3):  # J, JAL
                target = ((pc + 4) & 0xF0000000) | (word & 0x03FFFFFF) << 2
                if target not in ends:
                    raise ValueError(f"jump outside indexed entries at {pc:08X}")
                direct += 1
            elif (op in (4, 5, 6, 7, 20, 21, 22, 23)
                  or (op == 1 and rt in (0, 1, 2, 3, 16, 17, 18, 19))
                  or (op == 17 and rs == 8)):  # BC1
                offset, = struct.unpack_from(">h", image, pc - rom.BOOT + 2)
                target = pc + 4 + 4 * offset
                # The exception handler branches across indexed boundaries.
                if not start <= target < end and not any(a <= target < b for a, b in ends.items()):
                    raise ValueError(f"branch outside indexed code at {pc:08X}")
                branches += 1
            elif op == 0 and word & 63 == 9:  # JALR
                calls += 1
            elif op == 0 and word & 63 == 8 and rs != 31:  # JR other than jr ra
                jumps[pc] = rs

    for row in switches:
        load = int(row["load"], 16)
        word, = struct.unpack_from(">I", image, load - rom.BOOT)
        if word >> 26 != 35 or jumps.pop(load + 4, None) != word >> 16 & 31:
            raise ValueError(f"switch load at {load:08X} does not feed its jump")
    # Startup, the exception vector, interrupt dispatch and the return via s2.
    if jumps != {0x8000040C: 10, 0x800C4C68: 26, 0x800C4EFC: 10, 0x800C5264: 18}:
        raise ValueError("unexpected indirect jumps outside switch tables")
    return direct, branches, len(switches), calls


def custom_build(tool, files, objects, listings, sections, symbols, plan, assets, reference, image):
    """Relink an edited instruction and an edited scalar without changing the checkout."""
    import ipl3checksum

    objects, listings = list(objects), list(listings)
    expected = bytearray(image[rom.MAIN - rom.BOOT:])
    for path, before, after in (
        ("src/human.c", "D_800E2240 = 100.0f;", "D_800E2240 = 125.0f;"),
        ("src/frame_time.c", "+ 12345U", "+ 12347U"),
    ):
        source = rom.ROOT / path
        text = source.read_text(encoding="utf-8")
        before, after = named(before), named(after)
        if text.count(before) != 1:
            raise ValueError(f"stale custom build example for {path}")
        index = list(files).index(path)
        objects[index], listings[index] = build.check.compile_file(
            source, path, tool, listing=True, variant=text.replace(before, after))
    struct.pack_into(">f", expected, 0x800E2240 - rom.MAIN, 125.0)
    struct.pack_into(">H", expected, 0x800B97A2 - rom.MAIN, 12347)
    moved, layout, linked, _ = build.source_link(files, objects, listings, sections, symbols,
                                                 plan, tool, assets, mod=True)
    if files != moved:
        raise ValueError("same-size changes should keep the original entries")
    output = cartridge.assemble(layout, linked, assets, mod=True, main_entry=mod_layout.main_entry(moved))
    if rom.run_decoder(output) != expected:
        raise ValueError("the two source changes did not survive the custom build")
    if (output[:16] != reference[:16] or output[24:cartridge.MAIN_OFFSET] != reference[24:cartridge.MAIN_OFFSET]
            or output[cartridge.NEXT_OFFSET:] != reference[cartridge.NEXT_OFFSET:]):
        raise ValueError("custom build changed the loader or external resources")
    if (output[16:24] == reference[16:24]
            or struct.unpack_from(">II", output, 16) != ipl3checksum.calculateChecksumAutodetect(output)):
        raise ValueError("custom build has stale header checksums")
    print("Custom ROM passed the compiled loader, both source edits, resource and header checks")


def exercise(tool, originals, memory):
    files, models, sections, symbols, plan = build.inventory()
    reference = rom.original()
    assets = cartridge.extract(plan, reference, memory)
    raw = build.bundle(plan, assets)
    if build.inputs(plan, raw) != assets:
        raise ValueError("standalone input bundle did not round-trip")

    objects, listings = build.compile_all(files, models, tool, originals)
    placed, _ = build.placements(files, objects, sections, symbols, plan, tool)
    pieces = list(placed)
    linked = build.collect(plan, files, pieces)
    image = cartridge.program(plan, linked, assets.data)
    mapped = build.verify_storage(files, objects, listings, symbols, image)
    if image != memory:
        raise ValueError("whole IDO link differs from PAL")
    cartridge.verify(cartridge.assemble(plan, linked, assets), reference)
    custom_build(tool, files, objects, listings, sections, symbols, plan, assets, reference, image)
    mod_errors = mod_cases.exercise(tool, files, objects, listings, sections, symbols, plan, assets, image)
    switches = build.table("switches")
    direct, branches, tables, calls = transfers(files, image, switches)
    print(f"Linked code covers {direct} fixed jumps and calls, {branches} branches and "
          f"{tables} switch jumps. Targets of {calls} register calls remain dynamic.")

    # The entry's instructions and the following alignment must both
    # come from IDO. A second copy cannot supply either part.
    entry, text, base, data = pieces[0]
    if entry != build.ENTRY or text != ".text" or base != rom.BOOT:
        raise ValueError("missing first IDO object")
    first_c = next(path for path in files if files[path] and path.endswith(".c"))
    first = files[first_c][0]
    address, _ = plan.external[0]

    def collect(*head):
        build.collect(plan, files, [*head, *pieces[1:]])

    def altered_c(**fields):
        group = [replace(first, **fields), *files[first_c][1:]]
        build.definitions(first_c, objects[list(files).index(first_c)], group, sections, symbols)

    def altered_assembly(path, changes):
        # These edits produced the right bytes and broke symbolic linkage.
        body = (rom.ROOT / path).read_text()
        for old, new in changes:
            old, new = named(old), named(new)
            if old not in body:
                raise ValueError(f"stale assembly edit {old} in {path}")
            body = body.replace(old, new)
        inputs = list(objects)
        with tempfile.TemporaryDirectory(dir=rom.BUILD) as folder:
            source = Path(folder, "altered.s")
            source.write_text(body, encoding="ascii", newline="\n")
            inputs[list(files).index(path)] = build.assembly.assemble(build.check, source, tool)
        build.placements(files, inputs, sections, symbols, plan, tool)

    def damaged(pos):
        changed = bytearray(raw)
        changed[pos] ^= 1
        build.inputs(plan, changed)

    def without(gone):
        rest = {path: group for path, group in files.items() if path != gone}
        build.placements(rest, [obj for path, obj in zip(files, objects) if path != gone], sections, symbols, plan, tool)

    def bss(path, extent=None, symbol=None, length=None):
        # IDO rounds BSS to 16. The same section size can hide a clipped
        # private variable, extra tail padding or an incorrect public length.
        i = list(files).index(path)
        edited = copy(mapped)
        data = objects[i]
        if extent is not None:
            edited[path, ".bss"] = mapped[path, ".bss"][0], extent
        if symbol is not None:
            table = ELFFile(BytesIO(data)).get_section_by_name(".symtab")
            index, = [j for j, s in enumerate(table.iter_symbols()) if s.name == symbol]
            data = bytearray(data)
            struct.pack_into(">I", data, table["sh_offset"] + index * table["sh_entsize"] + 8, length)
        build.check.linked_storage(path, data, listings[i], files[path], edited, symbols, image)

    holes = build.table("bss-gaps")

    def move_bss(file, change, trim):
        address, size = sections[file, ".bss"]
        altered = {**sections, (file, ".bss"): (address + change, size - trim)}
        build.bss_layout(altered, holes, symbols)

    def wrong_transfer(pc, word):
        damaged = bytearray(image)
        struct.pack_into(">I", damaged, pc - rom.BOOT, word)
        transfers(files, damaged, switches)

    reordered = replace(plan, external=tuple(reversed(plan.external)))
    mislabeled = replace(plan, kinds=tuple("data" for _ in plan.kinds))
    examples = [
        (lambda: build.inputs(plan, raw[:-1]), "external inputs differ"),
        (lambda: build.inputs(plan, raw + b"\0"), "external inputs differ"),
        (lambda: damaged(0), "external inputs differ"),
        (lambda: damaged(cartridge.HEADER_SIZE), "external inputs differ"),
        (lambda: damaged(-1), "external inputs differ"),
        (lambda: build.inputs(reordered, raw), "external inputs differ"),
        (lambda: build.inputs(mislabeled, raw), "external inputs differ"),
        (lambda: altered_c(size=first.size + 4), "wrong function names"),
        (lambda: altered_c(symbol="other"), "wrong function names"),
        (lambda: altered_assembly(entry, [("%hi(loadMain)", "0x8000"), ("%lo(loadMain)", "0x10C0"),
                                          ("%hi(D_80114A10)", "0x8011"), ("%lo(D_80114A10)", "0x4A10")]),
         "unrelocated RAM address"),
        (lambda: altered_assembly(entry, [("loadMain", "D_800010C0")]), "entry lacks a symbolic"),
        (lambda: altered_assembly("src/os/asm/exception.s", [("func_800CCA88", "D_800CCA88")]),
         "unmapped call"),
        (lambda: build.placements(files, objects[:-1], sections, symbols, plan, tool),
         "incomplete set of IDO objects"),
        (lambda: build.link_objects(build.check, tool, [objects[0], objects[0]]), "multiply defined"),
        (lambda: build.check_sources(files, models, [*files, *models, "src/unlisted.c"]),
         "no table lists src/unlisted.c"),
        (lambda: move_bss("src/glyph.c", 4, 4), "unaligned BSS origin"),
        (lambda: move_bss("src/sound_driver.c", 8, 8), "unaligned BSS origin"),
        (lambda: move_bss("src/sound_driver.c", 0, 32), "unassigned BSS ranges differ"),
        (lambda: move_bss("src/sound_driver.c", 0, -32), "unassigned BSS ranges differ"),
        (lambda: build.bss_layout(sections, holes[1:], symbols), "unassigned BSS ranges differ"),
        (lambda: build.bss_layout(sections, holes + holes, symbols), "unassigned BSS ranges differ"),
        (lambda: build.bss_layout(sections, holes, {}), "BSS ends"),
        (lambda: bss("src/save_and_input.c", 728), ".bss size differs"),
        (lambda: bss("src/save_and_input.c", 736), ".bss size differs"),
        (lambda: bss("src/speeder.c", 849), ".bss size differs"),
        (lambda: bss("src/resource_load.c", 482833), ".bss size differs"),
        (lambda: bss("src/actor_init.c", 1984), ".bss size differs"),
        (lambda: bss("src/os/debug_io.c", symbol="D_80197D60", length=16), "wrong .bss length"),
        (lambda: bss("src/yield_buffers.c", symbol="D_80195320", length=1012), "wrong-sized buffer"),
        # Aim just past the entry section, then swap
        # the register of a switch jump for the ordinary return address.
        (lambda: wrong_transfer(rom.BOOT, 0x0C000000 | ((rom.BOOT + len(data)) >> 2 & 0x03FFFFFF)),
         "jump outside indexed entries"),
        (lambda: wrong_transfer(rom.BOOT, 0x10000000 | (len(data) // 4 - 1)), "branch outside indexed code"),
        (lambda: wrong_transfer(int(switches[0]["load"], 16) + 4, 0x03E00008), "does not feed its jump"),
        (lambda: wrong_transfer(rom.BOOT + 12, 0x03E00008), "unexpected indirect jumps"),
        (lambda: without("src/yield_buffers.c"), "no source or external input defines D_80194720"),
        (lambda: collect(), "missing linked bytes"),
        (lambda: collect(pieces[0], pieces[0]), "invalid or overlapping"),
        (lambda: collect((entry, text, base + 4, data)), "wrong linked text address"),
        (lambda: collect((entry, text, base, data[:-1])), "wrong linked text extent"),
        (lambda: collect((entry, text, base, data[:-1] + b"\1")), "nonzero code alignment"),
        (lambda: collect((entry, ".data", base, data)), "invalid .data placement"),
        (lambda: collect(pieces[0], (entry, ".data", address, b"\0")), "external data overlaps"),
    ]
    for attempt, reason in examples:
        try:
            attempt()
        except ValueError as exc:
            if reason not in str(exc):
                raise
        else:
            raise ValueError(f"whole-link test missed {reason}")
    print(f"Standalone IDO build of {len(objects)} objects reproduced the PAL cartridge "
          f"({len(examples)} faults detected)")
    return len(examples) + mod_errors
