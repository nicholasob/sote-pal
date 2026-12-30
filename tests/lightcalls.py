"""Check lighting, fog and the clear commands built by the compiled renderer."""
import math
import struct

from framecalls import (AMBIENT, CURSOR, DEPTH, DIFFUSE, DIRECTION, FOG_FAR, FOG_NEAR, FOG_RGB,
                        FRAME, LIGHTS, LOCKED, PACKET, PHYSICAL, SET_FOG)
from linked import CallBuffers, guarded_calls
from resources import STACK

SET_LIGHT, SET_CLEAR, CLEAR_FRAME = 0x800BBBE4, 0x800BBD20, 0x800BBF28
VEC3_NORM, VEC3_LEN, SQRT_FLOAT = 0x8000F1E0, 0x8000F0A4, 0x800BE510
ROUTINES = {LIGHTS, SET_FOG, SET_LIGHT, SET_CLEAR, CLEAR_FRAME, PHYSICAL, VEC3_NORM, VEC3_LEN, SQRT_FLOAT}

FRAME_SYNC, CLEAR_RGB, NORM_EPS = 0x800E8F28, 0x800E8F50, 0x800EA1B0
NO_LIGHTING, NO_FOG = 0x800D5B50, 0x800D5B54
SCREEN_INDEX, SCREEN_MODES = 0x800D5BD0, 0x800D5BD4
COLOR_FB = 0x8013E514


def _cdiv(num, den):
    q = abs(num) // abs(den)
    return -q if (num < 0) != (den < 0) else q


def _s16(value):
    value &= 0xFFFF
    return value - 0x10000 if value >= 0x8000 else value


def _pack_rgba5551(r, g, b, a=1):
    return (((r << 8) & 0xF800) | ((g << 3) & 0x7C0) | ((b >> 2) & 0x3E) | (a & 1)) & 0xFFFF


def _gfx_words(commands):
    return b"".join(struct.pack(">II", (op << 24) | fields, value & 0xFFFFFFFF)
                    for op, fields, value in commands)


def clear_commands(depth, color, depth_siz, fill_val):
    """Clear the depth buffer and optionally fill the color image."""
    rect = ((319 & 0x3FF) << 14) | ((239 & 0x3FF) << 2)
    cmds = [
        (0xE7, 0, 0),
        (0xBA, (20 << 8) | 2, 3 << 20),
        (0xFF, (2 << 19) | 319, depth),
        (0xF7, 0, 0xFFFCFFFC),
        (0xF6, rect, 0),
        (0xE7, 0, 0),
        (0xFF, (depth_siz << 19) | 319, color),
    ]
    if fill_val is not None:
        cmds.extend(((0xF7, 0, fill_val), (0xF6, rect, 0), (0xE7, 0, 0)))
    cmds.append((0xBA, (20 << 8) | 2, 0))
    return _gfx_words(cmds)


