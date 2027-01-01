"""Move all functions with recorded instruction sites in one real IDO build."""
from bisect import bisect_right
from collections import defaultdict
from io import BytesIO
import struct

import unicorn as uc
from unicorn import mips_const as reg

import build
import cartridge
import mod_layout
from quotes import named
import rom
from variables import ELFFile


def word(image, pc):
    return struct.unpack_from(">I", image, pc - rom.BOOT)[0]


def check_targets(files, objects, before, moved, after):
    """Compare destinations by identity and offset, independently of ld -r."""
    old = {i.address: i for group in files.values() for i in group}
    new = {i.id: i for group in moved.values() for i in group}
    starts = sorted(old)

    def translate(pc):
        user = old[starts[bisect_right(starts, pc) - 1]]
        dst = new[user.id]
        if not (user.address <= pc < user.address + user.size) or (pc != user.address and user.size != dst.size):
            raise ValueError(f"no corresponding instruction for {pc:08X}")
        return dst.address + pc - user.address

    def jumps(image, item):
        for pc in range(item.address, item.address + item.size, 4):
            insn = word(image, pc)
            if insn >> 26 in (2, 3):
                yield insn >> 26, 0x80000000 | ((insn & 0x03FFFFFF) << 2)

    # The edits below preserve the order of the direct calls in each routine.
    calls = 0
    for item in old.values():
        expected = [(op, translate(pc)) for op, pc in jumps(before, item)]
        if list(jumps(after, new[item.id])) != expected:
            raise ValueError(f"wrong mod jump target in {item.symbol}")
        calls += len(expected)

    # Switches, the interrupt table, then the five callbacks in aim.c.
    fields = [int(row["vram"], 16) + 4*i for row in build.table("switches")
              for i in range(int(row["words"]))]
    fields.extend(range(0x800EEF20, 0x800EEF44, 4))
    fields.extend(range(0x800D1194, 0x800D11A8, 4))
    for at in fields:
        if word(after, at) != translate(word(before, at)):
            raise ValueError(f"wrong mod code pointer at {at:08X}")

    def target(image, hi, lo):
        low, = struct.unpack_from(">h", image, lo - rom.BOOT + 2)
        return ((word(image, hi) << 16) + low) & 0xFFFFFFFF

    # Decode original address loads from the two images. This covers the
    # exception vector, its installation and the thread return label.
    pointers = 0
    for group, raw in zip(files.values(), objects, strict=True):
        if not group:
            continue
        elf = ELFFile(BytesIO(raw))
        rel = elf.get_section_by_name(".rel.text")
        if not rel:
            continue
        pending = defaultdict(list)
        for record in rel.iter_relocations():
            index, kind = record["r_info_sym"], record["r_info_type"]
            pc = group[0].address + record["r_offset"]
            if kind == 5:
                pending[index].append(pc)
            elif kind == 6:
                for hi in pending.pop(index, []):
                    dest = target(before, hi, pc)
                    # The loader uses MAIN as an output buffer.
                    if rom.BOOT <= dest < rom.BOOT_DATA or rom.MAIN < dest < rom.CODE_END:
                        if target(after, translate(hi), translate(pc)) != translate(dest):
                            raise ValueError(f"wrong mod address load at {hi:08X}")
                        pointers += 1
    return calls, len(fields), pointers


def run_overlay(items, image):
    """Run the edited function, including the moved stores to the same Point."""
    vm = uc.Uc(uc.UC_ARCH_MIPS, uc.UC_MODE_MIPS32 | uc.UC_MODE_BIG_ENDIAN)
    vm.mem_map(0, 0x100000)
    vm.mem_write(rom.BOOT - 0x80000000, image)
    start = items["func_800077BC"].address
    for x, y in ((-3, 5), (11, -9), (0, 0), (200, 190)):
        vm.reg_write(reg.UC_MIPS_REG_A0, x & 0xFFFFFFFF)
        vm.reg_write(reg.UC_MIPS_REG_A1, y & 0xFFFFFFFF)
        vm.reg_write(reg.UC_MIPS_REG_RA, rom.BOOT)
        vm.emu_start(start, rom.BOOT, count=64)
        result = struct.unpack(">hh", vm.mem_read(0xD12D4, 4))
        if vm.reg_read(reg.UC_MIPS_REG_PC) != rom.BOOT or result != (max(0, x), max(0, y)):
            raise ValueError("the moved overlay function did not clamp the coordinates")


