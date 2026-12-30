"""Exercise swoop-bike restart poses and track progress in the locally rebuilt ELF."""
import math
import struct

from unicorn import mips_const as reg
from linked import guarded_calls
from resources import GUARD, RAM

RACER_RIDES = 0
RACER_CRASHES = 4
RACER_GONE = 6

RACER_PLAYER = 1
RACER_LEADS = 2
RACER_ARRIVED = 4

POSE_SIZE = 24
RACER_SIZE = 0x148
AREA_SIZE = 0x10

STARTS = 0x800DDF10         # Pose D_800DDF10[10] in src/racer_state.c
START_COUNT = 10            # 9 restart poses + sentinel (position[2] < -100.0f)
START_INDEX = 0x800DE000    # short D_800DE000 in src/racer_state.c
AREA_PLACE = 0x800DE040     # unsigned char D_800DE040[97] in src/bike.c
AREA_COUNT = 97

REMEMBER_START = 0x80029200     # func_80029200 (src/bike.c)
NEXT_START = 0x80029570         # func_80029570 (src/bike.c)
TRACK_PROGRESS = 0x80029630     # func_80029630 (src/bike.c)
VEC2_DIST_SQ = 0x8000EF20       # vec2DistanceSquared (src/geometry.c)
POSE_MATRIX = 0x80010B54        # func_80010B54 (src/geometry.c)
ROTATE_MATRIX = 0x800108D8      # func_800108D8 (src/geometry.c)
SINCOS_DEG = 0x8000EA00         # sinCosDegrees (src/geometry.c)
COS_FLOAT = 0x800C00A0          # cosFloat (src/math/cosine.c)
SIN_FLOAT = 0x800C0210          # sinFloat (src/math/sine.c)
# Anchor routines referencing the remaining symbols in src/racer_state.c.
RACER_DATA = {0x8002A5FC, 0x8002B818, 0x80030FF0}

CODE_ROUTINES = {
    REMEMBER_START, NEXT_START, TRACK_PROGRESS,
    VEC2_DIST_SQ, POSE_MATRIX, ROTATE_MATRIX, SINCOS_DEG, COS_FLOAT, SIN_FLOAT,
}
ROUTINES = CODE_ROUTINES | RACER_DATA

RACER = 0x80201000
AREA = 0x80201400


def _f32(value):
    return struct.unpack(">f", struct.pack(">f", value))[0]


def _reference_pose_matrix(pose):
    px, py, pz, a, b, c = pose
    sa, ca = math.sin(math.radians(a)), math.cos(math.radians(a))
    sb, cb = math.sin(math.radians(b)), math.cos(math.radians(b))
    sc, cc = math.sin(math.radians(c)), math.cos(math.radians(c))
    # Compose the three row-vector rotations independently of the
    # expanded products in geometry.c. Translation lives in row 3.
    y = ((cc, 0, -sc), (0, 1, 0), (sc, 0, cc))
    x = ((1, 0, 0), (0, cb, sb), (0, -sb, cb))
    z = ((ca, sa, 0), (-sa, ca, 0), (0, 0, 1))

    def multiply(left, right):
        return [[sum(a * b for a, b in zip(row, col)) for col in zip(*right)] for row in left]

    rows = multiply(multiply(y, x), z)
    return tuple(v for row in rows for v in (*row, 0.0)) + (px, py, pz, 1.0)


