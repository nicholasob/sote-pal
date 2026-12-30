"""Exercise channel node updates and clip list traversal in the locally rebuilt ELF."""
import math
import struct

from linked import guarded_calls
from resources import GUARD, RAM

CLIP_LOOP = 0
CLIP_STOP = 1

CHANNEL_ANGLES = 1
CHANNEL_OFFSETS = 2
CHANNEL_ONE_MATRIX = 8
CHANNEL_NO_BLEND = 0x10
CHANNEL_EVEN = 0x20

NODE_TRANSFORM_CHANGED = 3

CLIP_STEP = 0x800D4048          # float D_800D4048 = 0.0f in src/motion.c
ANGLE_ORDER = 0x800D404C        # short D_800D404C[3] = { 2, 0, 1 } in src/motion.c

INTERP_CURVE = 0x80017BA0       # func_80017BA0 (src/motion.c)
ADVANCE_CLIP = 0x80017CAC       # func_80017CAC (src/motion.c)
SAMPLE_CHANNEL = 0x80017DE4     # func_80017DE4 (src/motion.c)
BLEND_CLIPS = 0x80018088        # func_80018088 (src/motion.c)
UPDATE_CLIP = 0x80018378        # func_80018378 (src/motion.c)
UPDATE_CHANNEL = 0x800183E8     # func_800183E8 (src/motion.c)
MAT4_COPY = 0x8000F380          # mat4Copy (src/geometry.c)
MAT4_PRE_MUL = 0x8000F8D4       # mat4PreMultiply (src/geometry.c)
ROTATE_3X3 = 0x800108D8         # func_800108D8 (src/geometry.c)
ROTATE_MAT4 = 0x80010AF8        # func_80010AF8 (src/geometry.c)
SINCOS_DEG = 0x8000EA00         # sinCosDegrees (src/geometry.c)
COS_FLOAT = 0x800C00A0          # cosFloat (src/math/cosine.c)
SIN_FLOAT = 0x800C0210          # sinFloat (src/math/sine.c)
WRITE_NODE_MAT = 0x80011378     # func_80011378 (src/geometry.c)

ROUTINES = {
    INTERP_CURVE, ADVANCE_CLIP, SAMPLE_CHANNEL, BLEND_CLIPS, UPDATE_CLIP, UPDATE_CHANNEL,
    MAT4_COPY, MAT4_PRE_MUL, ROTATE_3X3, ROTATE_MAT4,
    SINCOS_DEG, COS_FLOAT, SIN_FLOAT, WRITE_NODE_MAT,
}

NODE_SIZE = 0x44
CHANNEL_INFO_SIZE = 0x78
CHANNEL_SIZE = 0x28
CLIP_INFO_SIZE = 0x1C
CLIP_SIZE = 0x1C

ARENA = 0x80201000