def remove_reset(tool, files, objects, listings, sections, symbols, plan, assets, original):
    """An ordinary C edit can remove an instruction pair cited in data-units.tsv."""
    path = "src/overlay.c"
    source = rom.ROOT / path
    text = source.read_text(encoding="utf-8")
    reset = named("    D_800D12C4 = 0;\n    D_800D12CC = 0;")
    point = named("func_800077BC(45, 75);")
    if text.count(reset) != 1 or text.count(point) != 1:
        raise ValueError("stale overlay reset example")
    text = text.replace(reset, named("    D_800D12CC = 0;")).replace(point, named("func_800077BC(100, 90);"))
    inputs, listings = list(objects), list(listings)
    index = list(files).index(path)
    inputs[index], listings[index] = build.check.compile_file(source, path, tool, listing=True, variant=text)
    moved, layout, linked, _ = build.source_link(files, inputs, listings, sections, symbols,
                                                 plan, tool, assets, mod=True)
    edited = cartridge.program(layout, linked, assets.data)
    for group, image, size, state, coords in ((files[path], original, 160, 0, (45, 75)),
                                             (moved[path], edited, 152, 123, (100, 90))):
        item, = [i for i in group if i.id == "func_800077D0"]
        vm = uc.Uc(uc.UC_ARCH_MIPS, uc.UC_MODE_MIPS32 | uc.UC_MODE_BIG_ENDIAN)
        vm.mem_map(0, 0x400000)
        vm.mem_write(rom.BOOT - 0x80000000, image)
        vm.mem_write(0xD12C4, struct.pack(">I", 123))
        vm.reg_write(reg.UC_MIPS_REG_SP, 0x80200000)
        vm.reg_write(reg.UC_MIPS_REG_RA, rom.BOOT)
        vm.emu_start(item.address, rom.BOOT, count=2000)
        if (item.size != size or vm.reg_read(reg.UC_MIPS_REG_PC) != rom.BOOT
                or vm.mem_read(0xD12C4, 4) != struct.pack(">I", state)
                or struct.unpack(">hh", vm.mem_read(0xD12D4, 4)) != coords):
            raise ValueError("incorrect overlay reset or coordinates in the linked program")
    print("Mod removed an overlay reset and changed the coordinates. Both versions ran as expected.")


def check_rejections(moved, objects, sections, symbols, sites, image):
    """Distinguish a deleted store from a live instruction with a broken relocation."""
    path = "src/overlay.c"
    index = list(moved).index(path)
    group = moved[path]
    item, = [i for i in group if i.id == "func_800077BC"]
    hi, lo = next((a, b) for a, b in sites["D_800D12D4"] if item.address <= a < item.address + item.size)
    raw = objects[index]
    rel = ELFFile(BytesIO(raw)).get_section_by_name(".rel.text")
    positions = {group[0].address + r["r_offset"]: rel["sh_offset"] + n * rel["sh_entsize"]
                 for n, r in enumerate(rel.iter_relocations())}

    def change(data, offset, value):
        damaged = bytearray(data)
        struct.pack_into(">I", damaged, offset, value)
        return damaged

    cases = (
        (raw, change(image, hi - rom.BOOT, 0), "changed mod instruction"),
        (raw, change(image, lo - rom.BOOT, word(image, lo) ^ 1), "wrong mod address"),
        (change(raw, positions[hi] + 4, 0), image, "missing high relocation"),
        (change(raw, positions[lo] + 4, 0), image, "missing low relocation"),
        (change(raw, positions[lo], hi - group[0].address), image, "invalid mod relocation"),
    )
    for source, body, reason in cases:
        try:
            mod_layout.verify_references({path: group}, [source], sections, symbols, build.table("data-units"), body)
        except ValueError as exc:
            if reason not in str(exc):
                raise
        else:
            raise ValueError(f"mod build missed {reason}")
    return len(cases)


