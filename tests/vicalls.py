"""Exercise rebuilt PAL OS VI initialization, swap, control and mode overrides."""
import struct

import unicorn as uc
from unicorn import mips_const as reg
from displaycalls import DIRECTORY, REQUEST_SIZE
from framecalls import CURSOR, DEPTH, VIEWPORT
from lightcalls import CLEAR_FRAME, COLOR_FB
from rebuild import verified_image
from resources import GUARD, RAM, STOP, machine, o32

VI_INIT, VI_SWAP, VIRT_TO_PHYS = 0x800C12A0, 0x800CA980, 0x800BEBC0
PAL_MAIN_INIT, PAL_RESTORE = 0x80019120, 0x8001C2C8
VI_BLACK, VI_EVENT, VI_FEATURES = 0x800C19B0, 0x800C1CC0, 0x800C3140
VI_SWAP_BUF, VI_NEXT_BUF, VI_CURR_BUF, VI_CURR_CTX = 0x800C1FC0, 0x800C3520, 0x800C3560, 0x800CB100

APPLY_SIZE, CLEAR_PICTURES = 0x8001C2F0, 0x8001C140

ROUTINES = {
    REQUEST_SIZE, APPLY_SIZE, CLEAR_PICTURES, CLEAR_FRAME,
    VI_INIT, VI_SWAP, VIRT_TO_PHYS, PAL_MAIN_INIT, PAL_RESTORE,
    VI_BLACK, VI_EVENT, VI_FEATURES, VI_SWAP_BUF, VI_NEXT_BUF, VI_CURR_BUF, VI_CURR_CTX,
}

BZERO, PROBE_TLB, DISABLE, RESTORE = 0x800C9A80, 0x800C5510, 0x800C4BE0, 0x800C4C00
LOG_STUB, OS_INIT, CREATE_THREAD, START_THREAD = 0x8001C2C0, 0x800C0690, 0x800C13B0, 0x800C1500
HOOKS = {BZERO, PROBE_TLB, DISABLE, RESTORE, LOG_STUB, OS_INIT, CREATE_THREAD, START_THREAD}

CTX0, CTX1 = 0x800E9100, 0x800E9130
CURR_PTR, NEXT_PTR, TV_TYPE, VI_CLOCK = 0x800E9160, 0x800E9164, 0x800E9168, 0x800E916C
PAL_MODE, NTSC_MODE = 0x800E9170, 0x800E9E40
MODE_TABLE, MODE_SIZE, MODE_COUNT = 0x800E9210, 80, 28
VI_MMIO = 0x04400000
VALID_WRITES = {0x00, 0x04, 0x08, 0x0C, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x30, 0x34}
CLOCK_NTSC, CLOCK_PAL = 48681812, 49656530
SYNTH_MODE = 0x80220020


def _pack_mode(mode_type, control, width, burst, vsync, hsync, leap, hstart, xscale, current, f0, f1):
    return struct.pack(">B3x9I5I5I", mode_type, control, width, burst, vsync, hsync, leap,
                       hstart, xscale, current, *f0, *f1)


def _want_writes(origin, width, burst, vsync, hsync, leap, hstart, vstart, vburst, intr, xscale, yscale, ctrl):
    return [
        (0x04, origin), (0x08, width), (0x14, burst), (0x18, vsync),
        (0x1C, hsync), (0x20, leap), (0x24, hstart), (0x28, vstart),
        (0x2C, vburst), (0x0C, intr), (0x30, xscale), (0x34, yscale), (0x00, ctrl),
    ]


def pal_writes(origin, control, *, blank=True):
    """Field zero after PAL main's vertical scale and start overrides."""
    return _want_writes(
        origin, 0x140, 0x0404233A, 0x271, 0x00150C69, 0x0C6F0C6E,
        0 if blank else 0x00800300, 0x002F0260, 0x0009026B, 2, 0x200, 0x35C, control,
    )