def _check_matrix(actual, pose, label):
    want = _reference_pose_matrix(pose)
    for idx, (got, exp) in enumerate(zip(actual, want)):
        if not math.isclose(got, exp, abs_tol=1e-5):
            raise ValueError(f"{label}: matrix[{idx}]={got} != {exp}")
    # Row 3 and column 3 are copied directly without trig rounding.
    if actual[12:16] != (pose[0], pose[1], pose[2], 1.0) or (actual[3], actual[7], actual[11]) != (0.0, 0.0, 0.0):
        raise ValueError(f"{label}: bad affine entries {actual[12:16]} / {(actual[3], actual[7], actual[11])}")
    rows = (actual[0:3], actual[4:7], actual[8:11])
    for i in range(3):
        for j in range(3):
            dot = sum(rows[i][k] * rows[j][k] for k in range(3))
            if not math.isclose(dot, 1.0 if i == j else 0.0, abs_tol=1e-5):
                raise ValueError(f"{label}: non-orthonormal R[{i}].R[{j}]={dot}")
    det = (rows[0][0] * (rows[1][1] * rows[2][2] - rows[1][2] * rows[2][1])
           - rows[0][1] * (rows[1][0] * rows[2][2] - rows[1][2] * rows[2][0])
           + rows[0][2] * (rows[1][0] * rows[2][1] - rows[1][1] * rows[2][0]))
    if not math.isclose(det, 1.0, abs_tol=1e-5):
        raise ValueError(f"{label}: rotation det={det} != 1")


