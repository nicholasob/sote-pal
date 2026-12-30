"""Exercise attached tow-cable update (func_80087B00) with real beam-ring subdivision."""
import math
import struct

from linked import CallBuffers, guarded_calls
from resources import GUARD, RAM

UPDATE, DROP, ADVANCE = 0x80087B00, 0x80087030, 0x800870E8
SOUND = 0x800072C0
ARCS, BEAM, SPAWN_SHOT = 0x80032ACC, 0x800329B0, 0x800324B0
MAT4_ID, MAT4_ROT = 0x80010F10, 0x800102E0
VEC3_LEN, VEC3_DIST, VEC3_NORM, VEC3_CROSS, VEC3_SCALE = (
    0x8000F0A4, 0x8000F174, 0x8000F1E0, 0x8000F240, 0x8000F2C8
)
SQRT = 0x800BE510

# 15 genuine compiled routines across 7 units (zero hooks, zero stubs, zero draw assets).
ROUTINES = {
    UPDATE, DROP, ADVANCE, SOUND, ARCS, BEAM, SPAWN_SHOT,
    MAT4_ID, MAT4_ROT, VEC3_LEN, VEC3_DIST, VEC3_NORM, VEC3_CROSS, VEC3_SCALE, SQRT,
}

# Verified linked .data / runtime globals (matching tests/cablecalls.py).
ACTIVE, TARGET, COUNT = 0x800E2F00, 0x800E2F04, 0x800E2F08
LAST, DIRECTION, RELEASE, EXTEND = 0x800E2F0C, 0x800E2F10, 0x800E2F14, 0x800E2F18
CORNERS_DATA = 0x800E2F1C
MESSAGE_TIME, MESSAGE_ID = 0x800E2D10, 0x800E2D14
POINTS, FALLING_END = 0x8018FA78, 0x8018FAF0
SHOT_CURSOR, SHOT_FIRST, SHOT_END = 0x800DE0E0, 0x800DE0EC, 0x800DE0F8
BEAM_CURSOR, BEAM_FIRST, BEAM_END = 0x800DE0E8, 0x800DE0F4, 0x800DE100
SHOT_ARRAY = 0x80114430
SFX_VOLUME = 0x800D5B40
DIFFICULTY = 0x80113DFA
FRAME_DT = 0x80190068

SHIP_SIZE, WALKER_SIZE, SHOT_SIZE = 0x25C, 0x248, 0xB8
RING_SLOTS = 32
CORNERS = ((34.0, 14.5), (-34.0, 14.5), (-34.0, -14.5), (34.0, -14.5))


def _near3(a, b, tol=1e-3):
    return all(abs(x - y) <= tol for x, y in zip(a, b))