def _screen_sizes(run, put, read, verify, pal):
    """Check PAL sizes, the three picture addresses and the depth clear command."""
    current, desired, wait = 0x800D5BD4, 0x800D5C0C, 0x800DE124
    buffers, mode, first_call = 0x8018D008, 0x8018D018, 0x800D5C1C
    display_list = 0x80250000
    verify(current - 4, bytes(4))
    verify(current, struct.pack(">20h", *((320, 240, 16, 1, 1) * 2 + (640, 480, 16, 1, 4) * 2)))
    verify(desired - 4, struct.pack(">III", 76800, 320, 240))
    verify(first_call, bytes(4))
    for width, height in ((320, 240), (321, 240), (640, 480)):
        if run(REQUEST_SIZE, width, height):
            raise ValueError(f"accepted unchanged or oversized screen {width}x{height}")
        verify(desired, struct.pack(">II", 320, 240))
        verify(wait, b"\0")

    put(DEPTH, struct.pack(">I", DIRECTORY))
    put(buffers + 12, GUARD[:4])
    put(mode + MODE_SIZE, GUARD[:8])
    for width, height, dither in ((320, 240, 1), (256, 240, 0), (384, 200, 1)):
        if width != 320:
            if run(REQUEST_SIZE, width, height) != 1:
                raise ValueError("valid size change rejected")
            verify(wait, b"\3")
            verify(desired, struct.pack(">II", width, height))
        put(current + 6, struct.pack(">H", dither))
        run(APPLY_SIZE)
        verify(current, struct.pack(">HH", width, height))
        verify(first_call, struct.pack(">I", 1))
        verify(mode, pal)
        verify(VI_CLOCK, struct.pack(">I", 0x02E6025C))
        verify(VIEWPORT, struct.pack(">8H", *((width*2, height*2, 511, 0) * 2)))
        next_ctx, = struct.unpack(">I", read(NEXT_PTR, 4))
        control, = struct.unpack(">I", read(next_ctx + 12, 4))
        if bool(control & 0x10000) != bool(dither) or control & 0x18 != 0x10:
            raise ValueError(f"wrong VI features for dither {dither}")
        size = width * height * 2
        pictures = [0x80400000 - i * size for i in (1, 2, 3)]
        verify(buffers, struct.pack(">3I", *pictures))
        verify(buffers + 12, GUARD[:4])
        verify(mode + MODE_SIZE, GUARD[:8])

        put(COLOR_FB, struct.pack(">I", pictures[0]))
        put(CURSOR, struct.pack(">I", display_list))
        run(CLEAR_FRAME, 1)
        # Fill mode targets the depth image first, with inclusive x and y.
        verify(display_list + 16, struct.pack(">6I", 0xFF100000 | (width - 1), DIRECTORY - RAM,
               0xF7000000, 0xFFFCFFFC, 0xF6000000 | ((width - 1) << 14) | ((height - 1) << 2), 0))
        verify(display_list + 48, struct.pack(">II", 0xFF100000 | (width - 1), pictures[0] - RAM))
        verify(CURSOR, struct.pack(">I", display_list + 64))

    # Use small buffers above the test stack for the CPU fill. The branch for
    # a positive countdown clears all three, even at two ticks.
    if run(REQUEST_SIZE, 16, 8) != 1:
        raise ValueError("small screen rejected")
    start = 0x80400000 - 3 * 16 * 8 * 2
    put(wait, b"\2")
    put(start - len(GUARD), GUARD + bytes([0xA6]) * (3 * 16 * 8 * 2))
    if run(CLEAR_PICTURES):
        raise ValueError("countdown unexpectedly applied the screen change")
    verify(start - len(GUARD), GUARD + b"\0\1" * (3 * 16 * 8))
    verify(current, struct.pack(">HH", 384, 200))


