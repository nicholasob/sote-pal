"""Exercise gun late-turn dispatch and barrel orientation with synthetic targets."""
import math
import struct

from linked import CallBuffers, guarded_calls

LATE_TURN = 0x80086C68          # func_80086C68 (src/gun_actor.c)
ORIENT = 0x80085E40             # func_80085E40 (src/gun_actor.c)
MAT4_ROW = 0x8000F35C           # mat4GetRow3 (src/geometry.c)
VEC3_COPY = 0x8000EF6C          # vec3Copy (src/geometry.c)
VEC3_DOT = 0x8000F074           # vec3Dot (src/geometry.c)
VEC3_LEN = 0x8000F0A4           # vec3Length (src/geometry.c)
VEC3_NORM = 0x8000F1E0          # vec3Normalize (src/geometry.c)
VEC3_CROSS = 0x8000F240         # vec3Cross (src/geometry.c)
VEC3_SCALE = 0x8000F2C8         # vec3Scale (src/geometry.c)
VEC3_ADD_SCALED = 0x8000F2F4    # vec3AddScaled (src/geometry.c)
SQRT_FLOAT = 0x800BE510         # sqrtf (src/main/800BE510.c)
ROUTINES = {
    LATE_TURN, ORIENT, MAT4_ROW, VEC3_COPY, VEC3_DOT, VEC3_LEN,
    VEC3_NORM, VEC3_CROSS, VEC3_SCALE, VEC3_ADD_SCALED, SQRT_FLOAT,
}

FRAME_DT = 0x80190068           # double D_80190068
GUN_SIZE = 0x150
TARGET_SIZE = 0x70
GUN_RANGE = 1800.0
GUN_HEIGHT = 30.0

GUN_OFF, GUN_SEARCH, GUN_FIRE, GUN_FALL, GUN_BURN = 0, 1, 2, 3, 4
GUN_WITH_BARREL, GUN_TURNS, GUN_BUILDING = 0, 1, 2

IDENTITY = (
    1.0, 0.0, 0.0, 0.0,
    0.0, 1.0, 0.0, 0.0,
    0.0, 0.0, 1.0, 0.0,
    0.0, 0.0, 0.0, 1.0,
)


def _norm3(v):
    length = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    return (v[0] / length, v[1] / length, v[2] / length) if length else (0.0, 0.0, 0.0)