def exercise(results, sections):
    tables = ((ACTIVE, 0x4C), (SHOT_CURSOR, 36))
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "towbend", 250000, tables)
    mem = CallBuffers(vm)

    def expect(addr, fmt, *vals):
        verify(addr, struct.pack(">" + fmt, *vals))

    expect(ACTIVE, "I", 0)
    expect(CORNERS_DATA, "6f", 34.0, 14.5, 0.0, -34.0, 14.5, 0.0)
    expect(SHOT_CURSOR, "18h", *([-1] * 18))

    ship, walker = mem.alloc(SHIP_SIZE), mem.alloc(WALKER_SIZE)
    mem.store(walker, "I", int.from_bytes(b"ATAT", "big"))
    mem.store(walker + 0x50, "3f", 0.0, 0.0, 0.0)

    # Ring 4 (SHOT_BEAM) with poisoned guard slots at both ends (zero GPU/draw assets).
    shots_buf = mem.alloc((RING_SLOTS + 2) * SHOT_SIZE, fill=0x55)
    shots = shots_buf + SHOT_SIZE
    mem.store(SHOT_ARRAY, "I", shots)
    mem.store(BEAM_FIRST, "h", 0)
    mem.store(BEAM_END, "h", RING_SLOTS)
    mem.store(SFX_VOLUME, "f", 0.0)  # zero volume keeps sound queue out of this test
    adjacent = POINTS + 9 * 12
    vm.mem_write(adjacent - RAM, GUARD[:12])

    def run_update(*, target=walker, active=1, count=1, corner_idx=0, prev_dir=0, diff=2,
                   delta=(0.0, -40.0, 0.0), corner_z=22.0, fwd=(0.0, 1.0, 0.0), state=0,
                   release=0.0, extend=1.0, dt=1.0 / 60.0, fall_end=(50.0, 60.0, 5.0),
                   extra_points=None, expect_writes=True):
        mem.store(DIFFICULTY, "h", diff)
        mem.store(FRAME_DT, "d", dt)
        mem.store(ACTIVE, "IIh2xh2xh2xff", active, target, count, corner_idx, prev_dir, release, extend)
        mem.store(MESSAGE_TIME, "fi", 0.0, 0)
        mem.store(FALLING_END, "3f", *fall_end)
        mem.store(BEAM_CURSOR, "h", 0)
        vm.mem_write(shots - RAM, bytes(RING_SLOTS * SHOT_SIZE))
        vm.mem_write(POINTS - RAM, bytes(9 * 12))

        pts = extra_points if extra_points is not None else [(*CORNERS[corner_idx], corner_z)] * max(count, 0)
        for i, pt in enumerate(pts):
            mem.store(POINTS + i * 12, "3f", *pt)
        c = pts[count - 1] if count > 0 else (34.0, 14.5, corner_z)
        # Choose ship position so P = ship.pos - 5*fwd satisfies C - P == delta.
        p = (c[0] - delta[0], c[1] - delta[1], c[2] - delta[2])
        ship_pos = (p[0] + 5.0 * fwd[0], p[1] + 5.0 * fwd[1], p[2] + 5.0 * fwd[2])
        mem.store(ship + 0x30, "3f", *fwd)
        mem.store(ship + 0x50, "3f", *ship_pos)
        mem.store(ship + 0x1F0, "i", state)

        writable = ()
        if expect_writes:
            writable = (
                (ACTIVE, 4), (COUNT, 2), (LAST, 2), (DIRECTION, 2), (RELEASE, 8),
                (MESSAGE_TIME, 8), (POINTS, 9 * 12), (FALLING_END, 12),
                (BEAM_CURSOR, 2), (shots, RING_SLOTS * SHOT_SIZE),
            )
        invoke(UPDATE, ship, writable=writable)
        n_beams, = mem.load(BEAM_CURSOR, "h")
        st = mem.load(ACTIVE, "IIh2xh2xh2xff")
        msg = mem.load(MESSAGE_TIME, "fi")
        fend = mem.load(FALLING_END, "3f")
        return st, msg, fend, n_beams, p, c

    def beam_endpoints(idx):
        s = shots + idx * SHOT_SIZE
        orig = mem.load(s + 0x94, "3f")
        ext = mem.load(s + 0x84, "3f")
        return orig, tuple(o + e for o, e in zip(orig, ext))

    # 1. Empty target: strictly zero writes.
    run_update(target=0, expect_writes=False)

    # 2. Active with count==0: calls CABLE_LOST() and emits zero beams.
    st, msg, _, n_beams, _, _ = run_update(active=1, count=0, release=0.0)
    if st[0] != 0 or st[5] != 3.0 or msg != (2.0, 14) or n_beams != 0:
        raise ValueError(f"active count==0: {(st, msg, n_beams)}")

    # 3. Core two-scale & dot-product distinction (all with unit |fwd| == 1):
    #    3a. First straight-line dot POSITIVE (+0.8), second midpoint dot NEGATIVE (-0.316) -> CONTINUES.
    #        Also checks exact bend geometry through spawned SHOT_BEAM endpoints (P -> curved via B -> C).
    st, _, fend, n_beams, p, c = run_update(delta=(-30.0, 40.0, 0.0), fwd=(0.0, 1.0, 0.0))
    if st[0] != 1 or n_beams != 10 or not _near3(fend, p):
        raise ValueError(f"dot1>0 facing<0 should continue: {(st, fend, n_beams)}")
    s0_from, _ = beam_endpoints(0)
    _, s9_to = beam_endpoints(9)
    s5_mid, _ = beam_endpoints(5)
    # bend_y = P_y - 50 pulls the subdivided arc midpoint (-15.07) well below straight midpoint (-5.5).
    if not _near3(s0_from, p) or not _near3(s9_to, c) or s5_mid[1] >= (p[1] + c[1]) * 0.5 - 5.0:
        raise ValueError(f"bend arc mismatch: start={s0_from}, mid={s5_mid}, end={s9_to}, P={p}, C={c}")

    #    3b. Maximum positive first dot (+1.0) with exact middle == position (second scale 0->0.0001f guard
    #        and strict facing > 0.0 check: facing == 0.0 must CONTINUE, not release).
    st, _, fend, n_beams, p, _ = run_update(delta=(0.0, 40.0, 0.0), fwd=(0.0, 1.0, 0.0))
    if st[0] != 1 or n_beams != 10 or not _near3(fend, p):
        raise ValueError(f"exact facing==0 must continue: {(st, fend, n_beams)}")

    #    3c. Zero first vector (delta == (0,0,0)): exercises first scale 0->0.0001f guard; continues.
    st, _, fend, n_beams, p, _ = run_update(delta=(0.0, 0.0, 0.0), fwd=(0.0, 1.0, 0.0))
    if st[0] != 1 or n_beams != 10 or not _near3(fend, p):
        raise ValueError(f"zero delta1 guard failed: {(st, fend, n_beams)}")

    #    3d. First straight-line dot NEGATIVE (-0.011), second midpoint dot POSITIVE (+0.097) -> RELEASES.
    #        Uses unit fwd=(0, 0.28, 0.96) and delta=(0, -25, +7): B_z=(P_z+C_z)/2 makes 4*(M-P).F > 0!
    st, msg, fend, n_beams, _, _ = run_update(delta=(0.0, -25.0, 7.0), fwd=(0.0, 0.28, 0.96))
    if st[0] != 0 or st[5] != 3.0 or msg != (2.0, 14) or n_beams != 0 or fend != (50.0, 60.0, 5.0):
        raise ValueError(f"dot1<0 facing>0 must release early: {(st, msg, fend, n_beams)}")

    #    3e. Both dots positive (unit fwd=(0, 0.8, 0.6), delta=(0, 40, 0)) -> RELEASES early (0 beams).
    st, msg, _, n_beams, _, _ = run_update(delta=(0.0, 40.0, 0.0), fwd=(0.0, 0.8, 0.6))
    if st[0] != 0 or msg != (2.0, 14) or n_beams != 0:
        raise ValueError(f"dot1>0 facing>0 must release: {(st, msg, n_beams)}")

    # 4. Length (170 vs 250 by difficulty), inside-footprint (count 3 vs 4), and altitude (66.0) bounds.
    for label, kw, want_active in (
        ("len_170_med_ok", {"diff": 2, "delta": (-170.0, 0.0, 0.0)}, 1),
        ("len_170_5_med_break", {"diff": 2, "delta": (-170.5, 0.0, 0.0)}, 0),
        ("len_170_5_easy_ok", {"diff": 1, "delta": (-170.5, 0.0, 0.0)}, 1),
        ("len_250_5_easy_break", {"diff": 1, "delta": (-250.5, 0.0, 0.0)}, 0),
        ("inside_cnt3_ok", {"count": 3, "delta": (34.0, 14.5, 0.0), "fwd": (0.0, -1.0, 0.0)}, 1),
        ("inside_cnt4_break", {"count": 4, "delta": (34.0, 14.5, 0.0), "fwd": (0.0, -1.0, 0.0)}, 0),
        ("alt_66_ok", {"corner_z": 66.0, "delta": (-10.0, -10.0, 0.0)}, 1),
        ("alt_66_1_break", {"corner_z": 66.1, "delta": (-10.0, -10.0, 0.0)}, 0),
    ):
        st, _, _, _, _, _ = run_update(**kw)
        if st[0] != want_active:
            raise ValueError(f"{label}: active={st[0]}, want {want_active}")

    # 5. Corner advance (func_800870E8) + multi-segment curved (from[0]==to[0]) & straight beam arcs
    #    + extension clamp sound (func_800072C0).
    pts2 = [(34.0, -14.5, 20.0), (34.0, 14.5, 22.0)]
    st, _, _, n_beams, _, _ = run_update(
        count=2, corner_idx=0, prev_dir=0, delta=(80.0, 50.0, 0.0), fwd=(0.0, 1.0, 0.0),
        extend=0.99, dt=0.05, extra_points=pts2,
    )
    # count advances 2->3 (corner 0->1: (-34, 14.5)); segments: 4 (same X) + 1 (diff X) + 10 (trailing) = 15.
    if st[0] != 1 or st[2] != 3 or st[3] != 1 or st[4] != 1 or st[6] != 1.0 or n_beams != 15:
        raise ValueError(f"corner advance & arcs failed: {(st, n_beams)}")

    # 6. Speeder state 4 drops cable then falls while release > 0; release <= DT clears count to 0.
    st, _, fend, n_beams, _, _ = run_update(
        active=1, count=2, state=4, release=0.5, dt=0.1, fall_end=(10.0, 20.0, 1.0), extra_points=pts2,
    )
    if st[0] != 0 or st[2] != 2 or abs(fend[2] - 0.0) > 1e-5 or n_beams != 14:
        raise ValueError(f"state 4 drop/fall failed: {(st, fend, n_beams)}")
    st, _, _, n_beams, _, _ = run_update(active=0, count=2, release=0.05, dt=0.1, extra_points=pts2)
    if st[2] != 0 or n_beams != 0:
        raise ValueError(f"expired release failed: {(st, n_beams)}")

    verify(adjacent, GUARD[:12])
    verify(shots_buf, b"\x55" * SHOT_SIZE)
    verify(shots + RING_SLOTS * SHOT_SIZE, b"\x55" * SHOT_SIZE)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"towbend missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print(f"MIPS towbend passed ({len(ROUTINES)} routines, two scales, dot1 vs dot2, arcs and guards)")
