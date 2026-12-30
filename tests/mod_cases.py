"""Move all functions with recorded instruction sites in one real IDO build."""
from bisect import bisect_right
from collections import defaultdict
from io import BytesIO
import struct

from elftools.elf.elffile import ELFFile
import unicorn as uc
from unicorn import mips_const as reg

import build
import cartridge
import mod_layout
import rom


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


def check_rejections(files, moved, objects, refs, image):
    """A missing relocation, a reused site or bad instructions must still fail."""
    row, = [r for r in build.table("data-units") if r["id"] == "func_800077BC"]
    site, = refs.resolve([row], image)
    damaged = bytearray(image)
    struct.pack_into(">I", damaged, int(site["hi"], 16) - rom.BOOT, 0)
    # Keep the linked bytes intact, remove just the matching ELF relocation.
    inputs = list(objects)
    index = list(files).index("src/overlay.c")
    raw = bytearray(inputs[index])
    elf = ELFFile(BytesIO(raw))
    rel = elf.get_section_by_name(".rel.text")
    offset = int(site["hi"], 16) - moved["src/overlay.c"][0].address
    at, = [n for n, r in enumerate(rel.iter_relocations()) if r["r_offset"] == offset]
    struct.pack_into(">I", raw, rel["sh_offset"] + at * rel["sh_entsize"] + 4, 0)
    inputs[index] = bytes(raw)
    missing = mod_layout.References(files, moved, inputs)
    for source, rows, body in ((refs, [row], damaged), (refs, [row, row], image), (missing, [row], image)):
        try:
            source.resolve(rows, body)
        except ValueError as exc:
            if "missing valid relocation pair" not in str(exc):
                raise
        else:
            raise ValueError("mod build accepted an invalid instruction pair")


def exercise(tool, files, objects, listings, sections, symbols, plan, assets, image):
    edits = {
        "src/boot_main.c": [
            ("    src = (int *)address;",
             "    if (start < 0x1000 || bytes <= 0 || bytes > 0x100000) {\n"
             "        return;\n    }\n    src = (int *)address;")],
        "src/overlay.c": [
            ("    func_800210EC(a, b, c, d, e, f, g, h);",
             "    if (a == c && b == d) {\n        return;\n    }\n"
             "    func_800210EC(a, b, c, d, e, f, g, h);"),
            ("    D_800D12D4.x = x;",
             "    if (x < 0) {\n        x = 0;\n    }\n"
             "    if (y < 0) {\n        y = 0;\n    }\n    D_800D12D4.x = x;"),
            ("    D_800D12C8 = -1;\n    D_800D12C0 = -1;",
             "    D_800D12C0 = -1;\n    D_800D12C8 = -1;")],
        "src/frame_time.c": [("    if (seed < 0)", "    seed ^= 1;\n    if (seed < 0)")],
    }
    inputs, listings = list(objects), list(listings)
    for path, changes in edits.items():
        source = rom.ROOT / path
        text = source.read_text(encoding="utf-8")
        for old, replacement in changes:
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
    refs = mod_layout.References(files, moved, inputs)
    users = set()
    sites = rescheduled = 0
    for table in ("addresses", "data-units"):
        rows = build.table(table)
        for before, after in zip(rows, refs.resolve(rows, result), strict=True):
            if before.get("word"):
                continue
            hi, lo = int(before["hi"], 16), int(before["lo"], 16)
            user, = [i for group in files.values() for i in group if i.address <= hi < lo < i.address + i.size]
            if (user.address == items[user.id].address or int(after["hi"], 16) == hi
                    or int(after["lo"], 16) == lo or before["symbol"] != after["symbol"]):
                raise ValueError(f"reference did not move in {user.id}")
            users.add(user.id)
            rescheduled += (int(after["hi"], 16) - items[user.id].address != hi - user.address)
            sites += 1
    if (len(users), sites) != (34, 111) or rescheduled < 2:
        raise ValueError("incomplete coverage of recorded instruction sites")
    check_rejections(files, moved, inputs, refs, result)
    calls, fields, pointers = check_targets(files, objects, image, moved, result)
    run_overlay(items, result)
    output = cartridge.assemble(layout, linked, assets, mod=True, main_entry=mod_layout.main_entry(moved))
    if output[cartridge.NEXT_OFFSET:] != assets.suffix:
        raise ValueError("relocation changed an external file")
    print(f"Mod moved {sites} pairs in {len(users)} functions. Verified {calls} direct jumps and calls, "
          f"{fields} stored targets and {pointers} code address loads.")
    return len(edits) + 3