def exercise(results, sections):
    tables = ((STARTS, START_COUNT * POSE_SIZE), (START_INDEX, 2), (AREA_PLACE, AREA_COUNT))
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "race calls", 50000, tables)

    def read_bytes(addr, size):
        return bytes(vm.mem_read(addr - RAM, size))

    def store(addr, fmt, *values):
        vm.mem_write(addr - RAM, struct.pack(">" + fmt, *values))

    def read_start_index():
        return struct.unpack(">h", read_bytes(START_INDEX, 2))[0]

    def read_f0():
        word = vm.reg_read(reg.UC_MIPS_REG_F0) & 0xFFFFFFFF
        return struct.unpack(">f", word.to_bytes(4, "big"))[0]

    # Inspect mapped tables directly from the loaded ELF and place guards.
    starts_orig = read_bytes(STARTS, START_COUNT * POSE_SIZE)
    area_orig = read_bytes(AREA_PLACE, AREA_COUNT)
    poses = [struct.unpack_from(">6f", starts_orig, i * POSE_SIZE) for i in range(START_COUNT)]
    valid_count = START_COUNT - 1
    if read_start_index() != 0:
        raise ValueError(f"initial D_800DE000={read_start_index()} != 0")
    for i in range(valid_count):
        if poses[i][2] <= -100.0:
            raise ValueError(f"restart pose {i} has sentinel height {poses[i][2]}")
    if poses[valid_count][2] >= -100.0:
        raise ValueError(f"sentinel pose {valid_count} height {poses[valid_count][2]} >= -100")
    for i in range(valid_count):
        for j in range(i + 1, valid_count):
            if math.hypot(poses[i][0] - poses[j][0], poses[i][1] - poses[j][1]) <= 100.0:
                raise ValueError(f"restart poses {i} and {j} capture disks overlap")

    area_table = list(area_orig)
    if area_table[0] != 0 or area_table[-1] != 96 or any(v > 96 for v in area_table):
        raise ValueError("unexpected area progress table endpoints or range")

    guards = (RACER - len(GUARD), RACER + RACER_SIZE, AREA - len(GUARD), AREA + AREA_SIZE)
    for addr in guards:
        vm.mem_write(addr - RAM, GUARD)
    vm.mem_write(RACER - RAM, b"\x5A" * RACER_SIZE)
    vm.mem_write(AREA - RAM, b"\x5A" * AREA_SIZE)

    def set_racer(pos, *, state=RACER_RIDES, flags=RACER_PLAYER, area_ptr=0):
        store(RACER + 0x50, "3f", *pos)
        store(RACER + 0xE0, "I", flags)
        store(RACER + 0xE4, "I", area_ptr)
        store(RACER + 0x11C, "i", state)

    # func_80029200: search near/exact/beyond 50-unit 2D threshold, Z-independence,
    #    sentinel exclusion, RACER_GONE early return, and player flag independence.
    for i in range(valid_count - 1, -1, -1):
        px, py, pz = poses[i][:3]
        set_racer((px + 30.0, py + 39.9, pz + 500.0), state=RACER_RIDES,
                  flags=RACER_PLAYER if i % 2 == 0 else RACER_LEADS)
        invoke(REMEMBER_START, RACER, writable=((START_INDEX, 2),))
        if read_start_index() != i:
            raise ValueError(f"func_80029200 near pose {i}: got D_800DE000={read_start_index()}")

    # Move D_800DE000 to 3 via near-radius offset (49.5^2 = 2450.25 < 2500.0) in RACER_CRASHES state.
    p3 = poses[3][:3]
    set_racer((p3[0] - 49.5, p3[1], p3[2] - 250.0), state=RACER_CRASHES, flags=RACER_PLAYER | RACER_ARRIVED)
    invoke(REMEMBER_START, RACER, writable=((START_INDEX, 2),))
    if read_start_index() != 3:
        raise ValueError(f"func_80029200 near pose 3 (CRASHES): got {read_start_index()}")

    # Exact threshold 30^2 + 40^2 == 2500.0, beyond threshold, far point, sentinel coords,
    # and RACER_GONE right on top of pose 4 must leave non-stack RAM unchanged.
    p5 = poses[5][:3]
    p4 = poses[4][:3]
    for label, pos, state, flags in (
        ("exact boundary dist^2==2500", (p5[0] + 30.0, p5[1] + 40.0, p5[2]), RACER_RIDES, RACER_PLAYER),
        ("beyond threshold dx=50.5", (p5[0] + 50.5, p5[1], p5[2]), RACER_RIDES, RACER_PLAYER),
        ("far outside all poses", (5000.0, 5000.0, 0.0), RACER_RIDES, 0),
        ("at sentinel pose[9]", poses[valid_count][:3], RACER_RIDES, RACER_PLAYER),
        ("RACER_GONE on pose 4", p4, RACER_GONE, RACER_PLAYER),
    ):
        set_racer(pos, state=state, flags=flags)
        invoke(REMEMBER_START, RACER, writable=())
        if read_start_index() != 3:
            raise ValueError(f"func_80029200 ({label}): changed D_800DE000 to {read_start_index()}")

    # func_80029570: full wrap cycle from 0 through 8, wrap past sentinel 9 to 0,
    #    bit-exact pose copy, real matrix build via func_80010B54, and preserved flags.
    set_racer(poses[0][:3], state=RACER_RIDES, flags=RACER_PLAYER | RACER_LEADS, area_ptr=AREA)
    invoke(REMEMBER_START, RACER, writable=((START_INDEX, 2),))
    if read_start_index() != 0:
        raise ValueError("failed to reset D_800DE000 to 0 via func_80029200")

    next_writes = ((START_INDEX, 2), (RACER + 0x08, POSE_SIZE), (RACER + 0x20, 64))
    expected_cycle = (*range(1, valid_count), 0, 1)
    for step, want_idx in enumerate(expected_cycle):
        invoke(NEXT_START, RACER, writable=next_writes)
        got_idx = read_start_index()
        if got_idx != want_idx:
            raise ValueError(f"func_80029570 step {step}: index {got_idx} != {want_idx}")
        want_pose_bytes = starts_orig[want_idx * POSE_SIZE:(want_idx + 1) * POSE_SIZE]
        verify(RACER + 0x08, want_pose_bytes)
        matrix = struct.unpack(">16f", read_bytes(RACER + 0x20, 64))
        _check_matrix(matrix, poses[want_idx], f"func_80029570 pose[{want_idx}]")

    # Round-trip: search finds last valid restart (8), then func_80029570 wraps 8 -> 0 past sentinel.
    set_racer(poses[valid_count - 1][:3], state=RACER_RIDES, flags=RACER_PLAYER, area_ptr=AREA)
    invoke(REMEMBER_START, RACER, writable=((START_INDEX, 2),))
    if read_start_index() != valid_count - 1:
        raise ValueError(f"round-trip search did not select last pose {valid_count - 1}")
    invoke(NEXT_START, RACER, writable=next_writes)
    if read_start_index() != 0:
        raise ValueError(f"round-trip wrap from {valid_count - 1} gave {read_start_index()} != 0")
    verify(RACER + 0x08, starts_orig[:POSE_SIZE])
    _check_matrix(struct.unpack(">16f", read_bytes(RACER + 0x20, 64)), poses[0], "round-trip pose[0]")

    # The race uses only yaw. Exercise the other two axes too, using a
    # separate pose in simulated RAM without altering the checked table.
    tilted = (12.0, -35.5, 2.0, 57.0, -28.0, 101.0)
    store(RACER + 8, "6f", *tilted)
    invoke(POSE_MATRIX, RACER + 0x20, RACER + 8, writable=((RACER + 0x20, 64),))
    _check_matrix(struct.unpack(">16f", read_bytes(RACER + 0x20, 64)), tilted, "tilted pose")

    # Check null area and all 97 area percentages without modifying RAM.
    for state, flags in ((RACER_RIDES, RACER_PLAYER), (RACER_GONE, 0), (RACER_CRASHES, RACER_LEADS)):
        set_racer(poses[0][:3], state=state, flags=flags, area_ptr=0)
        invoke(TRACK_PROGRESS, RACER, writable=())
        got = read_f0()
        if got != 0.0:
            raise ValueError(f"func_80029630(area=NULL, state={state}, flags={flags})={got} != 0.0")

    divisor = _f32(0.96)
    outputs = []
    set_racer(poses[0][:3], state=RACER_RIDES, flags=RACER_PLAYER, area_ptr=AREA)
    for area_id in range(AREA_COUNT):
        store(AREA, "i", area_id)
        invoke(TRACK_PROGRESS, RACER, writable=())
        got = read_f0()
        want = _f32(float(area_table[area_id]) / divisor)
        if not math.isclose(got, want, abs_tol=1e-6):
            raise ValueError(f"func_80029630(area={area_id}): got {got}, expected {want}")
        outputs.append(got)
    if outputs[0] != 0.0 or outputs[-1] != 100.0:
        raise ValueError(f"track progress endpoints ({outputs[0]}, {outputs[-1]}) != (0.0, 100.0)")

    # Check the order of areas, including equal positions on different paths.
    drops = [i for i in range(AREA_COUNT - 1) if outputs[i] > outputs[i + 1]]
    equals = [i for i in range(AREA_COUNT - 1) if outputs[i] == outputs[i + 1]]
    want_drops = [i for i in range(AREA_COUNT - 1) if area_table[i] > area_table[i + 1]]
    want_equals = [i for i in range(AREA_COUNT - 1) if area_table[i] == area_table[i + 1]]
    if drops != want_drops or len(drops) != 17 or equals != want_equals or not equals:
        raise ValueError(f"nonmonotone map mismatch: drops={len(drops)} equals={len(equals)}")

    # Player flags/state do not alter func_80029630 output for a non-null area.
    store(AREA, "i", drops[0])
    for state, flags in ((RACER_RIDES, 0), (RACER_GONE, RACER_PLAYER | RACER_ARRIVED)):
        set_racer(poses[0][:3], state=state, flags=flags, area_ptr=AREA)
        invoke(TRACK_PROGRESS, RACER, writable=())
        if read_f0() != outputs[drops[0]]:
            raise ValueError(f"func_80029630 depended on state/flags ({state}, {flags})")

    # Confirm every required routine executed and read-only tables/guards stayed intact.
    if executed != CODE_ROUTINES:
        missing = sorted(hex(a) for a in CODE_ROUTINES - executed)
        raise ValueError(f"race calls routines not exercised: {missing}")
    verify(STARTS, starts_orig)
    verify(AREA_PLACE, area_orig)
    for addr in guards:
        verify(addr, GUARD)
    print("MIPS race example passed for 9 restart poses, wraparound, rotation and all 97 track positions")