def moved_sites(files, items, refs, image):
    """This test edit keeps all 111 original references, including two reordered stores."""
    from sections import ACCESS, address_pair

    users, used = set(), set()
    rescheduled = 0
    for row in build.table("addresses") + build.table("data-units"):
        if row.get("word"):
            continue
        hi, lo = int(row["hi"], 16), int(row["lo"], 16)
        old, = [i for group in files.values() for i in group if i.address <= hi < lo < i.address + i.size]
        item = items[old.id]
        name = row["symbol"]
        delta = item.address - old.address
        form = row.get("form")
        ops = ACCESS if form is None else (9,) if form == "addiu" else (0x23,)
        for a, b in sorted(refs[name], key=lambda pair: pair != (hi + delta, lo + delta)):
            if (a, b) in used or not item.address <= a < b < item.address + item.size:
                continue
            try:
                address_pair(name, a, b, image, ops, indexed=form == "addu/lw")
            except ValueError:
                continue
            if not delta or a == hi or b == lo:
                raise ValueError(f"reference did not move in {old.id}")
            users.add(item.id)
            used.add((a, b))
            rescheduled += a != hi + delta
            break
        else:
            raise ValueError(f"missing test reference to {name} in {item.id}")
    if (len(users), len(used)) != (34, 111) or rescheduled < 2:
        raise ValueError("incomplete coverage of recorded instruction sites")
    return len(users), len(used)


def exercise(tool, files, objects, listings, sections, symbols, plan, assets, image):
    remove_reset(tool, files, objects, listings, sections, symbols, plan, assets, image)
    edits = {
        "src/boot_main.c": [
            ("    src = (int *)address;",
             "    if (start < 0x1000 || bytes <= 0 || bytes > 0x100000) {\n"
             "        return;\n    }\n    src = (int *)address;")],
        "src/overlay.c": [
            ("    func_800210EC(left, top, right, bottom, red, green, blue, alpha);",
             "    if (left == right && top == bottom) {\n        return;\n    }\n"
             "    func_800210EC(left, top, right, bottom, red, green, blue, alpha);"),
            ("    D_800D12D4.x = x;",
             "    if (x < 0) {\n        x = 0;\n    }\n"
             "    if (y < 0) {\n        y = 0;\n    }\n    D_800D12D4.x = x;"),
            ("    D_800D12C8 = ENTRY_NONE;\n    D_800D12C0 = ENTRY_NONE;",
             "    D_800D12C0 = ENTRY_NONE;\n    D_800D12C8 = ENTRY_NONE;")],
        "src/frame_time.c": [("    if (seed < 0)", "    seed ^= 1;\n    if (seed < 0)")],
    }
    inputs, listings = list(objects), list(listings)
    for path, changes in edits.items():
        source = rom.ROOT / path
        text = source.read_text(encoding="utf-8")
        for old, replacement in changes:
            old, replacement = named(old), named(replacement)
            if text.count(old) != 1:
                raise ValueError(f"stale relocation example in {path}")
            text = text.replace(old, replacement)
        index = list(files).index(path)
        inputs[index], listings[index] = build.check.compile_file(source, path, tool, listing=True, variant=text)
        try:
            build.definitions(path, inputs[index], files[path], sections, symbols)
        except ValueError as exc:
            if "offsets or sizes" not in str(exc):
                raise
        else:
            raise ValueError(f"matching build accepted resized code in {path}")

    moved, layout, linked, _ = build.source_link(files, inputs, listings, sections, symbols,
                                                 plan, tool, assets, mod=True)
    if layout.external != plan.external or layout.kinds != plan.kinds:
        raise ValueError("relocation changed external inputs")
    result = cartridge.program(layout, linked, assets.data)
    items = {i.id: i for group in moved.values() for i in group}
    refs = mod_layout.verify_references(moved, inputs, sections, symbols, build.table("data-units"), result)
    users, sites = moved_sites(files, items, refs, result)
    rejected = check_rejections(moved, inputs, sections, symbols, refs, result)
    calls, fields, pointers = check_targets(files, objects, image, moved, result)
    run_overlay(items, result)
    output = cartridge.assemble(layout, linked, assets, mod=True, main_entry=mod_layout.main_entry(moved))
    if output[cartridge.NEXT_OFFSET:] != assets.suffix:
        raise ValueError("relocation changed an external file")
    print(f"Mod moved {sites} pairs in {users} functions. Verified {calls} direct jumps and calls, "
          f"{fields} stored targets and {pointers} code address loads.")
    return len(edits) + rejected
