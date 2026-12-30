"""Exercise train and foot trooper sight checks (func_800AF074, func_800B1EE4) on synthetic inputs."""
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM, STACK

TRAIN_SIGHT = 0x800AF074        # func_800AF074 (src/train_troop.c)
FOOT_SIGHT = 0x800B1EE4         # func_800B1EE4 (src/troop_motion.c)
VEC3_SCALE = 0x8000F2C8         # vec3Scale (src/geometry.c)
SQRT_FLOAT = 0x800BE510         # sqrtf (src/main/800BE510.c)
MIN_FACING_ADDR = 0x800EE9E4    # -0.2f in src/troop_motion.c .rodata

ROUTINES = {TRAIN_SIGHT, FOOT_SIGHT, VEC3_SCALE, SQRT_FLOAT}

TRAIN_TROOP_SIZE = 0x104
FOOT_TROOP_SIZE = 0x120
ACTOR_SIZE = 0x70
PROP_SIZE = 0xA4
AREA_SIZE = 0x20
NODE_SIZE = 0x20

PROP_SHOWN = 0x0002
PROP_OFF = 0x1000


def _train_cases(area, target):
    """(label, area, target, pos, target_pos, sight, expected_ret)"""
    return (
        ("null area", 0, target, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), 100.0, 0),
        ("null target", area, 0, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), 100.0, 0),
        ("both null", 0, 0, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), 100.0, 0),
        ("exact boundary distSq==2*sight", area, target, (10.0, 20.0, 5.0), (16.0, 28.0, 5.0), 50.0, 1),
        ("just outside distSq>2*sight", area, target, (10.0, 20.0, 5.0), (16.0, 28.0, 5.0), 49.999, 0),
        ("inside 2x but outside 1x sight", area, target, (0.0, 0.0, 0.0), (6.0, 8.0, 0.0), 60.0, 1),
        ("3D negative deltas exact boundary", area, target, (1.0, -2.0, 3.0), (-2.0, 2.0, -9.0), 84.5, 1),
        ("3D negative deltas just outside", area, target, (1.0, -2.0, 3.0), (-2.0, 2.0, -9.0), 84.49, 0),
        ("Z-only negative delta outside", area, target, (0.0, 0.0, 0.0), (0.0, 0.0, -10.0), 49.5, 0),
        ("negative sight rejects zero dist", area, target, (2.0, 3.0, 4.0), (2.0, 3.0, 4.0), -0.5, 0),
        ("zero distance zero sight boundary", area, target, (4.0, 5.0, 6.0), (4.0, 5.0, 6.0), 0.0, 1),
        ("behind trooper still visible", area, target, (0.0, 0.0, 0.0), (0.0, -5.0, 0.0), 20.0, 1),
    )