def _cross3(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _near(got, want, tol=1e-4):
    return all(abs(a - b) <= tol for a, b in zip(got, want))


def _reference_orient(gun_pos, barrel_fwd, forward, target_ptr, target_pos, target_heading,
                      bottom, top, old_dist, dt):
    elapsed = min(float(dt), 0.1)
    origin = (gun_pos[0], gun_pos[1], gun_pos[2] + GUN_HEIGHT)
    dist = old_dist
    facing = 0.0
    to_target = (0.0, 0.0, 0.0)
    if target_ptr:
        lead = old_dist * 0.1
        aim_z = bottom + (top - bottom) * 0.5
        tpos = (
            target_pos[0] + target_heading[0] * lead,
            target_pos[1] + target_heading[1] * lead,
            target_pos[2] + target_heading[2] * lead + aim_z,
        )
        diff = (tpos[0] - origin[0], tpos[1] - origin[1], tpos[2] - origin[2])
        dist = math.sqrt(diff[0] * diff[0] + diff[1] * diff[1] + diff[2] * diff[2])
        to_target = _norm3(diff)
        facing = sum(a * b for a, b in zip(barrel_fwd, to_target))

    side_raw = (forward[1], -forward[0], 0.0)
    up = _norm3(_cross3(side_raw, forward))
    side = _norm3(side_raw)
    step = elapsed * 3.0
    up = (up[0] * step, up[1] * step, up[2] * step)
    side = (side[0] * step, side[1] * step, side[2] * step)

    lost = (dist > GUN_RANGE) or (target_ptr == 0)
    if lost:
        target_out = 0
        dist = GUN_RANGE
        facing = 0.5
        to_target = (-barrel_fwd[0], -barrel_fwd[1], barrel_fwd[2])
    else:
        target_out = target_ptr

    aim_dir = to_target
    turn = forward[0] * to_target[1] - forward[1] * to_target[0]
    new_fwd = _norm3((
        forward[0] + up[0] - side[0] * turn,
        forward[1] + up[1] - side[1] * turn,
        forward[2] + up[2] - side[2] * turn,
    ))
    new_fwd = (new_fwd[0], new_fwd[1], 0.0)
    row0 = (new_fwd[1], -new_fwd[0], 0.0)
    row1 = new_fwd
    row2 = (0.0, 0.0, 1.0)
    return lost, target_out, dist, facing, aim_dir, new_fwd, (row0, row1, row2)


def exercise(results, sections):
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "gun turns", 50000, ())
    mem = CallBuffers(vm)
    gun = mem.alloc(GUN_SIZE, fill=0xA5)
    target = mem.alloc(TARGET_SIZE, fill=0x5A)
    seen = set()

    def setup_target(pos, heading=(0.0, 1.0, 0.0), bottom=0.0, top=0.0):
        mat = list(IDENTITY)
        mat[4:7] = heading
        mat[12:15] = pos
        mem.store(target + 0x20, "16f", *mat)
        mem.store(target + 0x68, "2f", bottom, top)

    def setup_gun(gun_type, state, gun_pos=(0.0, 0.0, 0.0), forward=(0.0, 1.0, 0.0),
                  barrel_fwd=None, target_ptr=0, old_dist=0.0, dt=0.05):
        if barrel_fwd is None:
            barrel_fwd = forward
        mat = list(IDENTITY)
        mat[12:15] = gun_pos
        barrel = [
            barrel_fwd[1], -barrel_fwd[0], 0.0, 7.0,
            barrel_fwd[0], barrel_fwd[1], barrel_fwd[2], 8.0,
            0.0, 0.0, 1.0, 9.0,
            11.0, 12.0, 13.0, 1.0,
        ]
        mem.store(gun + 0x20, "16f", *mat)
        mem.store(gun + 0x78, "16f", *barrel)
        mem.store(gun + 0xB8, "Iif3ff", target_ptr, 0x11223344, -9.0, 0.0, 0.0, 0.0, old_dist)
        mem.store(gun + 0xE8, "3f", *forward)
        mem.store(gun + 0xF4, "f4ifi", 0.25, state, 0x12345678, 3, 0x76543210, 50.0, gun_type)
        mem.store(FRAME_DT, "d", dt)

    def active_writes(clears_target):
        slices = [(gun + 0x78, 12), (gun + 0x88, 12), (gun + 0x98, 12),
                  (gun + 0xC0, 20), (gun + 0xE8, 12)]
        if clears_target:
            slices.append((gun + 0xB8, 4))
        return tuple(slices)

    def check_orient_state(expected, label):
        _, target_out, dist, facing, aim_dir, new_fwd, rows = expected
        got_target, = mem.load(gun + 0xB8, "I")
        got_facing, = mem.load(gun + 0xC0, "f")
        got_dir = mem.load(gun + 0xC4, "3f")
        got_dist, = mem.load(gun + 0xD0, "f")
        got_fwd = mem.load(gun + 0xE8, "3f")
        got_rows = (mem.load(gun + 0x78, "3f"), mem.load(gun + 0x88, "3f"), mem.load(gun + 0x98, "3f"))
        if got_target != target_out:
            raise ValueError(f"{label}: aim.target=0x{got_target:X}, want 0x{target_out:X}")
        if not (abs(got_dist - dist) <= 1e-3 and abs(got_facing - facing) <= 1e-4):
            raise ValueError(f"{label}: dist/facing=({got_dist},{got_facing}) != ({dist},{facing})")
        if not (_near(got_dir, aim_dir) and _near(got_fwd, new_fwd)):
            raise ValueError(f"{label}: dir/fwd=({got_dir},{got_fwd}) != ({aim_dir},{new_fwd})")
        for idx, (gr, wr) in enumerate(zip(got_rows, rows)):
            if not _near(gr, wr):
                raise ValueError(f"{label}: barrel[{idx}]={gr} != {wr}")
        if got_fwd[2] != 0.0 or got_rows[2] != (0.0, 0.0, 1.0):
            raise ValueError(f"{label}: bad vertical barrel row {got_fwd} / {got_rows[2]}")
        # Orthogonal horizontal rows with matching length (and untouched column 3 + row 3).
        if abs(got_rows[0][0] * got_rows[1][0] + got_rows[0][1] * got_rows[1][1]) > 1e-5:
            raise ValueError(f"{label}: non-orthogonal horizontal barrel rows {got_rows[:2]}")
        if mem.load(gun + 0xFC, "i") != (0x12345678,):
            raise ValueError(f"{label}: gun.timer unexpectedly modified")

    # 1. Dispatch matrix across all 3 gun types (+ out-of-range 3) and 5 states (+ -1, 5).
    setup_target((-400.0, 0.0, 30.0))
    ref_left = _reference_orient((0, 0, 0), (0, 1, 0), (0, 1, 0), target,
                                 (-400.0, 0.0, 30.0), (0, 1, 0), 0.0, 0.0, 0.0, 0.05)
    taken = {}
    search_snap = None
    for gun_type in (GUN_WITH_BARREL, GUN_TURNS, GUN_BUILDING, 3):
        for state in (-1, GUN_OFF, GUN_SEARCH, GUN_FIRE, GUN_FALL, GUN_BURN, 5):
            setup_gun(gun_type, state, target_ptr=target, dt=0.05)
            should_turn = (gun_type != GUN_BUILDING) and (state in (GUN_SEARCH, GUN_FIRE))
            executed.discard(ORIENT)
            call(LATE_TURN, gun, writable=active_writes(False) if should_turn else ())
            seen |= executed
            did_turn = ORIENT in executed
            taken[(gun_type, state)] = taken.get((gun_type, state), 0) + int(did_turn)
            if did_turn != should_turn:
                raise ValueError(f"dispatch mismatch for type={gun_type} state={state}: {did_turn}")
            if should_turn:
                check_orient_state(ref_left, f"type={gun_type},state={state}")
                if gun_type == GUN_WITH_BARREL and state == GUN_SEARCH:
                    search_snap = mem.read(gun, GUN_SIZE)
                elif gun_type == GUN_WITH_BARREL and state == GUN_FIRE:
                    # Search and fire produce identical late-turn updates except gun.state itself.
                    fire_snap = bytearray(mem.read(gun, GUN_SIZE))
                    struct.pack_into(">i", fire_snap, 0xF8, GUN_SEARCH)
                    if bytes(fire_snap) != search_snap:
                        raise ValueError("GUN_SEARCH and GUN_FIRE diverged in late turn")
    if sum(taken.values()) != 6:
        raise ValueError(f"unexpected total orient invocations: {taken}")

    # 2. Turn sign symmetry (left CCW vs right CW) and lead + height midpoint orientation.
    setup_target((400.0, 0.0, 30.0))
    setup_gun(GUN_TURNS, GUN_FIRE, target_ptr=target, dt=0.05)
    ref_right = _reference_orient((0, 0, 0), (0, 1, 0), (0, 1, 0), target,
                                  (400.0, 0.0, 30.0), (0, 1, 0), 0.0, 0.0, 0.0, 0.05)
    call(LATE_TURN, gun, writable=active_writes(False))
    seen |= executed
    check_orient_state(ref_right, "turn_right")
    fwd_right = mem.load(gun + 0xE8, "3f")
    if not (ref_left[5][0] < 0.0 < fwd_right[0] and abs(fwd_right[0] + ref_left[5][0]) < 1e-5):
        raise ValueError(f"turn sign asymmetry: left={ref_left[5]} right={fwd_right}")

    setup_target((300.0, 500.0, 20.0), heading=(1.0, 0.0, 0.0), bottom=-10.0, top=50.0)
    setup_gun(GUN_WITH_BARREL, GUN_FIRE, gun_pos=(100.0, -50.0, 10.0),
              forward=(0.6, 0.8, 0.0), target_ptr=target, old_dist=500.0, dt=0.04)
    ref_lead = _reference_orient((100.0, -50.0, 10.0), (0.6, 0.8, 0.0), (0.6, 0.8, 0.0), target,
                                 (300.0, 500.0, 20.0), (1.0, 0.0, 0.0), -10.0, 50.0, 500.0, 0.04)
    call(LATE_TURN, gun, writable=active_writes(False))
    seen |= executed
    check_orient_state(ref_lead, "lead_and_height")

    # 3. Elapsed clamp: dt=0.05 < dt=0.1 == dt=0.5 == dt=5.0, and dt=0.0 holds heading.
    setup_target((400.0, 0.0, 30.0))
    snaps = {}
    for dt in (0.0, 0.05, 0.1, 0.5, 5.0):
        setup_gun(GUN_WITH_BARREL, GUN_SEARCH, target_ptr=target, dt=dt)
        ref = _reference_orient((0, 0, 0), (0, 1, 0), (0, 1, 0), target,
                                (400.0, 0.0, 30.0), (0, 1, 0), 0.0, 0.0, 0.0, dt)
        call(LATE_TURN, gun, writable=active_writes(False))
        seen |= executed
        check_orient_state(ref, f"dt={dt}")
        snaps[dt] = (mem.read(gun, GUN_SIZE), mem.load(gun + 0xE8, "3f"))
    if snaps[0.0][1] != (0.0, 1.0, 0.0):
        raise ValueError(f"dt=0 moved heading to {snaps[0.0][1]}")
    if not (0.0 < snaps[0.05][1][0] < snaps[0.1][1][0]):
        raise ValueError("dt=0.05 did not turn strictly less than dt=0.1")
    if snaps[0.1][0] != snaps[0.5][0] or snaps[0.1][0] != snaps[5.0][0]:
        raise ValueError("elapsed clamp failed for dt > 0.1")

    # 4. Exact range boundary (1800.0 kept vs 1800.5 lost), lead-pushed loss, and null target.
    setup_target((1800.0, 0.0, 30.0))
    setup_gun(GUN_WITH_BARREL, GUN_FIRE, target_ptr=target, old_dist=0.0, dt=0.05)
    ref_at = _reference_orient((0, 0, 0), (0, 1, 0), (0, 1, 0), target,
                               (1800.0, 0.0, 30.0), (0, 1, 0), 0.0, 0.0, 0.0, 0.05)
    call(LATE_TURN, gun, writable=active_writes(False))
    seen |= executed
    check_orient_state(ref_at, "range_exact_1800")

    for label, tpos, theading, old_dist in (
        ("range_over_1800_5", (1800.5, 0.0, 30.0), (0.0, 1.0, 0.0), 0.0),
        ("lead_over_1800", (1790.0, 0.0, 30.0), (1.0, 0.0, 0.0), 200.0),
    ):
        setup_target(tpos, heading=theading)
        setup_gun(GUN_TURNS, GUN_FIRE, target_ptr=target, old_dist=old_dist, dt=0.05)
        ref_lost = _reference_orient((0, 0, 0), (0, 1, 0), (0, 1, 0), target,
                                     tpos, theading, 0.0, 0.0, old_dist, 0.05)
        call(LATE_TURN, gun, writable=active_writes(True))
        seen |= executed
        check_orient_state(ref_lost, label)

    # Null target with distinct barrel forward exercises reversed toTarget turn directly in func_80085E40.
    setup_gun(GUN_WITH_BARREL, GUN_SEARCH, forward=(0.0, 1.0, 0.0),
              barrel_fwd=(1.0, 0.0, 0.0), target_ptr=0, old_dist=200.0, dt=0.05)
    ref_null = _reference_orient((0, 0, 0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), 0,
                                 (0, 0, 0), (0, 1, 0), 0.0, 0.0, 200.0, 0.05)
    call(ORIENT, gun, writable=active_writes(True))
    seen |= executed
    check_orient_state(ref_null, "null_target_direct")

    mem.check_guards(verify)
    if seen != ROUTINES:
        raise ValueError(f"gun turns missed routines {sorted(hex(a) for a in ROUTINES - seen)}")
    print("MIPS gun turns passed dispatch counts, range boundary, elapsed clamp, turn sign and barrel basis")
