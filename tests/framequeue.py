"""Exercise the exact frame queue and render-counter reset routines in src/status_draw.c."""
import struct

from linked import guarded_calls
from resources import RAM

WRAPPER = 0x80007750            # func_80007750 (src/overlay.c)
RESET = 0x800210E0              # func_800210E0 (src/status_draw.c)
ENQUEUE = 0x800210EC            # func_800210EC (src/status_draw.c)
ROUTINES = {WRAPPER, RESET, ENQUEUE}

COUNT = 0x800DDCF8              # short D_800DDCF8 (.data, 2 B)
RENDER_TIME = 0x8018D0A0        # unsigned int D_8018D0A0 (.bss)
RENDER_FLAG = 0x8018D0A4        # int D_8018D0A4 (.bss)
FRAMES = 0x8018D0A8             # Frame D_8018D0A8[16] (128 B)
COLORS = 0x8018D128             # Color D_8018D128[16] (64 B)
NEXT_BSS = 0x8018D168           # src/actor_update.c .bss (8 B)
LIMIT = 15

FLAG_SENTINEL = struct.pack(">I", 0x55667788)
TIME_SENTINEL = struct.pack(">I", 0xCAFEBABE)
SLOT15_FRAME = bytes.fromhex("A1A2A3A4A5A6A7A8")
SLOT15_COLOR = bytes.fromhex("B1B2B3B4")
NEXT_SENTINEL = bytes.fromhex("C1C2C3C4C5C6C7C8")


def _s16(value):
    value &= 0xFFFF
    return value - 0x10000 if value >= 0x8000 else value


def exercise(results, sections):
    vm, call, verify, executed = guarded_calls(
        results, sections, ROUTINES, "frame queue", 5000, ((COUNT, 2),)
    )
    verify(COUNT, bytes(2))
    vm.mem_write(RENDER_TIME - RAM, struct.pack(">I", 0x11223344) + FLAG_SENTINEL)
    vm.mem_write(FRAMES + LIMIT * 8 - RAM, SLOT15_FRAME)
    vm.mem_write(COLORS + LIMIT * 4 - RAM, SLOT15_COLOR)
    vm.mem_write(NEXT_BSS - RAM, NEXT_SENTINEL)

    call(RESET, writable=((RENDER_TIME, 4),))
    verify(RENDER_TIME, bytes(4) + FLAG_SENTINEL)
    vm.mem_write(RENDER_TIME - RAM, TIME_SENTINEL)

    # Each coordinate keeps its low halfword. Colors keep the low byte.
    entries = [
        (0x10020, -16, 0x8000, 0x7FFF, 0x1FF, -1, 0x1234, 0xFF80),
        (100, 20, 36, 52, 0x0100, 0x027F, 0x80FE, 0x0001),
        (32, 48, 63, 63, 10, 20, 30, 40),
        (-32, -16, -63, -31, 255, 0, 128, 64),
    ] + [
        (8 * i, 4 * i, 8 * i + 32 * (i % 6), 4 * i + 16 * (i % 4), i * 17, 255 - i, i * 31, 200)
        for i in range(4, LIMIT + 2)
    ]

    expected_frames = bytearray()
    expected_colors = bytearray()
    for idx, args in enumerate(entries):
        target = WRAPPER if idx % 2 else ENQUEUE
        if idx < LIMIT:
            writable = ((COUNT, 2), (FRAMES + idx * 8, 8), (COLORS + idx * 4, 4))
            expected_frames += struct.pack(">4h", *(_s16(v) for v in args[:4]))
            expected_colors += bytes(v & 0xFF for v in args[4:])
        else:
            writable = ()
        call(target, *args, writable=writable)
        verify(COUNT, struct.pack(">h", min(idx + 1, LIMIT)))

    verify(RENDER_TIME, TIME_SENTINEL + FLAG_SENTINEL)
    verify(FRAMES, bytes(expected_frames) + SLOT15_FRAME)
    verify(COLORS, bytes(expected_colors) + SLOT15_COLOR)
    verify(NEXT_BSS, NEXT_SENTINEL)
    if executed != ROUTINES:
        raise ValueError("incomplete frame queue call graph")
    print("MIPS frame queue passed for reset, narrowing coordinates and colors, the 15-entry cap and BSS bounds")
