"""Trace shot placement and the shared firing offset using synthetic fighters."""
import math
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

FIRE = 0x8009FD98
NODE_HIGH = 0x80011970
RANDOM = 0x800B9750
SPAWN_SHOT = 0x800324B0
SOUND_REQ = 0x800072C0
VEC3_NORM = 0x8000F1E0
VEC3_LEN = 0x8000F0A4
VEC3_SCALE = 0x8000F2C8
MAT4_COPY = 0x8000F380
MAT4_ROTATE = 0x800102E0
MAKE_ROT = 0x80010AF8
SET_ROT = 0x800108D8
SINCOS_DEG = 0x8000EA00
ASIN_DEG = 0x8000EA60
ATAN2_DEG = 0x8000EC80
SQRT_FLOAT = 0x800BE510
COS_FLOAT = 0x800C00A0
SIN_FLOAT = 0x800C0210

CODE = {
    FIRE, NODE_HIGH, RANDOM, SPAWN_SHOT, SOUND_REQ,
    VEC3_NORM, VEC3_LEN, VEC3_SCALE, MAT4_COPY, MAT4_ROTATE,
    MAKE_ROT, SET_ROT, SINCOS_DEG, ASIN_DEG, ATAN2_DEG,
    SQRT_FLOAT, COS_FLOAT, SIN_FLOAT,
}

# Verified linked .data and shared runtime state.
ROUTINES = CODE
SHOT_OFFSET = 0x800E3078
LAST_SHOT_TIME = 0x800E3240     # float D_800E3240 (initial 0.0f)
MISS_YAW = 0x800E3244           # unsigned char D_800E3244 (initial 0)
MISS_PITCH = 0x800E3248         # unsigned char D_800E3248 (initial 0)
SHOT_CURSOR = 0x800DE0E0        # short D_800DE0E0[6] (.data, initial -1)
SHOT_FIRST = 0x800DE0EC         # short D_800DE0EC[6] (.data, initial -1)
SHOT_END = 0x800DE0F8           # short D_800DE0F8[6] (.data, initial -1)
FRAME_DATA = 0x800E7F90         # first 13 bytes of src/frame_time.c .data
RNG_READY = 0x800E7F9C          # unsigned char D_800E7F9C (initial 0)
AREA_HEAD = 0x800D5AB0          # Area *D_800D5AB0 (0 = open space, nonzero = areas)
SOUND_VOLUME = 0x800D5B40       # float D_800D5B40 (0.0f makes func_800072C0 early-out)
DIFFICULTY = 0x80113DFA         # short D_80113100.difficulty
SHOT_ARRAY_PTR = 0x80114430     # Shot *D_80114430
FRAME_DT = 0x80190068           # double D_80190068
FRAME_TIME = 0x80190078         # double D_80190078
RNG_SEED = 0x80190084           # static int seed in func_800B9750

TIE_SIZE = 0x15C
SHOT_SIZE = 0xB8
NODE_SIZE = 0x48
TIE_TYPE_FIGHTER = 0x1
TIE_TYPE_STAR_VIPER = 0x2
TIE_TYPE_XWING = 0x4
TIE_TYPE_FALCON = 0x8
TIE_ALLY = 0x1000
TIE_NO_SHOTS = 0x8000
TIE_FLIES = 0
TIE_LEAVES = 2
SHOT_IN_USE = 0x10000
SHOT_NEW = 0x20000

PRE_OFFSET_GUARD = bytes.fromhex("A1A2A3A4B1B2B3B4")
POST_OFFSET_GUARD = bytes.fromhex("C1C2C3C4D1D2D3D4")

# A 90 degree turn around Y with a translation.
BASE_MAT = (
    0.0, 0.0, -1.0, 0.0,
    0.0, 1.0, 0.0, 0.0,
    1.0, 0.0, 0.0, 0.0,
    100.0, 200.0, 300.0, 1.0,
)