def _f32_bits(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def _f32(value):
    return struct.unpack(">f", struct.pack(">f", value))[0]


def _rot_x(deg):
    s, c = math.sin(math.radians(deg)), math.cos(math.radians(deg))
    return (
        (1.0, 0.0, 0.0, 0.0),
        (0.0, c, s, 0.0),
        (0.0, -s, c, 0.0),
        (0.0, 0.0, 0.0, 1.0),
    )


def _rot_y(deg):
    s, c = math.sin(math.radians(deg)), math.cos(math.radians(deg))
    return (
        (c, 0.0, -s, 0.0),
        (0.0, 1.0, 0.0, 0.0),
        (s, 0.0, c, 0.0),
        (0.0, 0.0, 0.0, 1.0),
    )


def _rot_z(deg):
    s, c = math.sin(math.radians(deg)), math.cos(math.radians(deg))
    return (
        (c, s, 0.0, 0.0),
        (-s, c, 0.0, 0.0),
        (0.0, 0.0, 1.0, 0.0),
        (0.0, 0.0, 0.0, 1.0),
    )


def _mat4_mul(left, right):
    return tuple(
        tuple(sum(left[r][k] * right[k][c] for k in range(4)) for c in range(4))
        for r in range(4)
    )


def _nonidentity_matrix(angles_deg, diag_scale, translation):
    """Build a nonidentity 4x4 affine row matrix with rotation, nonuniform scale and translation."""
    a, b, c = angles_deg
    rot = _mat4_mul(_mat4_mul(_rot_y(c), _rot_x(b)), _rot_z(a))
    sx, sy, sz = diag_scale
    scale_m = (
        (sx, 0.0, 0.0, 0.0),
        (0.0, sy, 0.0, 0.0),
        (0.0, 0.0, sz, 0.0),
        (0.0, 0.0, 0.0, 1.0),
    )
    linear = _mat4_mul(rot, scale_m)
    tx, ty, tz = translation
    rows = (
        (*linear[0][:3], 0.0),
        (*linear[1][:3], 0.0),
        (*linear[2][:3], 0.0),
        (tx, ty, tz, 1.0),
    )
    return tuple(tuple(_f32(v) for v in row) for row in rows)


def _reference_channel_matrix(base_mat, offset, scale, angles, *, one_matrix,
                              angle_order=(2, 0, 1), premultiply=True):
    """Independent row-matrix reference for func_800183E8 returning the 4x3 node transform."""
    mat = [list(row) for row in base_mat]
    for i in range(3):
        mat[3][i] += offset[i] * scale
    mat = tuple(tuple(row) for row in mat)

    def apply_rot(current, rot):
        return _mat4_mul(rot, current) if premultiply else _mat4_mul(current, rot)

    if one_matrix:
        # func_80010AF8(angles[0], angles[1], angles[2]) = R_y(c) * R_x(b) * R_z(a).
        rot = _mat4_mul(_mat4_mul(_rot_y(angles[2]), _rot_x(angles[1])), _rot_z(angles[0]))
        mat = apply_rot(mat, rot)
    else:
        # Separate one-axis pre-multiplications indexed by D_800D404C:
        # [0] -> Z rotation, [2] -> Y rotation, [1] -> X rotation.
        idx_z, idx_x, idx_y = angle_order
        if angles[idx_z] != 0.0:
            mat = apply_rot(mat, _rot_z(angles[idx_z]))
        if angles[idx_y] != 0.0:
            mat = apply_rot(mat, _rot_y(angles[idx_y]))
        if angles[idx_x] != 0.0:
            mat = apply_rot(mat, _rot_x(angles[idx_x]))
    return tuple(v for row in mat for v in row[:3])


def exercise(results, sections):
    tables = ((CLIP_STEP, 4), (ANGLE_ORDER, 6))
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "channel calls", 80000, tables)

    def read_bytes(addr, size):
        return bytes(vm.mem_read(addr - RAM, size))

    def store(addr, fmt, *values):
        vm.mem_write(addr - RAM, struct.pack(">" + fmt, *values))

    def load(addr, fmt):
        return struct.unpack(">" + fmt, read_bytes(addr, struct.calcsize(">" + fmt)))

    # The two level words immediately precede the animation step.
    if load(CLIP_STEP - 8, "2I") != (0, 0):
        raise ValueError("level parameters have the wrong initial values")
    step_init, = load(CLIP_STEP, "f")
    order_bytes = read_bytes(ANGLE_ORDER, 6)
    order_init = struct.unpack(">3h", order_bytes)
    if step_init != 0.0:
        raise ValueError(f"initial D_800D4048={step_init} != 0.0")
    if order_init != (2, 0, 1):
        raise ValueError(f"initial D_800D404C={order_init} != (2, 0, 1)")

    # Guarded synthetic arena allocator inside simulated RAM.
    cursor = ARENA
    guards = []

    def alloc(size):
        nonlocal cursor
        vm.mem_write(cursor - RAM, GUARD)
        guards.append(cursor)
        addr = cursor + len(GUARD)
        aligned = (size + 3) & ~3
        vm.mem_write(addr - RAM, b"\x5A" * aligned)
        cursor = addr + aligned
        vm.mem_write(cursor - RAM, GUARD)
        guards.append(cursor)
        cursor += len(GUARD)
        return addr

    def make_node(flags, *, kind=0x3064, unk4=0x11223344, unk8=0x55667788, count=7, list_ptr=0x8020F000):
        addr = alloc(NODE_SIZE)
        store(addr, "HHIIiI12f", kind, flags, unk4, unk8, count, list_ptr, *([999.0] * 12))
        return addr

    def make_channel_info(flags, base_mat, *, key_step=None, key_times=0,
                          angles_ptrs=(0, 0, 0), fixed_angles=(0.0, 0.0, 0.0),
                          offsets_ptrs=(0, 0, 0), fixed_offset=(0.0, 0.0, 0.0)):
        addr = alloc(CHANNEL_INFO_SIZE)
        flat = [v for row in base_mat for v in row]
        if key_step is not None:
            key_word = _f32_bits(key_step)
        else:
            key_word = key_times
        store(addr, "BB2x16fI3I3f3I3f", 0x3C, flags, *flat, key_word,
              *angles_ptrs, *fixed_angles, *offsets_ptrs, *fixed_offset)
        return addr

    def make_channel(info_ptr, node_ptr, *, frame=0, next_ptr=0,
                     angles=(0.0, 0.0, 0.0), offset=(0.0, 0.0, 0.0)):
        addr = alloc(CHANNEL_SIZE)
        store(addr, "IiII3f3f", info_ptr, frame, node_ptr, next_ptr, *angles, *offset)
        return addr

    def make_floats(*values):
        addr = alloc(4 * len(values))
        store(addr, f"{len(values)}f", *values)
        return addr

    def check_node(node_addr, want_transform, want_flags, label, *, want_translation=None):
        got_flags, = load(node_addr + 2, "H")
        if got_flags != want_flags:
            raise ValueError(f"{label}: node flags 0x{got_flags:04X} != 0x{want_flags:04X}")
        actual = load(node_addr + 0x14, "12f")
        for idx, (got, exp) in enumerate(zip(actual, want_transform)):
            if not math.isclose(got, exp, abs_tol=1e-4):
                raise ValueError(f"{label}: transform[{idx}]={got} != {exp}")
        if want_translation is not None:
            for i, (got, exp) in enumerate(zip(actual[9:12], want_translation)):
                if not math.isclose(got, exp, abs_tol=1e-5):
                    raise ValueError(f"{label}: translation[{i}]={got} != {exp}")

    base_a = _nonidentity_matrix((33.0, -18.0, 25.0), (1.25, 0.75, 1.5), (10.5, -22.25, 4.75))
    base_b = _nonidentity_matrix((-42.0, 27.0, -15.0), (0.5, 1.75, 0.875), (-8.0, 14.5, -3.25))

    node_direct = make_node(0x55A0)
    node_writes = ((node_direct + 2, 2), (node_direct + 0x14, 48))

    # 2. Direct func_800183E8: combined rotation (CHANNEL_ONE_MATRIX) on nonidentity matrix
    #    with nonzero offset and scale. Translation stays unrotated under pre-multiplication.
    info_one = make_channel_info(CHANNEL_ONE_MATRIX, base_a)
    angles_3 = (37.0, -53.0, 29.0)
    offset_1 = (4.0, -6.0, 2.5)
    scale_1 = 2.5
    ch_one = make_channel(info_one, node_direct, angles=angles_3, offset=offset_1)
    invoke(UPDATE_CHANNEL, ch_one, _f32_bits(scale_1), writable=node_writes)
    want_one = _reference_channel_matrix(base_a, offset_1, scale_1, angles_3, one_matrix=True)
    want_trans_1 = tuple(base_a[3][i] + offset_1[i] * scale_1 for i in range(3))
    check_node(node_direct, want_one, 0x55A0 | NODE_TRANSFORM_CHANGED,
               "func_800183E8 combined", want_translation=want_trans_1)

    # Check that the input distinguishes pre- and post-multiplication.
    wrong_post = _reference_channel_matrix(base_a, offset_1, scale_1, angles_3,
                                           one_matrix=True, premultiply=False)
    if all(math.isclose(a, b, abs_tol=1e-2) for a, b in zip(want_one, wrong_post)):
        raise ValueError("test case fails to distinguish pre- vs post-multiplication")

    # 3. Direct func_800183E8: separate one-axis rotations driven by D_800D404C = {2, 0, 1}.
    #    Test all three axes nonzero, each individual axis alone, and all-zero skip path.
    info_sep = make_channel_info(0, base_a)
    ch_sep = make_channel(info_sep, node_direct)
    sep_cases = (
        ("all 3 axes", angles_3, (-3.0, 5.5, 8.0), 0.5, 0x4400),
        ("x-axis only", (41.0, 0.0, 0.0), (1.0, 2.0, -3.0), 1.25, 0x1230),
        ("y-axis only", (0.0, -62.0, 0.0), (-2.0, 0.5, 4.0), 0.75, 0x1231),
        ("z-axis only", (0.0, 0.0, 115.0), (3.5, -1.5, 0.25), 2.0, 0x1232),
        ("zero angles", (0.0, 0.0, 0.0), (2.0, -4.0, 6.0), -1.5, 0x8004),
    )
    for label, ang, off, sc, init_flags in sep_cases:
        store(node_direct + 2, "H", init_flags)
        store(ch_sep + 0x10, "3f3f", *ang, *off)
        invoke(UPDATE_CHANNEL, ch_sep, _f32_bits(sc), writable=node_writes)
        want = _reference_channel_matrix(base_a, off, sc, ang, one_matrix=False)
        want_t = tuple(base_a[3][i] + off[i] * sc for i in range(3))
        check_node(node_direct, want, init_flags | NODE_TRANSFORM_CHANGED,
                   f"func_800183E8 {label}", want_translation=want_t)

    # The chosen angles distinguish the table order from a sequential order.
    want_sep_all = _reference_channel_matrix(base_a, (-3.0, 5.5, 8.0), 0.5, angles_3, one_matrix=False)
    wrong_order = _reference_channel_matrix(base_a, (-3.0, 5.5, 8.0), 0.5, angles_3,
                                            one_matrix=False, angle_order=(0, 1, 2))
    if all(math.isclose(a, b, abs_tol=1e-2) for a, b in zip(want_sep_all, wrong_order)):
        raise ValueError("test case fails to distinguish angle order")

    # 4. Null node: both combined and separate rotation paths perform zero non-stack writes.
    ch_null_one = make_channel(info_one, 0, angles=angles_3, offset=offset_1)
    ch_null_sep = make_channel(info_sep, 0, angles=angles_3, offset=(-3.0, 5.5, 8.0))
    invoke(UPDATE_CHANNEL, ch_null_one, _f32_bits(2.0), writable=())
    invoke(UPDATE_CHANNEL, ch_null_sep, _f32_bits(2.0), writable=())

    # 5. Channel list traversal via func_80018378: empty list first, then 3-node list.
    clip_info = alloc(CLIP_INFO_SIZE)
    store(clip_info, "Iifffihh", 0x74657374, 0, 1.0, 1.0, 5.0, 3, CLIP_STOP, CLIP_LOOP)
    clip = alloc(CLIP_SIZE)
    store(clip, "IfffIII", clip_info, 1.0, 2.0, 1.0, 0, 0, 0)

    store(CLIP_STEP, "f", 0.5)
    invoke(UPDATE_CLIP, clip, _f32_bits(1.5), writable=((clip + 4, 4),))
    if load(clip + 4, "f")[0] != 2.0:
        raise ValueError(f"empty clip advance gave time={load(clip + 4, 'f')[0]} != 2.0")

    # Build 3-channel list: ch0 (keyed curves + shortest-arc wrap, D_800D404C path) ->
    # ch1 (CHANNEL_EVEN + CHANNEL_ONE_MATRIX fixed values) -> ch2 (mixed curve/fixed, NULL node).
    times_ptr = make_floats(1.0, 3.0, 5.0)
    ang0_x = make_floats(170.0, -170.0, -150.0)   # wraps +170 -> -170 across +-180
    ang0_y = make_floats(-170.0, 170.0, 130.0)    # wraps -170 -> +170 across +-180
    ang0_z = make_floats(20.0, 60.0, 100.0)
    off0_x = make_floats(2.0, 6.0, 10.0)
    off0_y = make_floats(-4.0, 0.0, 4.0)
    off0_z = make_floats(1.0, 5.0, 9.0)
    ang2_y = make_floats(10.0, 30.0, 50.0)

    node_0 = make_node(0x4400)
    node_1 = make_node(0x2204)

    info_0 = make_channel_info(
        CHANNEL_ANGLES | CHANNEL_OFFSETS, base_a,
        key_times=times_ptr,
        angles_ptrs=(ang0_x, ang0_y, ang0_z),
        offsets_ptrs=(off0_x, off0_y, off0_z),
    )
    info_1 = make_channel_info(
        CHANNEL_EVEN | CHANNEL_ONE_MATRIX, base_b,
        key_step=2.0,
        fixed_angles=(25.0, -40.0, 55.0),
        fixed_offset=(1.5, -2.5, 3.5),
    )
    info_2 = make_channel_info(
        CHANNEL_EVEN | CHANNEL_ANGLES, base_a,
        key_step=2.0,
        angles_ptrs=(0, ang2_y, 0),
        fixed_angles=(12.0, 0.0, -18.0),
        fixed_offset=(0.5, 1.0, -0.5),
    )

    ch_2 = make_channel(info_2, 0, frame=77, next_ptr=0)
    ch_1 = make_channel(info_1, node_1, frame=55, next_ptr=ch_2)
    ch_0 = make_channel(info_0, node_0, frame=0, next_ptr=ch_1)

    store(clip, "IfffIII", clip_info, 1.0, 3.0, 1.0, ch_0, 0, 0)
    clip_writes = (
        (clip + 4, 4),
        (ch_0 + 4, 4), (ch_0 + 0x10, 24),
        (ch_1 + 0x10, 24),
        (ch_2 + 0x10, 24),
        (node_0 + 2, 2), (node_0 + 0x14, 48),
        (node_1 + 2, 2), (node_1 + 0x14, 48),
    )

    # Each step adds 1.5 to the time. The first two angle curves cross
    # the +/-180 seam in opposite directions. The last
    # row wraps from time 4 to time 1.5 and resets the cached frame.
    clip_scale = 1.5
    steps = (
        (2.5, 0, (-175, 175, 50), (5, -1, 4), 25),
        (4.0, 1, (-160, 150, 80), (8, 2, 7), 40),
        (1.5, 0, (175, -175, 30), (3, -3, 2), 15),
    )
    for time, frame, angles, offset, even_angle in steps:
        store(node_0 + 2, "H", 0x6600)
        store(node_1 + 2, "H", 0x3300)
        invoke(UPDATE_CLIP, clip, _f32_bits(clip_scale), writable=clip_writes)
        if load(clip + 4, "f") != (time,):
            raise ValueError(f"clip time {load(clip + 4, 'f')[0]} != {time}")
        for ch, key, a, off in (
            (ch_0, frame, angles, offset),
            (ch_1, 55, (25, -40, 55), (1.5, -2.5, 3.5)),
            (ch_2, 77, (12, even_angle, -18), (0.5, 1, -0.5)),
        ):
            if load(ch + 4, "i") != (key,) or load(ch + 0x10, "6f") != a + off:
                raise ValueError(f"channel {ch:08X} at {time} expected frame {key} and values {a + off}")
        check_node(node_0, _reference_channel_matrix(base_a, offset, clip_scale, angles, one_matrix=False),
                   0x6600 | NODE_TRANSFORM_CHANGED, f"keyed node at {time}")
        check_node(node_1, _reference_channel_matrix(base_b, (1.5, -2.5, 3.5), clip_scale,
                                                      (25, -40, 55), one_matrix=True),
                   0x3300 | NODE_TRANSFORM_CHANGED, f"fixed node at {time}")

    # Reverse and forward overshoot, exact endpoints, and a single-frame loop.
    for start, end, mode, old, rate, want in (
        (1, 5, CLIP_STOP, 1.5, -8, 1),
        (1, 5, CLIP_STOP, 4.5, 8, 5),
        (1, 5, CLIP_LOOP, 2, -19, 4.5),
        (1, 5, CLIP_LOOP, 4, 19, 1.5),
        (1, 5, CLIP_LOOP, 4, 2, 5),
        (1, 5, CLIP_LOOP, 2, -2, 1),
        (3, 3, CLIP_LOOP, 3, 2, 3),
        (3, 3, CLIP_LOOP, 3, -2, 3),
    ):
        store(clip_info + 0xC, "ffihh", start, end, 3, mode, mode)
        store(clip + 4, "ff", old, rate)
        invoke(ADVANCE_CLIP, clip, writable=((clip + 4, 4),))
        if load(clip + 4, "f") != (want,):
            raise ValueError(f"clip {start}..{end} at {old} rate {rate} gave {load(clip + 4, 'f')[0]} != {want}")

    # Blend by node identity. The first source can match either target.
    # Only the matching pair can affect a node.
    def make_clip(speed, scale, value, channels, count=4):
        info = alloc(CLIP_INFO_SIZE)
        store(info, "Iifffihh", 1, 0, value, 1, 10, count, CLIP_STOP, CLIP_STOP)
        ptr = alloc(CLIP_SIZE)
        store(ptr, "IfffIII", info, 1, speed, scale, channels, 0, 0)
        return ptr

    motion = alloc(0x1C)
    invoke(BLEND_CLIPS, 0)
    store(motion, "IfffIII", 3, -99, 1, 2, 0, 0, 0)
    invoke(BLEND_CLIPS, motion)
    # A single active clip advances twice, once here and again in UPDATE_CLIP.
    for has_source, has_target, duration, times, value in (
        (True, False, 2, (3, 1), 6),
        (False, True, 2, (1, 5), 14),
        (True, True, 0, (1, 5), 14),
    ):
        source = make_clip(2, 3, 6, 0)
        target = make_clip(4, 1, 14, 0)
        store(motion, "IfffIII", 3, -99, 1, duration, 0, source if has_source else 0, target if has_target else 0)
        active = target if has_target else source
        invoke(BLEND_CLIPS, motion, writable=((motion + 4, 4), (active + 4, 4)))
        if load(motion + 4, "f") != (value,) or load(source + 4, "f") + load(target + 4, "f") != times:
            raise ValueError(f"single clip update, expected value {value} and times {times}")

    # The crossing from +160 to -160 interpolates directly between clips.
    # CHANNEL_NO_BLEND on either side selects the target pose even at zero.
    def blend_channel(node, values, curve, base, skip):
        flags = CHANNEL_EVEN | CHANNEL_ONE_MATRIX | CHANNEL_OFFSETS
        info = make_channel_info(flags | (CHANNEL_NO_BLEND if skip else 0), base, key_step=1,
                                 fixed_angles=values[:3], offsets_ptrs=(curve, 0, 0),
                                 fixed_offset=(-99, *values[4:]))
        return make_channel(info, node)

    # The source reaches key 1, the target reaches key 2.
    source_x = make_floats(0, 1)
    target_x = make_floats(7, 11, 9, 2)
    start = (160, -15, 25, 1, 2, 3)
    end = (-160, 5, -55, 9, -6, 7)
    for elapsed, ratio, skip_source, skip_target in (
        (-1, 0, False, False), (1, 0.25, False, False), (2, 0.5, False, False),
        (5, 1, False, False), (0, 0, True, False), (1, 0.25, False, True),
    ):
        node = make_node(0x4400)
        a = blend_channel(node, start, source_x, base_a, skip_source)
        b = blend_channel(node, end, target_x, base_b, skip_target)
        store(a + 0xC, "I", make_channel(0, make_node(0)))
        source = make_clip(2, 3, 6, a, count=2)
        if elapsed == 2:
            store(b + 0xC, "I", make_channel(0, make_node(0)))
            first = b
        else:
            first = make_channel(0, make_node(0), next_ptr=b)
        target = make_clip(4, 1, 14, first)
        store(motion, "IfffIII", 3, -99, elapsed, 4, 0, source, target)
        writes = ((motion + 4, 4), (source + 4, 4), (target + 4, 4), (a + 0x10, 24),
                  (b + 0x10, 24), (node + 2, 2), (node + 0x14, 48))
        invoke(BLEND_CLIPS, motion, writable=writes)
        if load(source + 4, "f") + load(target + 4, "f") != (2, 3):
            raise ValueError("two-clip blend should advance each clip once")
        if load(motion + 4, "f") != (6 + 8 * ratio,):
            raise ValueError(f"wrong clip value at blend ratio {ratio}")
        want = end if skip_source or skip_target else tuple(x + ratio * (y - x) for x, y in zip(start, end))
        if load(a + 0x10, "6f") != want or load(b + 0x10, "6f") != end:
            raise ValueError(f"channel blend at {elapsed} should give {want} and leave its target at {end}")
        check_node(node, _reference_channel_matrix(base_a, want[3:], 3, want[:3], one_matrix=True),
                   0x4400 | NODE_TRANSFORM_CHANGED, f"clip blend at {elapsed}")

    # Restore D_800D4048, confirm D_800D404C and all guards intact, and confirm full coverage.
    store(CLIP_STEP, "f", 0.0)
    verify(ANGLE_ORDER, order_bytes)
    for addr in guards:
        verify(addr, GUARD)
    if executed != ROUTINES:
        missing = sorted(hex(a) for a in ROUTINES - executed)
        raise ValueError(f"channel calls routines not exercised: {missing}")
    print("MIPS channel example passed for both rotation modes, node flags, a three-channel clip, wrapping and clip blending")