def exercise(results, sections):
    selected = [r for r in results if r.item.address in ROUTINES and r.passed]
    if {r.item.address for r in selected} != ROUTINES:
        raise ValueError("vicalls missing required compiled routines")
    image = verified_image(selected, sections)
    for address, size in ((CTX0, 192), (MODE_TABLE, MODE_SIZE * MODE_COUNT), (NTSC_MODE, 80)):
        if not any(start <= address and address + size <= start + len(body) for start, body in image.items()):
            raise ValueError(f"vicalls missing verified VI data at {address:08X}")
    vm, call, verify = machine(image, name="vicalls", limit=50000, wide=True)

    ranges = [(r.item.address, r.item.address + r.item.size) for r in selected]
    executed, fault, hook_error, ie = set(), None, None, 1
    current_lines, mmio_log, boot_calls = [], [], []

    def fail_hook(cpu, msg):
        nonlocal hook_error
        if hook_error is None:
            hook_error = msg
        cpu.emu_stop()

    def put(addr, data):
        vm.mem_write(addr - RAM, bytes(data))

    def read(addr, size):
        return bytes(vm.mem_read(addr - RAM, size))

    def on_block(cpu, pc, size, data):
        nonlocal fault
        pc32 = pc & 0xFFFFFFFF
        if pc32 in ROUTINES:
            executed.add(pc32)
        if pc32 != STOP and pc32 not in HOOKS and not any(a <= pc32 < b for a, b in ranges):
            fault = pc32
            cpu.emu_stop()

    def on_hook(cpu, pc, size, data):
        nonlocal ie
        pc32 = pc & 0xFFFFFFFF
        a0, a1 = (cpu.reg_read(reg.UC_MIPS_REG_A0 + i) & 0xFFFFFFFF for i in (0, 1))
        res = 0
        if pc32 == BZERO:
            if (a0, a1) != (CTX0, 96):
                fail_hook(cpu, f"unexpected bzero({a0:08X}, {a1})")
                return
            put(a0, bytes(a1))
        elif pc32 == PROBE_TLB:
            if a0 != 0:
                fail_hook(cpu, f"unexpected TLB probe for {a0:08X}")
                return
            res = 0xFFFFFFFF
        elif pc32 == DISABLE:
            if ie != 1:
                fail_hook(cpu, "nested interrupt disable")
                return
            res, ie = ie, 0
        elif pc32 == RESTORE:
            if ie != 0 or (a0 & 1) != 1:
                fail_hook(cpu, f"bad interrupt restore ie={ie} mask={a0}")
                return
            ie = a0 & 1
        elif pc32 in (LOG_STUB, OS_INIT, CREATE_THREAD, START_THREAD):
            boot_calls.append((pc32, a0))
        cpu.reg_write(reg.UC_MIPS_REG_V0, o32(res))
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))

    def on_vi_read(cpu, off, size, data):
        if size != 4 or off != 0x10:
            fail_hook(cpu, f"unexpected VI MMIO read at +0x{off:X} width {size}")
            return 0
        if not current_lines:
            fail_hook(cpu, "VI_CURRENT_REG read with empty scanline schedule")
            return 0
        return current_lines.pop(0)

    def on_vi_write(cpu, off, size, value, data):
        if size != 4 or off not in VALID_WRITES:
            fail_hook(cpu, f"unexpected VI MMIO write at +0x{off:X} width {size}")
            return
        mmio_log.append((off, value & 0xFFFFFFFF))

    # mmio_map keeps the delay-slot store at 0x800C139C intact in Unicorn 2.1.4.
    vm.mmio_map(VI_MMIO, 0x1000, on_vi_read, None, on_vi_write, None)
    vm.hook_add(uc.UC_HOOK_BLOCK, on_block)
    for hpc in HOOKS:
        vm.hook_add(uc.UC_HOOK_CODE, on_hook, begin=o32(hpc), end=o32(hpc))

    def run(pc, *args, lines=()):
        current_lines.extend(lines)
        mmio_log.clear()
        try:
            res = call(pc, *args)
        except ValueError:
            if hook_error is not None:
                raise ValueError(hook_error) from None
            if fault is not None:
                raise ValueError(f"vicalls jumped to unmapped code at {fault:08X}") from None
            raise
        if hook_error is not None or fault is not None or ie != 1 or current_lines:
            raise ValueError(f"bad state after {pc:08X}: err={hook_error} fault={fault} ie={ie} leftover_lines={current_lines}")
        return res

    def check_mmio(expected, label):
        if mmio_log != expected:
            raise ValueError(f"{label} MMIO mismatch:\n  got:  {mmio_log}\n  want: {expected}")

    def check_ptrs(curr, nxt):
        verify(CURR_PTR, struct.pack(">II", curr, nxt))
        if run(VI_CURR_CTX) != curr:
            raise ValueError(f"__osViGetCurrentContext != {curr:08X}")
        if read(CTX0, 48) != read(CTX1, 48):
            raise ValueError("active and next VideoContext diverged after swap")

    # Guard around VI data blocks (outside 0x800E9100..0x800E91BF and 0x800E9E40..0x800E9E8F).
    guards = (0x800E91C0, 0x800E9E90, SYNTH_MODE - len(GUARD), SYNTH_MODE + 80)
    for g in guards:
        put(g, GUARD)

    # Each record starts with its mode number. The boot copies are mutable.
    modes = read(MODE_TABLE, MODE_SIZE * MODE_COUNT)
    if modes[::MODE_SIZE] != bytes(range(MODE_COUNT)):
        raise ValueError("incorrect VI mode table order")
    ntsc = modes[2 * MODE_SIZE:3 * MODE_SIZE]
    pal = modes[16 * MODE_SIZE:17 * MODE_SIZE]
    initial_pal = read(PAL_MODE, MODE_SIZE)
    verify(NTSC_MODE, ntsc)

    # 1. Verify linked ELF initial values before any execution.
    verify(CTX0, bytes(96))
    verify(CURR_PTR, struct.pack(">IIii", CTX0, CTX1, 1, CLOCK_NTSC))
    verify(PAL_MODE + 0x2C, struct.pack(">II", 0x400, 0x005F0239))
    verify(PAL_MODE + 0x40, struct.pack(">II", 0x400, 0x005F0239))
    verify(NTSC_MODE + 0x10, struct.pack(">I", 0x20D))

    # 2. Cold NTSC init (D_800E9168 == 1): polls VI_CURRENT_REG > 10, clears control, swaps blanked NTSC.
    run(VI_INIT, lines=(20, 11, 10, 0))
    ntsc_expected = [(0x00, 0)] + _want_writes(
        0x27F, 0x140, 0x03E52239, 0x20D, 0x0C15, 0x0C150C15,
        0, 0x002501FF, 0x000E0204, 2, 0x200, 0x400, 0x311E,
    )
    check_mmio(ntsc_expected, "cold NTSC init")
    verify(VI_CLOCK, struct.pack(">i", CLOCK_NTSC))
    check_ptrs(CTX1, CTX0)
    verify(CTX1, struct.pack(">HHIII", 0x20, 1, 0, NTSC_MODE, 0x311E))

    # 3. PAL caller startup (func_80019120) overrides TV type, yScale=0x35C and vStart=0x2F0260.
    run(PAL_MAIN_INIT)
    if [pc for pc, _ in boot_calls] != [LOG_STUB, OS_INIT, LOG_STUB, CREATE_THREAD, START_THREAD]:
        raise ValueError(f"unexpected main_init boot sequence: {boot_calls}")
    verify(TV_TYPE, struct.pack(">i", 0))
    verify(PAL_MODE + 0x2C, struct.pack(">II", 0x35C, 0x002F0260))
    verify(PAL_MODE + 0x40, struct.pack(">II", 0x35C, 0x002F0260))

    run(VI_INIT, lines=(15, 10, 1))
    pal_override = [(0x00, 0)] + pal_writes(0x27F, 0x311E)
    check_mmio(pal_override, "PAL main_init override")
    verify(VI_CLOCK, struct.pack(">i", CLOCK_PAL))
    check_ptrs(CTX1, CTX0)
    verify(CTX1, struct.pack(">HHIII", 0x20, 1, 0, PAL_MODE, 0x311E))

    # 4. Restore default PAL yScale/vStart via func_8001C2C8, unblank, set framebuffer, event and features.
    run(PAL_RESTORE)
    verify(PAL_MODE + 0x2C, struct.pack(">II", 0x400, 0x005F0239))
    verify(PAL_MODE + 0x40, struct.pack(">II", 0x400, 0x005F0239))
    run(VI_BLACK, 0)
    run(VI_SWAP_BUF, 0x80240000)
    run(VI_EVENT, 0x80210000, 0xCAFEBABE, 2)
    run(VI_FEATURES, 0x01 | 0x40)  # GAMMA_ON | DITHER_FILTER_ON (clears 0x300, sets 0x10008)
    if run(VI_NEXT_BUF) != 0x80240000 or run(VI_CURR_BUF) != 0:
        raise ValueError("framebuffer getters disagreed before swap")

    run(VI_SWAP, lines=(0,))
    check_mmio(_want_writes(
        0x00240280, 0x140, 0x0404233A, 0x271, 0x00150C69, 0x0C6F0C6E,
        0x00800300, 0x005F0239, 0x0009026B, 2, 0x200, 0x400, 0x1301E,
    ), "PAL restored unblanked")
    check_ptrs(CTX0, CTX1)
    if run(VI_CURR_BUF) != 0x80240000 or run(VI_NEXT_BUF) != 0x80240000:
        raise ValueError("framebuffer getters disagreed after swap")
    verify(CTX0 + 0x10, struct.pack(">II", 0x80210000, 0xCAFEBABE))
    verify(CTX0, struct.pack(">HH", 0x18, 2))

    # Re-blank, clear GAMMA + DITHER_FILTER (restores mode->control & 0x300, leaves 0x3116), test KSEG1 buffer.
    run(VI_BLACK, 1)
    run(VI_FEATURES, 0x02 | 0x80)  # GAMMA_OFF | DITHER_FILTER_OFF
    run(VI_SWAP_BUF, 0xA0280000)
    run(VI_SWAP, lines=(1,))
    check_mmio(_want_writes(
        0x00280280, 0x140, 0x0404233A, 0x271, 0x00150C69, 0x0C6F0C6E,
        0, 0x005F0239, 0x0009026B, 2, 0x200, 0x400, 0x3116,
    ), "PAL re-blanked KSEG1")
    check_ptrs(CTX1, CTX0)

    # 5. Linked PAL interlaced high-res mode D_800E9210[23] (distinct field 0 vs field 1 origin/vStart/vBurst).
    pal_hi = MODE_TABLE + 23 * MODE_SIZE
    put(CTX0, struct.pack(">HHIII", 0, 1, 0x80250000, pal_hi, 0x324E))
    run(VI_SWAP, lines=(4,))  # field 0
    check_mmio(_want_writes(
        0x00250500, 0x280, 0x0404233A, 0x270, 0x00150C69, 0x0C6F0C6E,
        0x00800300, 0x005D0237, 0x0009026B, 2, 0x400, 0x02000800, 0x324E,
    ), "linked interlaced field 0")
    check_ptrs(CTX0, CTX1)
    run(VI_SWAP, lines=(5,))  # field 1
    check_mmio(_want_writes(
        0x00250A00, 0x280, 0x0404233A, 0x270, 0x00150C69, 0x0C6F0C6E,
        0x00800300, 0x005F0239, 0x000D0269, 2, 0x400, 0x02000800, 0x324E,
    ), "linked interlaced field 1")
    check_ptrs(CTX1, CTX0)

    # 6. Synthetic two-field mode + X/Y scale, repeat-line, and fade flags.
    f0 = (0x100, 0x02100400, 0x00300210, 0x000A0250, 4)
    f1 = (0x380, 0x04300800, 0x00310211, 0x000B0251, 6)
    synth = _pack_mode(0x10, 0x311E, 0x140, 0x0404233A, 0x271, 0x00150C69,
                       0x0C6F0C6E, 0x00800300, 0x01230200, 0, f0, f1)
    put(SYNTH_MODE, synth)
    put(CTX0, struct.pack(">HHIII", 0, 1, 0x80260000, SYNTH_MODE, 0x311E))

    run(VI_SWAP, lines=(2,))  # field 0
    check_mmio(_want_writes(
        0x00260100, 0x140, 0x0404233A, 0x271, 0x00150C69, 0x0C6F0C6E,
        0x00800300, 0x00300210, 0x000A0250, 4, 0x01230200, 0x02100400, 0x311E,
    ), "two-field even")
    check_ptrs(CTX0, CTX1)

    run(VI_SWAP, lines=(3,))  # field 1
    check_mmio(_want_writes(
        0x00260380, 0x140, 0x0404233A, 0x271, 0x00150C69, 0x0C6F0C6E,
        0x00800300, 0x00310211, 0x000B0251, 6, 0x01230200, 0x04300800, 0x311E,
    ), "two-field odd")
    check_ptrs(CTX1, CTX0)

    # X/Y scale: x.scale keeps caller low 12 bits + mode high bits; y.scale = int(0.75 * 0x800) | 0x04300000.
    put(CTX0, struct.pack(">H", 0x02 | 0x04))
    put(CTX0 + 0x20, struct.pack(">IfH2x", 0x00000333, 0.75, 0))
    run(VI_SWAP, lines=(5,))  # field 1
    check_mmio(_want_writes(
        0x00260380, 0x140, 0x0404233A, 0x271, 0x00150C69, 0x0C6F0C6E,
        0x00800300, 0x00310211, 0x000B0251, 6, 0x01230333, 0x04300600, 0x311E,
    ), "X/Y scale flags")
    check_ptrs(CTX0, CTX1)

    # Repeat-line drops field origin and zeroes yScale.
    put(CTX1, struct.pack(">H", 0x40))
    run(VI_SWAP, lines=(7,))
    check_mmio(_want_writes(
        0x00260000, 0x140, 0x0404233A, 0x271, 0x00150C69, 0x0C6F0C6E,
        0x00800300, 0x00310211, 0x000B0251, 6, 0x01230200, 0, 0x311E,
    ), "repeat-line flag")
    check_ptrs(CTX1, CTX0)

    # Fade drops field origin and packs (y.offset << 16) & 0x03FF0000, overriding repeat-line.
    put(CTX0, struct.pack(">H", 0x40 | 0x80))
    put(CTX0 + 0x28, struct.pack(">H", 0x05A5))
    run(VI_SWAP, lines=(8,))
    check_mmio(_want_writes(
        0x00260000, 0x140, 0x0404233A, 0x271, 0x00150C69, 0x0C6F0C6E,
        0x00800300, 0x00300210, 0x000A0250, 4, 0x01230200, 0x01A50000, 0x311E,
    ), "fade flag")
    check_ptrs(CTX0, CTX1)

    _screen_sizes(run, put, read, verify, pal)
    for g in guards:
        verify(g, GUARD)
    verify(NTSC_MODE, ntsc)
    verify(MODE_TABLE, modes)
    if initial_pal != pal:
        raise ValueError("initial PAL mode differs from entry 16")
    verify(PAL_MODE, pal)
    if executed != ROUTINES:
        raise ValueError(f"vicalls missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print(f"MIPS vicalls passed ({len(executed)} real routines, NTSC/PAL, fields, features, screen sizes and depth)")