def exercise(results, sections):
    tables = ((PACKET, 42), (DIRECTION, 26), (NORM_EPS, 8))
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "light setup", 50000, tables)
    mem = CallBuffers(vm)

    # Verify initial .data and .rodata payloads from compiled PAL sources.
    verify(PACKET, (
        bytes((128, 128, 128, 0)) * 2 + bytes(8) + struct.pack(">3b5x", 0, 100, -20)
        + struct.pack(">i4h3h", 1, 255, 255, 255, 255, 0, 0, 0)
    ))
    verify(DIRECTION, struct.pack(">6h4h3h", 0, 0, 120, 0, 0, 120, 0, 0, 0, 1, -1, 0, -1))
    verify(NORM_EPS, struct.pack(">2f", 0.0001, 0.0001))

    # Plant non-zero sentinels in Lights1 padding bytes, D_800E8F2C[3], axis[1], and fog pad.
    for off, val in ((3, 0xA1), (7, 0xA2), (11, 0xA3), (15, 0xA4)):
        mem.store(PACKET + off, "B", val)
    mem.store(PACKET + 19, "5B", 0xB1, 0xB2, 0xB3, 0xB4, 0xB5)
    mem.store(AMBIENT + 6, "h", 0x4321)
    mem.store(DIRECTION + 6, "3h", 77, -88, 99)
    mem.store(FOG_NEAR + 2, "H", 0x5A5A)

    frame = mem.alloc(0x148 + 16 * 8)
    glist = frame + 0x148
    vec_buf = mem.alloc(12)
    mem.store(FRAME, "I", frame)
    mem.store(frame + 0x140, "H", 0x2468)
    mem.store(SCREEN_MODES, "5h", 320, 240, 16, 0, 0)
    mem.store(SCREEN_MODES + 10, "5h", 320, 240, 32, 1, 0)

    packet_writes = (
        (PACKET, 3), (PACKET + 4, 3), (PACKET + 8, 3), (PACKET + 12, 3), (PACKET + 16, 3),
    )

    def run_apply(*, lighting, fog_en, mode_idx, amb, diff, axis, fog_near=None, fog_far=None, fog_rgb=None):
        mem.store(NO_LIGHTING, "B", 0 if lighting else 1)
        mem.store(NO_FOG, "B", 0 if fog_en else 1)
        mem.store(SCREEN_INDEX, "h", mode_idx)
        mem.store(CURSOR, "I", glist)
        cmds = [
            (0x01, (3 << 16) | 0x40, frame + 0xC0),
            (0x01, (2 << 16) | 0x40, frame + 0x80),
            (0xB4, 0, 0x2468),
        ]
        if lighting:
            cmds.extend((
                (0xBC, 2, 0x80000040),
                (0x03, (0x86 << 16) | 0x10, PACKET + 8),
                (0x03, (0x88 << 16) | 0x10, PACKET),
            ))
        if fog_en and fog_far is not None and fog_far > 0:
            span = fog_far - fog_near
            fm = _cdiv(128000, span) & 0xFFFF
            fo = _cdiv((500 - fog_near) * 256, span) & 0xFFFF
            r, g, b = (c & 0xFF for c in fog_rgb)
            cmds.extend((
                (0xBC, 8, (fm << 16) | fo),
                (0xF8, 0, (r << 24) | (g << 16) | (b << 8) | 0xFF),
            ))
        dither = 2 if mode_idx == 1 else 3
        cmds.append((0xBA, (6 << 8) | 2, dither << 6))
        expected = _gfx_words(cmds)
        writable = [(glist, len(expected)), (CURSOR, 4)]
        if lighting:
            writable.extend(packet_writes)
        call(LIGHTS, writable=tuple(writable))
        verify(glist, expected)
        verify(CURSOR, struct.pack(">I", glist + len(expected)))
        if lighting:
            a0, a1, a2 = (c & 0xFF for c in amb)
            d0, d1, d2 = (c & 0xFF for c in diff)
            x0, x1, x2 = (c & 0xFF for c in axis)
            verify(PACKET, bytes((
                a0, a1, a2, 0xA1, a0, a1, a2, 0xA2,
                d0, d1, d2, 0xA3, d0, d1, d2, 0xA4,
                x0, x1, x2, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5,
            )))

    # The initial fog limit is negative, so no fog commands should appear.
    run_apply(lighting=True, fog_en=True, mode_idx=0, amb=(255, 255, 255), diff=(0, 0, 0),
              axis=(0, 0, 120), fog_near=-1, fog_far=-1, fog_rgb=(0, 0, 0))

    # The caller always specifies one directional light. No count check survives.
    amb_in, diff_in = mem.alloc(12), mem.alloc(12)
    mem.store(amb_in, "3f", 255.875, -1.625, 0.5)
    mem.store(diff_in, "3f", 123.5, 0.0, -235.125)
    ambient, diffuse = (255, -1, 0), (123, 0, -235)
    writes = ((vec_buf, 12), (AMBIENT, 6), (DIFFUSE, 6), (DIRECTION, 6))
    cases = (
        ((-3.0, 4.0, -12.0), (-360.0 / 13.0, 480.0 / 13.0, -1440.0 / 13.0), (-27, 36, -110)),
        ((0.0, -5.0, 0.0), (0.0, -120.0, 0.0), (0, -120, 0)),
        ((0.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0, 0, 0)),
        ((0.0, 0.0, 5e-5), (0.0, 0.0, 5e-5 * 120.0), (0, 0, 0)),
        ((0.0001, 0.0, 0.0), (120.0, 0.0, 0.0), (120, 0, 0)),
    )
    for count, (raw_vec, want_scaled, want_axis) in zip((1, 0, 2, -1, 0x7FFFFFFF), cases):
        mem.store(vec_buf, "3f", *raw_vec)
        mem.store(STACK, "4I", *([0x5A5A5A5A] * 4))
        call(SET_LIGHT, count, amb_in, diff_in, vec_buf, writable=writes)
        verify(STACK, struct.pack(">4I", 0x5A5A5A5A, amb_in, diff_in, vec_buf))
        verify(AMBIENT, struct.pack(">3h", *ambient))
        verify(DIFFUSE, struct.pack(">3h", *diffuse))
        verify(DIRECTION, struct.pack(">3h", *want_axis))
        got = mem.load(vec_buf, "3f")
        for g, w in zip(got, want_scaled):
            if not math.isclose(g, w, abs_tol=1e-3):
                raise ValueError(f"scaled vector {got} != {want_scaled} for {raw_vec}")
        run_apply(lighting=True, fog_en=False, mode_idx=0, amb=ambient, diff=diffuse, axis=want_axis)

    # The in-place direction update precedes both color reads if the inputs alias.
    mem.store(vec_buf, "3f", 0.0, -4.0, 0.0)
    call(SET_LIGHT, 1, vec_buf, vec_buf, vec_buf, writable=writes)
    for address in (AMBIENT, DIFFUSE, DIRECTION):
        verify(address, struct.pack(">3h", 0, -120, 0))

    # Signed axis wraparound and color byte truncations on synthetic extreme shorts.
    for amb, diff, axis in (
        ((256, -1, 0x1234), (300, -300, -32768), (128, -129, -300)),
        ((0, 255, 32767), (-128, 127, 513), (127, -128, 32767)),
    ):
        mem.store(AMBIENT, "3h", *amb)
        mem.store(DIFFUSE, "3h", *diff)
        mem.store(DIRECTION, "3h", *axis)
        run_apply(lighting=True, fog_en=False, mode_idx=1, amb=amb, diff=diff, axis=axis)

    # Freeze blocks all three updates, including the three O32 argument saves.
    for frozen in (1, -1, 0x80000000):
        mem.store(LOCKED, "I", frozen & 0xFFFFFFFF)
        mem.store(STACK, "4I", *([0x5A5A5A5A] * 4))
        call(SET_LIGHT, 1, amb_in, diff_in, vec_buf, writable=())
        verify(STACK, bytes([0x5A]) * 16)
        call(SET_FOG, 100, 900, 12, 34, 56, writable=())
        call(SET_CLEAR, 11, 22, 33, writable=())
    verify(FOG_NEAR, struct.pack(">hHh", -1, 0x5A5A, -1))
    verify(CLEAR_RGB, struct.pack(">4h", 0, 0, 0, 1))

    # Exercise both narrowings from int to short to byte with fog enabled.
    mem.store(LOCKED, "I", 0)
    fog_writes = ((FOG_NEAR, 2), (FOG_FAR, 2), (FOG_RGB, 6))
    for near, far, rgb in (
        (0x10064, 0x20384, (0x10112, -0x000100DE, 0x7FFF0056)),
        (0, 1, (255, 0, 128)),
        (999, 1000, (1, 2, 3)),
        (1000, 500, (0x100, -1, 0x7F)),
        (0, 0, (4, 5, 6)),
    ):
        call(SET_FOG, near, far, rgb[0], rgb[1], rgb[2], writable=fog_writes)
        sn, sf = _s16(near), _s16(far)
        sr = tuple(_s16(c) for c in rgb)
        verify(FOG_NEAR, struct.pack(">hHh", sn, 0x5A5A, sf))
        verify(FOG_RGB, struct.pack(">3h", *sr))
        run_apply(lighting=False, fog_en=True, mode_idx=1, amb=(), diff=(), axis=(),
                  fog_near=sn, fog_far=sf, fog_rgb=sr)

    # Lighting off leaves D_800E8F10 intact; fog off skips even with positive far.
    packet_before = mem.read(PACKET, 24)
    call(SET_FOG, 100, 900, 10, 20, 30, writable=fog_writes)
    run_apply(lighting=False, fog_en=False, mode_idx=0, amb=(), diff=(), axis=(),
              fog_near=100, fog_far=900, fog_rgb=(10, 20, 30))
    verify(PACKET, packet_before)

    # The 16-bit path adds four to each channel and clamps. The 32-bit path clears to black.
    call(SET_CLEAR, 0x100FB, 0x200FC, -0x10006, writable=((CLEAR_RGB, 6),))
    verify(CLEAR_RGB, struct.pack(">4h", 251, 252, -6, 1))
    mem.store(DEPTH, "I", 0x80234000)
    mem.store(COLOR_FB, "I", 0x80260000)
    fill16 = _pack_rgba5551(255, 255, -2, 1)
    fill16_pair = (fill16 << 16) | fill16
    for mode_idx, skip, depth_siz, fill_val in (
        (0, 0, 2, fill16_pair),
        (1, 0, 3, 0xFF),
        (0, 1, 2, None),
    ):
        mem.store(SCREEN_INDEX, "h", mode_idx)
        mem.store(CURSOR, "I", glist)
        expected = clear_commands(0x234000, 0x260000, depth_siz, fill_val)
        call(CLEAR_FRAME, skip, writable=((glist, len(expected)), (CURSOR, 4)))
        verify(glist, expected)
        verify(CURSOR, struct.pack(">I", glist + len(expected)))

    verify(FRAME_SYNC, struct.pack(">i", 1))
    verify(AMBIENT + 6, struct.pack(">h", 0x4321))
    verify(DIRECTION + 6, struct.pack(">3h", 77, -88, 99))
    mem.check_guards(verify)
    if executed != ROUTINES:
        missing = sorted(hex(a) for a in ROUTINES - executed)
        raise ValueError(f"light setup routines not exercised: {missing}")
    print("MIPS light setup passed for verified data, math, signed axes, truncations, modes and freeze")