def _f32(value):
    return struct.unpack(">f", struct.pack(">f", value))[0]


def _lcg_next(state):
    state = (state * 1103515245 + 12345) & 0xFFFFFFFF
    mag = state if state < 0x80000000 else (0x100000000 - state)
    return state, _f32(_f32(mag) / 2147483648.0)


def _lcg_range(state, low, high):
    state, u = _lcg_next(state)
    return state, _f32(_f32(u * _f32(high - low)) + _f32(low))


def _rot_y90(vec):
    return (vec[2], vec[1], -vec[0])


def _near3(got, want, tol=1e-4):
    return all(abs(a - b) <= tol for a, b in zip(got, want))


def exercise(results, sections):
    tables = ((SHOT_OFFSET, 12), (LAST_SHOT_TIME, 12), (SHOT_CURSOR, 36), (FRAME_DATA, 13))
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "fighter shots", 80000, tables)
    mem = CallBuffers(vm)

    def expect(address, fmt, *values):
        verify(address, struct.pack(">" + fmt, *values))

    expect(LAST_SHOT_TIME, "f", 0.0)
    expect(MISS_YAW, "B", 0)
    expect(MISS_PITCH, "B", 0)
    verify(MISS_YAW + 1, b"\x00\x00\x00")
    verify(MISS_PITCH + 1, b"\x00\x00\x00")
    expect(SHOT_CURSOR, "18h", *([-1] * 18))
    expect(RNG_READY, "B", 0)

    # Check the value linked from C before the first shot can modify it.
    vm.mem_write(SHOT_OFFSET - 8 - RAM, PRE_OFFSET_GUARD)
    expect(SHOT_OFFSET, "3f", 0.0, 0.0, -1.0)
    vm.mem_write(SHOT_OFFSET + 12 - RAM, POST_OFFSET_GUARD)

    # Seed the generator to avoid a hardware counter read.
    mem.store(RNG_READY, "B", 1)
    # Zero volume makes compiled func_800072C0 early-out without sound queue writes.
    mem.store(SOUND_VOLUME, "f", 0.0)
    mem.store(DIFFICULTY, "h", 2)
    mem.store(FRAME_DT, "d", 0.05)
    mem.store(FRAME_TIME, "d", 1.0)

    # Give each kind four slots and guard the storage at each end.
    shots_buf = mem.alloc(10 * SHOT_SIZE, fill=0x55)
    shots = shots_buf + SHOT_SIZE
    mem.store(SHOT_ARRAY_PTR, "I", shots)
    mem.store(SHOT_CURSOR, "6h", 0, 4, -1, -1, -1, -1)
    mem.store(SHOT_FIRST, "6h", 0, 4, -1, -1, -1, -1)
    mem.store(SHOT_END, "6h", 4, 8, -1, -1, -1, -1)
    ring_pos = [0, 4]

    tie = mem.alloc(TIE_SIZE)
    target = mem.alloc(64)
    node = mem.alloc(NODE_SIZE)
    mem.store(tie + 0x04, "h", 3)
    mem.store(tie + 0x20, "16f", *BASE_MAT)
    mem.store(tie + 0x94, "I", node)
    mem.store(tie + 0xAC, "I", target)
    mem.store(target, "16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100.0, 300.0, 300.0, 1.0)

    def set_tie(flags, shot_time=0.0, state=TIE_FLIES, area=0, node_flags=0, seed=None):
        mem.store(tie + 0x70, "I", flags)
        mem.store(tie + 0xB0, "f", shot_time)
        mem.store(tie + 0xA8, "h", state)
        mem.store(AREA_HEAD, "I", area)
        mem.store(node + 0x02, "H", node_flags)
        if seed is not None:
            mem.store(RNG_SEED, "I", seed)

    cooldown = ((tie + 0xB0, 4),)
    spread = ((MISS_YAW, 1), (MISS_PITCH, 1))
    timed = ((LAST_SHOT_TIME, 4),)

    def random_delay():
        return ((tie + 0xB0, 4), (RNG_SEED, 4))

    def fire(kind, extra=()):
        slot = ring_pos[kind]
        shot = shots + slot * SHOT_SIZE
        ring_pos[kind] = 4 * kind + (slot + 1) % 4
        cursor = SHOT_CURSOR + 2 * kind
        call(FIRE, tie, 0, 0, writable=random_delay() + extra + ((cursor, 2), (shot, SHOT_SIZE)))
        expect(cursor, "h", ring_pos[kind])
        return shot

    def check_shot(shot_addr, kind, origin, direction, duration, strength, label):
        got_pos = mem.load(shot_addr + 0x50, "3f")
        if not _near3(got_pos, origin):
            raise ValueError(f"{label}: shot pos {got_pos}, expected {origin}")
        expect(shot_addr + 0x60, "II4f", kind | SHOT_IN_USE | SHOT_NEW, tie, duration, strength, 100.0, 1300.0)
        got_ray_pos = mem.load(shot_addr + 0x94, "3f")
        got_ray_dir = mem.load(shot_addr + 0xA0, "3f")
        if not _near3(got_ray_pos, origin) or not _near3(got_ray_dir, direction):
            raise ValueError(f"{label}: ray ({got_ray_pos}, {got_ray_dir}), expected ({origin}, {direction})")
        expect(shot_addr + 0xAC, "fI", 100.0, 0)

    # Disabled shots and group 8 must leave the entire fixture untouched.
    for delay in (0.5, 0.0):
        set_tie(TIE_NO_SHOTS | TIE_TYPE_XWING, shot_time=delay, area=1, node_flags=0x100, seed=1)
        call(FIRE, tie, 0, 0)
    for flags, area in ((TIE_TYPE_FALCON, 0), (TIE_TYPE_FALCON, 1), (TIE_TYPE_XWING | TIE_TYPE_FALCON, 1)):
        set_tie(flags, area=area, seed=1)
        call(FIRE, tie, 0, 0)

    set_tie(0, shot_time=0.5, seed=7)
    call(FIRE, tie, 0, 0, writable=cooldown)
    expect(tie + 0xB0, "f", 0.45)

    # The node test and the first draw with seed 2 suppress forward firing.
    forward = (0, 1, 0)
    for flags, area, node_flags, seed, strength in (
        (0, 0, 0, 1, 3), (TIE_ALLY, 1, 0, 1, 1), (TIE_TYPE_XWING, 1, 0x100, 2, 3)
    ):
        set_tie(flags, area=area, node_flags=node_flags, seed=seed)
        shot = fire(1)
        if node_flags:
            seed, draw = _lcg_next(seed)
            if draw <= 0.75:
                raise ValueError("the node case needs a draw above 0.75")
        seed, delay = _lcg_range(seed, 0.1, 0.6)
        expect(tie + 0xB0, "f", delay)
        expect(RNG_SEED, "I", seed)
        check_shot(shot, 1, (99, 200, 300), forward, 1 if area else 5, strength, "initial offset")

    def move_muzzle(seed, flags, offset, node_flags=0):
        set_tie(flags, area=1, node_flags=node_flags, seed=seed)
        shot = fire(0, ((SHOT_OFFSET, 12),))
        if node_flags:
            seed, draw = _lcg_next(seed)
            if draw > 0.75:
                raise ValueError("the node case needs a draw at or below 0.75")
        _, delay = _lcg_range(seed, 0.1, 0.6)
        expect(tie + 0xB0, "f", delay)
        expect(SHOT_OFFSET, "3f", *offset)
        position = tuple(p + d for p, d in zip(BASE_MAT[12:15], _rot_y90(offset)))
        check_shot(shot, 0, position, forward, 1, 3, "X-wing")
        return position

    first = move_muzzle(1, TIE_TYPE_XWING, (-12, 10, 5.6))
    # A different fighter reuses the offset relative to its own position.
    original = tie
    tie = mem.alloc(TIE_SIZE)
    vm.mem_write(tie - RAM, mem.read(original, TIE_SIZE))
    mem.store(tie + 0x04, "h", 7)
    mem.store(tie + 0x50, "f", BASE_MAT[12] + 64)
    set_tie(0, seed=1)
    check_shot(fire(1), 1, (first[0] + 64, *first[1:]), forward, 5, 3, "retained offset")
    tie = original
    offset = (12, 10, -5.6)
    second = move_muzzle(4, TIE_TYPE_XWING | TIE_TYPE_STAR_VIPER, offset)

    # Exact 0.2s elapsed (0.2 - 0.0 == 0.2) must not refresh the miss bytes.
    mem.store(FRAME_TIME, "d", 0.2)
    set_tie(TIE_TYPE_STAR_VIPER | TIE_TYPE_FALCON, seed=4)
    call(FIRE, tie, 0, 0, writable=random_delay())
    expect(MISS_YAW, "B", 0)
    expect(MISS_PITCH, "B", 0)
    mem.store(FRAME_TIME, "d", 1.0)

    # Aim at a target straight ahead with a fresh error on both axes.
    seed, delay = _lcg_range(34, 0.1, 0.6)
    seed, yaw = _lcg_range(seed, -9, 9)
    seed, pitch = _lcg_range(seed, -9, 9)
    set_tie(TIE_TYPE_FIGHTER, seed=34)
    shot = fire(1, spread + timed)
    expect(tie + 0xB0, "f", delay)
    expect(MISS_YAW, "B", int(yaw))
    expect(MISS_PITCH, "B", int(pitch))
    expect(LAST_SHOT_TIME, "f", 1.0)
    ya, pa = math.radians(int(yaw)), math.radians(int(pitch))
    sy, cy, sp, cp = math.sin(ya), math.cos(ya), math.sin(pa), math.cos(pa)
    direction = (-sy * cp, cy * cp, sp)
    x, y, z = offset
    aim = (100 + x*cy - y*sy*cp + z*sy*sp,
           200 + x*sy + y*cy*cp - z*cy*sp,
           300 + y*sp + z*cp)
    check_shot(shot, 1, aim, direction, 5, 11.5, "aimed shot")

    # A target behind a departing fighter cannot steer the shot on the forward path.
    mem.store(FRAME_TIME, "d", 1.1)
    mem.store(target + 0x30, "3f", 100, 100, 300)
    set_tie(TIE_TYPE_STAR_VIPER, state=TIE_LEAVES, area=1, seed=265)
    shot = fire(1, timed)
    expect(tie + 0xB0, "f", 0.1)
    expect(tie + 0x20, "16f", *BASE_MAT)
    expect(LAST_SHOT_TIME, "f", 1.1)
    check_shot(shot, 1, second, forward, 1, 17.5, "forward shot")

    # Group 8 blocks the shot after the error calculation. A negative yaw wraps to a byte.
    mem.store(FRAME_TIME, "d", 2.0)
    mem.store(target + 0x30, "3f", 100, 300, 300)
    set_tie(TIE_TYPE_STAR_VIPER | TIE_TYPE_FALCON, seed=4)
    call(FIRE, tie, 0, 0, writable=random_delay() + spread)
    expect(tie + 0xB0, "f", 0.1)
    expect(MISS_YAW, "B", 255)
    expect(MISS_PITCH, "B", 1)
    expect(LAST_SHOT_TIME, "f", 1.1)

    mem.store(FRAME_TIME, "d", 2.1)
    set_tie(TIE_TYPE_STAR_VIPER | TIE_TYPE_FIGHTER, state=TIE_LEAVES, seed=265)
    call(FIRE, tie, 0, 0, writable=random_delay() + spread)
    set_tie(TIE_TYPE_STAR_VIPER | TIE_TYPE_FIGHTER, state=TIE_FLIES, seed=265)
    shot = fire(1, spread + timed)
    expect(LAST_SHOT_TIME, "f", 2.1)
    expect(shot + 0x6C, "f", 17.5)

    # Cover the other two (+/-12, 10, +/-5.6) quadrants and keep forward firing
    # active when node_flags is set but RANDOM() <= 0.75.
    move_muzzle(1, TIE_TYPE_XWING, (12, 10, 5.6), node_flags=0x100)
    neg_both = move_muzzle(4, TIE_TYPE_XWING, (-12, 10, -5.6), node_flags=0x100)
    set_tie(0, seed=1)
    check_shot(fire(1), 1, neg_both, forward, 5, 3, "retained neg-both")

    # Exercise Easy/Hard facing cones, Group 2 long cooldowns, and unsigned wrap.
    mem.store(DIFFICULTY, "h", 1)
    mem.store(FRAME_TIME, "d", 2.5)
    a17 = math.radians(17)
    mem.store(target + 0x30, "3f", 100 + 100 * math.sin(a17), 200 + 100 * math.cos(a17), 300)
    set_tie(TIE_TYPE_FIGHTER, seed=38)
    call(FIRE, tie, 0, 0, writable=random_delay() + spread)
    expect(LAST_SHOT_TIME, "f", 2.1)
    a25 = math.radians(25)
    mem.store(target + 0x30, "3f", 100 + 100 * math.sin(a25), 200 + 100 * math.cos(a25), 300)
    set_tie(TIE_TYPE_STAR_VIPER, seed=38)
    shot = fire(1, spread + timed)
    expect(tie + 0xB0, "f", 1.0)
    expect(shot + 0x6C, "f", 10.0)
    expect(LAST_SHOT_TIME, "f", 2.5)
    mem.store(DIFFICULTY, "h", 3)
    mem.store(FRAME_TIME, "d", 3.0)
    set_tie(TIE_TYPE_FIGHTER, seed=38)
    shot = fire(1, spread + timed)
    expect(shot + 0x6C, "f", 18.0)
    expect(LAST_SHOT_TIME, "f", 3.0)
    a48 = math.radians(48)
    mem.store(target + 0x30, "3f", 100 + 100 * math.sin(a48), 200 + 100 * math.cos(a48), 300)
    mem.store(FRAME_TIME, "d", 3.5)
    set_tie(TIE_TYPE_STAR_VIPER, seed=2)
    call(FIRE, tie, 0, 0, writable=random_delay() + spread)
    expect(tie + 0xB0, "f", _f32(2 * _f32(-0.3) + 1.0))
    expect(LAST_SHOT_TIME, "f", 3.0)
    mem.store(target + 0x30, "3f", 100, 300, 300)
    mem.store(FRAME_TIME, "d", 4.0)
    set_tie(TIE_TYPE_FIGHTER, seed=32)
    call(FIRE, tie, 0, 0, writable=random_delay() + spread)
    expect(MISS_YAW, "B", 255)
    expect(LAST_SHOT_TIME, "f", 3.0)

    verify(MISS_YAW + 1, b"\x00\x00\x00")
    verify(MISS_PITCH + 1, b"\x00\x00\x00")
    verify(SHOT_OFFSET - 8, PRE_OFFSET_GUARD)
    verify(SHOT_OFFSET + 12, POST_OFFSET_GUARD)
    verify(shots_buf, b"\x55" * SHOT_SIZE)
    verify(shots + 8 * SHOT_SIZE, b"\x55" * SHOT_SIZE)
    expect(SOUND_VOLUME, "f", 0.0)
    mem.check_guards(verify)
    if executed != CODE:
        raise ValueError(f"fighter shots missed {sorted(hex(a) for a in CODE - executed)}")
    print("MIPS fighter shots passed offset retention, group flags, aiming and cooldown")