def _foot_cases(area, target, home, node):
    """(label, area, target, home, node, prop_flags, home_flags, options, fwd, pos, tpos, sight, expected_ret)"""
    base = (area, target, home, node, PROP_SHOWN, 0, 0, (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (0.0, 5.0, 0.0), 100.0)
    cases = [
        ("null area", 0, *base[1:], 0),
        ("null target", area, 0, *base[2:], 0),
        ("null home", area, target, 0, *base[3:], 0),
        ("null home->node", area, target, home, 0, *base[4:], 0),
        ("home not shown (0)", area, target, home, node, 0, *base[5:], 0),
        ("home missing PROP_SHOWN bit", area, target, home, node, 0x7FFD, *base[5:], 0),
        ("home PROP_SHOWN with sign bit", area, target, home, node, -0x7FFE, *base[5:], 1),
        ("home PROP_OFF set", area, target, home, node, PROP_SHOWN, PROP_OFF, *base[6:], 0),
        ("home PROP_OFF with sign bit", area, target, home, node, PROP_SHOWN, -0x7000, *base[6:], 0),
        ("home other flags set, PROP_OFF clear", area, target, home, node, PROP_SHOWN, -0x1001, *base[6:], 1),
        ("exact boundary distSq==2*sight", area, target, home, node, PROP_SHOWN, 0, 0,
         (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (6.0, 8.0, 0.0), 50.0, 1),
        ("just outside kind 0", area, target, home, node, PROP_SHOWN, 0, 0,
         (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (6.0, 8.0, 0.0), 49.999, 0),
        ("just outside kind 1", area, target, home, node, PROP_SHOWN, 0, 1,
         (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (6.0, 8.0, 0.0), 49.999, 0),
        ("just outside kind 6", area, target, home, node, PROP_SHOWN, 0, 6,
         (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (6.0, 8.0, 0.0), 49.999, 0),
        ("inside 2x but outside 1x sight", area, target, home, node, PROP_SHOWN, 0, 0,
         (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (6.0, 8.0, 0.0), 60.0, 1),
        ("3D negative deltas exact boundary", area, target, home, node, PROP_SHOWN, 0, 0,
         (0.0, 0.0, -1.0), (1.0, -2.0, 3.0), (-2.0, 2.0, -9.0), 84.5, 1),
        ("3D negative deltas just outside", area, target, home, node, PROP_SHOWN, 0, 0,
         (0.0, 0.0, -1.0), (1.0, -2.0, 3.0), (-2.0, 2.0, -9.0), 84.49, 0),
        ("negative sight rejects zero dist", area, target, home, node, PROP_SHOWN, 0, 1,
         (0.0, 1.0, 0.0), (1.0, 2.0, 3.0), (1.0, 2.0, 3.0), -0.5, 0),
        ("zero distance zero sight kind 1", area, target, home, node, PROP_SHOWN, 0, 1,
         (0.0, 1.0, 0.0), (4.0, 5.0, 6.0), (4.0, 5.0, 6.0), 0.0, 1),
        ("sideways facing 0.0f", area, target, home, node, PROP_SHOWN, 0, 0,
         (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (10.0, 0.0, 0.0), 100.0, 1),
        ("exact facing -0.2f along X", area, target, home, node, PROP_SHOWN, 0, 0,
         (-0.2, 0.0, 0.0), (0.0, 0.0, 0.0), (10.0, 0.0, 0.0), 100.0, 1),
        ("just below facing -0.2f along X", area, target, home, node, PROP_SHOWN, 0, 0,
         (-0.2001, 0.0, 0.0), (0.0, 0.0, 0.0), (10.0, 0.0, 0.0), 100.0, 0),
        ("exact facing -0.2f along Z", area, target, home, node, PROP_SHOWN, 0, 2,
         (0.0, 0.0, 0.2), (0.0, 0.0, 0.0), (0.0, 0.0, -10.0), 100.0, 1),
        ("just below facing -0.2f along Z", area, target, home, node, PROP_SHOWN, 0, 2,
         (0.0, 0.0, 0.2001), (0.0, 0.0, 0.0), (0.0, 0.0, -10.0), 100.0, 0),
        ("diagonal facing -0.196", area, target, home, node, PROP_SHOWN, 0, 3,
         (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (5.0, -1.0, 0.0), 100.0, 1),
        ("diagonal facing -0.204", area, target, home, node, PROP_SHOWN, 0, 3,
         (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (4.8, -1.0, 0.0), 100.0, 0),
        ("3D mixed-sign dot below -0.2f", area, target, home, node, PROP_SHOWN, 0, 4,
         (0.6, -0.8, 0.0), (0.0, 0.0, 0.0), (-3.0, 4.0, 12.0), 100.0, 0),
        ("3D mixed-sign dot above -0.2f", area, target, home, node, PROP_SHOWN, 0, 4,
         (0.6, -0.8, 0.0), (0.0, 0.0, 0.0), (3.0, -4.0, 12.0), 100.0, 1),
    ]
    # All 16 4-bit kinds with high option bits set (including sign bit): only 1 and 6 bypass facing.
    for nibble in range(16):
        want = 1 if nibble in (1, 6) else 0
        opts = -0x10000 | (nibble << 4) | nibble
        cases.append((
            f"behind masked kind {nibble}", area, target, home, node, PROP_SHOWN, 0, opts,
            (0.0, 1.0, 0.0), (0.0, 0.0, 0.0), (0.0, -10.0, 0.0), 100.0, want,
        ))
    return tuple(cases)


def exercise(results, sections):
    tables = ((MIN_FACING_ADDR, 4),)
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "raypair", 20000, tables)
    mem = CallBuffers(vm)

    verify(MIN_FACING_ADDR, struct.pack(">f", -0.2))

    train_troop = mem.alloc(TRAIN_TROOP_SIZE, fill=0x5A)
    foot_troop = mem.alloc(FOOT_TROOP_SIZE, fill=0x5A)
    target = mem.alloc(ACTOR_SIZE, fill=0x5A)
    home = mem.alloc(PROP_SIZE, fill=0x5A)
    area = mem.alloc(AREA_SIZE, fill=0x5A)
    node = mem.alloc(NODE_SIZE, fill=0x5A)

    def check_frame(pc, actor, frame_size, gaps):
        frame = STACK - frame_size
        vm.mem_write(frame - RAM, b"\xA5" * frame_size)
        result = invoke(pc, actor)
        for start, end in gaps:
            verify(frame + start, b"\xA5" * (end - start))
        return result

    train_cases = _train_cases(area, target)
    for label, a_ptr, t_ptr, pos, tpos, sight, want in train_cases:
        mem.store(train_troop + 0x30, "3f", 0.0, 1.0, 0.0)
        mem.store(train_troop + 0x50, "3f", *pos)
        mem.store(train_troop + 0x84, "f", sight)
        mem.store(train_troop + 0x94, "I", t_ptr)
        mem.store(train_troop + 0x9C, "I", a_ptr)
        mem.store(target + 0x50, "3f", *tpos)
        got = check_frame(TRAIN_SIGHT, train_troop, 0xD8, [(0x18, 0xA8)])
        if got != want:
            raise ValueError(f"raypair 800AF074 {label}: got {got}, expected {want}")

    foot_cases = _foot_cases(area, target, home, node)
    for label, a_ptr, t_ptr, h_ptr, n_ptr, pflags, hflags, opts, fwd, pos, tpos, sight, want in foot_cases:
        mem.store(foot_troop + 0x30, "3f", *fwd)
        mem.store(foot_troop + 0x50, "3f", *pos)
        mem.store(foot_troop + 0x70, "I", h_ptr)
        mem.store(foot_troop + 0x74, "i", opts)
        mem.store(foot_troop + 0x88, "f", sight)
        mem.store(foot_troop + 0x9C, "I", t_ptr)
        mem.store(foot_troop + 0xA4, "I", a_ptr)
        mem.store(target + 0x50, "3f", *tpos)
        mem.store(home + 0x06, "h", hflags)
        mem.store(home + 0x68, "h", pflags)
        mem.store(home + 0x84, "I", n_ptr)
        got = check_frame(FOOT_SIGHT, foot_troop, 0xE0, [(0x18, 0x8C), (0x90, 0xB0)])
        if got != want:
            raise ValueError(f"raypair 800B1EE4 {label}: got {got}, expected {want}")

    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"raypair missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print(f"MIPS raypair passed ({len(ROUTINES)} compiled routines, {len(train_cases)} train and {len(foot_cases)} foot sight cases)")
