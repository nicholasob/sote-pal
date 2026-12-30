"""Exercise sphere-vs-box push routines (func_80034B7C, func_800553E8) using linked MIPS code."""
import math
import struct

from linked import CallBuffers, guarded_calls

BLOCK_GOES_OUT = 0
BLOCK_GOES_BACK = 2

BLOCK_WAITS = 0x2000
BLOCK_SLEEPS = 0x4000
BLOCK_STOPPED = 0x8000
BLOCK_RESTS = BLOCK_WAITS | BLOCK_SLEEPS | BLOCK_STOPPED

BLOCK_PUSH = 0x80034B7C         # func_80034B7C (src/racer_contact.c)
BOX_PUSH = 0x800553E8           # func_800553E8 (src/scenery.c)
VEC3_LENGTH = 0x8000F0A4        # vec3Length (src/geometry.c)
VEC3_NORMALIZE = 0x8000F1E0     # vec3Normalize (src/geometry.c)
VEC3_SCALE = 0x8000F2C8         # vec3Scale (src/geometry.c)
MAT4_TRANSFORM = 0x80010398     # mat4TransformPoint (src/geometry.c)
SQRT_FLOAT = 0x800BE510         # sqrtf (src/main/800BE510.c)

ROUTINES = {
    BLOCK_PUSH, BOX_PUSH,
    VEC3_LENGTH, VEC3_NORMALIZE, VEC3_SCALE, MAT4_TRANSFORM, SQRT_FLOAT,
}

BLOCK_SIZE = 0x110
BOXX_SIZE = 0xE0
SENTINEL_FLAG = 0x12345678


def _f32(value):
    return struct.unpack(">f", struct.pack(">f", value))[0]


def _f32_bits(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def _dot3(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _rot_x(deg):
    s, c = math.sin(math.radians(deg)), math.cos(math.radians(deg))
    return ((1.0, 0.0, 0.0), (0.0, c, s), (0.0, -s, c))


def _rot_y(deg):
    s, c = math.sin(math.radians(deg)), math.cos(math.radians(deg))
    return ((c, 0.0, -s), (0.0, 1.0, 0.0), (s, 0.0, c))


def _rot_z(deg):
    s, c = math.sin(math.radians(deg)), math.cos(math.radians(deg))
    return ((c, s, 0.0), (-s, c, 0.0), (0.0, 0.0, 1.0))


def _mul3(left, right):
    return tuple(
        tuple(sum(left[r][k] * right[k][c] for k in range(3)) for c in range(3))
        for r in range(3)
    )


def _rigid_frame(angles_deg, translation):
    """Build quantized row-vector rigid transform (to_world, to_local) with M * M^-1 == I."""
    a, b, c = angles_deg
    r = _mul3(_mul3(_rot_y(c), _rot_x(b)), _rot_z(a))
    t = tuple(float(v) for v in translation)
    to_world = tuple(
        tuple(_f32(v) for v in row)
        for row in (
            (*r[0], 0.0),
            (*r[1], 0.0),
            (*r[2], 0.0),
            (*t, 1.0),
        )
    )
    # Inverse of a rigid row-vector matrix: transpose of R, row 3 = -t * R^T.
    rt = tuple(tuple(to_world[col][row] for col in range(3)) for row in range(3))
    inv_t = tuple(_f32(-_dot3(to_world[3][:3], to_world[row][:3])) for row in range(3))
    to_local = (
        (*rt[0], 0.0),
        (*rt[1], 0.0),
        (*rt[2], 0.0),
        (*inv_t, 1.0),
    )
    # Sanity check inverse accuracy before testing MIPS code.
    for row in range(4):
        for col in range(4):
            prod = sum(to_world[row][k] * to_local[k][col] for k in range(4))
            want = 1.0 if row == col else 0.0
            if not math.isclose(prod, want, abs_tol=1e-5):
                raise ValueError(f"bad rigid inverse at ({row},{col}): {prod} != {want}")
    return to_world, to_local


def _transform_point(p, m):
    return (
        p[0] * m[0][0] + p[1] * m[1][0] + p[2] * m[2][0] + m[3][0],
        p[0] * m[0][1] + p[1] * m[1][1] + p[2] * m[2][1] + m[3][1],
        p[0] * m[0][2] + p[1] * m[1][2] + p[2] * m[2][2] + m[3][2],
    )


def _contact(center, radius, to_world, local, low, high, face_low):
    """Project onto the closest feature. Strictly interior points exit through a face."""
    if all(lo < v < hi for v, lo, hi in zip(local, low, high)):
        # In a tie prefer Z, then Y, then X and the positive side of each pair.
        faces = [(distance, axis, destination)
                 for axis in (2, 1, 0)
                 for distance, destination in ((high[axis] - local[axis], high[axis] + radius),
                                               (local[axis] - face_low[axis], face_low[axis] - radius))]
        _, axis, destination = min(faces, key=lambda face: face[0])
        pushed = list(local)
        pushed[axis] = destination
        return _transform_point(pushed, to_world), 1, True

    nearest = [max(lo, min(hi, v)) for v, lo, hi in zip(local, low, high)]
    surface = _transform_point(nearest, to_world)
    depth = math.dist(center, surface)
    if depth >= radius:
        return center, None, False

    # The vector routine leaves very short displacements alone, including
    # a center exactly on the surface. The downward test uses world space.
    divisor = depth if depth >= 0.0001 else 1.0
    normal = [(v - s) / divisor for v, s in zip(center, surface)]
    result = tuple(v + d * (radius - depth) for v, d in zip(center, normal))
    return result, 1 if normal[2] < -0.8 else None, True


def _ref_block(to_world, to_local, low, high, block_radius, state, flags, direction,
               center, previous, radius):
    if math.dist(to_world[3][:3], center) > block_radius + radius:
        return center, None, 0, False
    local = _transform_point(center, to_local)
    result, pressed, hit = _contact(center, radius, to_world, local, low, high, low)

    # PAL compares the clamped Y against low[1] + low[1] after doubling Y.
    # This leaves only the outward state capable of reporting opposition.
    crosses_y = all(low[k] < local[k] < high[k] for k in (0, 2))
    opposed = 0
    if hit and state == BLOCK_GOES_OUT and crosses_y and not flags & BLOCK_RESTS:
        motion = [c - p for c, p in zip(center, previous)]
        length = math.hypot(*motion)
        opposed = int(length >= 0.01 and _dot3(direction, motion) < -0.1 * length)
    return result, pressed, opposed, hit


def _ref_boxx(to_world, to_local, half_size, half_height, box_flags, center, radius):
    if math.dist(to_world[3][:3], center) > half_height + radius:
        return center, None, False
    local = _transform_point(center, to_local)
    # The lower Z clamp extends farther than the face used to eject an
    # interior point. A panel has zero Y extent and hence no interior.
    y = 0.0 if box_flags & 1 else half_size
    low = (-half_size, -y, -1.5 * half_size)
    high = (half_size, y, half_size)
    return _contact(center, radius, to_world, local, low, high, (-half_size,) * 3)


def exercise(results, sections):
    vm, invoke, verify, executed = guarded_calls(results, sections, ROUTINES, "box calls", 80000, ())

    memory = CallBuffers(vm)
    load, store, alloc = memory.load, memory.store, memory.alloc
    block_addr = alloc(BLOCK_SIZE, 0x5A)
    boxx_addr = alloc(BOXX_SIZE, 0x5A)
    center_addr = alloc(12)
    prev_addr = alloc(12)
    flag_addr = alloc(4)

    def write_mat4(addr, m):
        store(addr, "16f", *(v for row in m for v in row))

    def setup_block(to_world, to_local, low, high, block_radius,
                    *, state=BLOCK_GOES_OUT, flags=0, direction=(0.0, 1.0, 0.0)):
        write_mat4(block_addr + 0x20, to_world)
        store(block_addr + 0x64, "iI", state, flags)
        write_mat4(block_addr + 0x78, to_local)
        store(block_addr + 0xE0, "f3ff3f3f", 10.0, *direction, block_radius, *high, *low)

    def setup_boxx(to_world, to_local, half_size, half_height, *, box_flags=0):
        write_mat4(boxx_addr + 0x20, to_world)
        store(boxx_addr + 0x80, "ff", half_size, half_height)
        store(boxx_addr + 0x92, "h", box_flags)
        write_mat4(boxx_addr + 0x98, to_local)

    def check_vec3(got, want, label, tol=1e-4):
        for i, (g, w) in enumerate(zip(got, want)):
            if not math.isclose(g, w, abs_tol=tol):
                raise ValueError(f"{label}: center[{i}]={g} != {w} (got={got}, want={want})")

    def run_block(label, frame, low, high, block_radius, center, previous, radius,
                  *, state=BLOCK_GOES_OUT, flags=0, direction=(0.0, 1.0, 0.0),
                  want_hit=None, want_pressed=None, want_opposed=None):
        to_world, to_local = frame
        setup_block(to_world, to_local, low, high, block_radius,
                    state=state, flags=flags, direction=direction)
        c = tuple(_f32(v) for v in center)
        p = tuple(_f32(v) for v in previous)
        store(center_addr, "3f", *c)
        store(prev_addr, "3f", *p)
        store(flag_addr, "I", SENTINEL_FLAG)

        ref_center, ref_pressed, ref_opposed, ref_hit = _ref_block(
            to_world, to_local, low, high, block_radius, state, flags, direction, c, p, _f32(radius)
        )
        if want_hit is not None and ref_hit != want_hit:
            raise ValueError(f"{label}: reference hit={ref_hit} != {want_hit}")
        if want_pressed is not None and ref_pressed != want_pressed:
            raise ValueError(f"{label}: reference pressed={ref_pressed} != {want_pressed}")
        if want_opposed is not None and ref_opposed != want_opposed:
            raise ValueError(f"{label}: reference opposed={ref_opposed} != {want_opposed}")

        writable = []
        if ref_hit:
            writable.append((center_addr, 12))
        if ref_pressed is not None:
            writable.append((flag_addr, 4))
        got_ret = invoke(BLOCK_PUSH, block_addr, center_addr, prev_addr,
                         _f32_bits(radius), flag_addr, 0, writable=tuple(writable))
        if got_ret != ref_opposed:
            raise ValueError(f"{label}: return {got_ret} != {ref_opposed}")
        got_center = load(center_addr, "3f")
        check_vec3(got_center, ref_center, label)
        got_flag, = load(flag_addr, "I")
        exp_flag = ref_pressed if ref_pressed is not None else SENTINEL_FLAG
        if got_flag != exp_flag:
            raise ValueError(f"{label}: pressed=0x{got_flag:X} != 0x{exp_flag:X}")
        return got_center

    def run_boxx(label, frame, half_size, half_height, center, radius, *, box_flags=0,
                 want_hit=None, want_on_top=None):
        to_world, to_local = frame
        setup_boxx(to_world, to_local, half_size, half_height, box_flags=box_flags)
        c = tuple(_f32(v) for v in center)
        store(center_addr, "3f", *c)
        store(flag_addr, "I", SENTINEL_FLAG)

        ref_center, ref_on_top, ref_hit = _ref_boxx(
            to_world, to_local, _f32(half_size), _f32(half_height), box_flags, c, _f32(radius)
        )
        if want_hit is not None and ref_hit != want_hit:
            raise ValueError(f"{label}: reference hit={ref_hit} != {want_hit}")
        if want_on_top is not None and ref_on_top != want_on_top:
            raise ValueError(f"{label}: reference onTop={ref_on_top} != {want_on_top}")

        writable = []
        if ref_hit:
            writable.append((center_addr, 12))
        if ref_on_top is not None:
            writable.append((flag_addr, 4))
        got_ret = invoke(BOX_PUSH, boxx_addr, center_addr, _f32_bits(radius),
                         flag_addr, writable=tuple(writable))
        if got_ret != 0:
            raise ValueError(f"{label}: func_800553E8 returned {got_ret} != 0")
        got_center = load(center_addr, "3f")
        check_vec3(got_center, ref_center, label)
        got_flag, = load(flag_addr, "I")
        exp_flag = ref_on_top if ref_on_top is not None else SENTINEL_FLAG
        if got_flag != exp_flag:
            raise ValueError(f"{label}: onTop=0x{got_flag:X} != 0x{exp_flag:X}")
        return got_center

    id_frame = _rigid_frame((0.0, 0.0, 0.0), (0.0, 0.0, 0.0))
    trans_frame = _rigid_frame((0.0, 0.0, 0.0), (100.0, -40.0, 25.0))
    rot_frame = _rigid_frame((37.0, -28.0, 52.0), (-18.5, 31.25, 9.75))
    # Frame whose local +X and +Y axes tilt strongly toward world -Z for world-space downLimit tests.
    tilted_frame = _rigid_frame((0.0, -75.0, 15.0), (12.0, -8.0, 30.0))

    # func_80034B7C (Block vs sphere)
    asym_low = (-3.0, -5.0, -2.0)
    asym_high = (4.0, 2.0, 6.0)
    cube_low = (-4.0, -4.0, -4.0)
    cube_high = (4.0, 4.0, 4.0)

    # Broad-phase far miss, tiny-radius cutoff, and exact reach equality.
    run_block("block far miss", id_frame, asym_low, asym_high, 10.0,
              (12.5, 0.0, 0.0), (12.5, 0.0, 0.0), 2.0, want_hit=False, want_opposed=0)
    run_block("block broad-phase cutoff overrides interior", id_frame, asym_low, asym_high, 0.5,
              (2.0, 0.0, 0.0), (2.0, 0.0, 0.0), 1.0, want_hit=False, want_opposed=0)
    run_block("block broad-phase exact equality proceeds", id_frame, asym_low, asym_high, 3.0,
              (5.0, 0.0, 0.0), (5.0, 0.0, 0.0), 2.0, want_hit=True, want_pressed=None, want_opposed=0)

    # Exterior contact boundary (== radius misses), 6 faces, downLimit (-0.8) bracket, exact face.
    run_block("block exterior exact radius miss", id_frame, asym_low, asym_high, 15.0,
              (6.0, 0.0, 0.0), (6.0, 0.0, 0.0), 2.0, want_hit=False, want_opposed=0)
    for tag, pt, exp_pressed in (
        ("+X face", (5.0, 0.0, 1.0), None),
        ("-X face", (-4.0, 0.0, 1.0), None),
        ("+Y face", (0.0, 3.0, 1.0), None),
        ("-Y face", (0.0, -6.0, 1.0), None),
        ("+Z face", (0.0, 0.0, 7.0), None),
        ("-Z face sets pressed", (0.0, 0.0, -3.0), 1),
        ("corner dz=-0.75 no press", (4.0 + 0.66, 0.0, -2.0 - 0.75), None),
        ("corner dz=-0.85 sets press", (4.0 + 0.52, 0.0, -2.0 - 0.85), 1),
    ):
        run_block(f"block exterior {tag}", id_frame, asym_low, asym_high, 15.0,
                  pt, pt, 2.0, want_hit=True, want_pressed=exp_pressed)

    # An exact face hit has no direction. The center and pressed flag stay unchanged.
    got_exact = run_block("block exact face no push", id_frame, asym_low, asym_high, 15.0,
                          (4.0, 0.0, 1.0), (4.0, 0.0, 1.0), 2.0, want_hit=True, want_pressed=None)
    check_vec3(got_exact, (4.0, 0.0, 1.0), "block exact face stayed put", tol=0.0)

    # Interior all 6 faces (asymmetric box) and all 5 tie-breaks (+Z > -Z > +Y > -Y > +X > -X).
    for tag, pt in (
        ("+Z nearest", (0.5, -1.5, 5.2)),
        ("-Z nearest", (0.5, -1.5, -1.2)),
        ("+Y nearest", (0.5, 1.2, 2.0)),
        ("-Y nearest", (0.5, -4.2, 2.0)),
        ("+X nearest", (3.2, -1.5, 2.0)),
        ("-X nearest", (-2.2, -1.5, 2.0)),
    ):
        run_block(f"block interior {tag}", id_frame, asym_low, asym_high, 15.0,
                  pt, pt, 1.5, want_hit=True, want_pressed=1)

    run_block("block tie all 6 -> +Z", id_frame, cube_low, cube_high, 15.0,
              (0.0, 0.0, 0.0), (0.0, 0.0, 0.0), 1.0, want_hit=True, want_pressed=1)
    run_block("block tie -Z vs +Y -> -Z", id_frame, cube_low, cube_high, 15.0,
              (0.0, 1.0, -1.0), (0.0, 1.0, -1.0), 1.0, want_hit=True, want_pressed=1)
    run_block("block tie +Y vs -Y -> +Y", id_frame, (-4.0, -2.0, -4.0), (4.0, 2.0, 4.0), 15.0,
              (0.0, 0.0, 0.0), (0.0, 0.0, 0.0), 1.0, want_hit=True, want_pressed=1)
    run_block("block tie -Y vs +X -> -Y", id_frame, cube_low, cube_high, 15.0,
              (1.0, -1.0, 0.0), (1.0, -1.0, 0.0), 1.0, want_hit=True, want_pressed=1)
    run_block("block tie +X vs -X -> +X", id_frame, (-2.0, -4.0, -4.0), (2.0, 4.0, 4.0), 15.0,
              (0.0, 0.0, 0.0), (0.0, 0.0, 0.0), 1.0, want_hit=True, want_pressed=1)

    # Translated and rotated+translated 3D frames (interior, exterior face, exterior edge).
    for frame_name, frame in (("translated", trans_frame), ("rotated", rot_frame)):
        to_w, _ = frame
        for case_name, local_pt, exp_hit in (
            ("interior +Y", (0.5, 1.3, 1.5), True),
            ("interior -X", (-2.4, -1.0, 2.0), True),
            ("exterior +X", (4.8, -1.0, 1.0), True),
            ("exterior edge", (4.6, 2.5, 1.0), True),
            ("exterior miss", (7.0, 0.0, 0.0), False),
        ):
            world_pt = _transform_point(local_pt, to_w)
            run_block(f"block {frame_name} {case_name}", frame, asym_low, asym_high, 15.0,
                      world_pt, world_pt, 1.5, want_hit=exp_hit)

    # Opposed motion response (side==2 & BLOCK_GOES_OUT, thresholds, resting flags,
    #     side<2, rotated direction, and real PAL low[1]+low[1] quirk on BLOCK_GOES_BACK).
    run_block("block opposed GOES_OUT hit", id_frame, asym_low, asym_high, 15.0,
              (0.0, 3.0, 1.0), (0.0, 4.0, 1.0), 2.0,
              state=BLOCK_GOES_OUT, direction=(0.0, 1.0, 0.0), want_hit=True, want_opposed=1)
    run_block("block opposed below -0.1 threshold", id_frame, asym_low, asym_high, 15.0,
              (0.0, 3.0, 1.0), (1.0, 3.16, 1.0), 2.0,
              state=BLOCK_GOES_OUT, direction=(0.0, 1.0, 0.0), want_hit=True, want_opposed=1)
    run_block("block not opposed above -0.1 threshold", id_frame, asym_low, asym_high, 15.0,
              (0.0, 3.0, 1.0), (1.0, 3.05, 1.0), 2.0,
              state=BLOCK_GOES_OUT, direction=(0.0, 1.0, 0.0), want_hit=True, want_opposed=0)
    run_block("block motion below minMotion=0.01", id_frame, asym_low, asym_high, 15.0,
              (0.0, 3.0, 1.0), (0.0, 3.005, 1.0), 2.0,
              state=BLOCK_GOES_OUT, direction=(0.0, 1.0, 0.0), want_hit=True, want_opposed=0)
    for rest_name, rest_flag in (("WAITS", BLOCK_WAITS), ("SLEEPS", BLOCK_SLEEPS), ("STOPPED", BLOCK_STOPPED)):
        run_block(f"block resting {rest_name}", id_frame, asym_low, asym_high, 15.0,
                  (0.0, 3.0, 1.0), (0.0, 4.0, 1.0), 2.0,
                  state=BLOCK_GOES_OUT, flags=rest_flag, direction=(0.0, 1.0, 0.0),
                  want_hit=True, want_opposed=0)
    run_block("block side==1 (+X face) not opposed", id_frame, asym_low, asym_high, 15.0,
              (5.0, 0.0, 1.0), (5.0, 1.0, 1.0), 2.0,
              state=BLOCK_GOES_OUT, direction=(0.0, 1.0, 0.0), want_hit=True, want_opposed=0)
    # Retraction leaves the return value clear even on the low side.
    run_block("block GOES_BACK -Y quirk returns 0", id_frame, asym_low, asym_high, 15.0,
              (0.0, -6.0, 1.0), (0.0, -7.0, 1.0), 2.0,
              state=BLOCK_GOES_BACK, direction=(0.0, -1.0, 0.0), want_hit=True, want_opposed=0)
    # Opposed motion in rotated 3D frame along rotated block +Y axis.
    rot_w, _ = rot_frame
    rot_dir = rot_w[1][:3]
    c_rot = _transform_point((0.5, 2.8, 1.0), rot_w)
    p_rot = tuple(c_rot[i] + rot_dir[i] * 1.5 for i in range(3))
    run_block("block rotated GOES_OUT opposed", rot_frame, asym_low, asym_high, 15.0,
              c_rot, p_rot, 2.0, state=BLOCK_GOES_OUT, direction=rot_dir, want_hit=True, want_opposed=1)

    # func_800553E8 (Boxx vs sphere; always returns 0)
    h, hh = 4.0, 12.0

    # Broad-phase (uses halfHeight + radius) far miss, cutoff, and exact equality.
    run_boxx("boxx far miss", id_frame, h, 8.0, (10.5, 0.0, 0.0), 2.0, want_hit=False)
    run_boxx("boxx broad-phase cutoff overrides interior", id_frame, h, 0.5,
             (2.0, 0.0, 0.0), 1.0, want_hit=False)
    run_boxx("boxx broad-phase exact equality proceeds", id_frame, h, 3.0,
             (5.0, 0.0, 0.0), 2.0, want_hit=True, want_on_top=None)

    # Exterior boundary, all 6 faces (lower Z at -1.5*h = -6.0), downLimit (-0.8) bracket, exact face.
    run_boxx("boxx exterior exact radius miss", id_frame, h, hh, (6.0, 0.0, 0.0), 2.0, want_hit=False)
    for tag, pt, exp_top in (
        ("+X face", (5.0, 0.0, 0.0), None),
        ("-X face", (-5.0, 0.0, 0.0), None),
        ("+Y face", (0.0, 5.0, 0.0), None),
        ("-Y face", (0.0, -5.0, 0.0), None),
        ("+Z face", (0.0, 0.0, 5.0), None),
        ("-1.5*h lower Z exterior sets onTop", (0.0, 0.0, -6.75), 1),
        ("corner dz=-0.75 no onTop", (4.0 + 0.66, 0.0, -6.0 - 0.75), None),
        ("corner dz=-0.85 sets onTop", (4.0 + 0.52, 0.0, -6.0 - 0.85), 1),
    ):
        run_boxx(f"boxx exterior {tag}", id_frame, h, hh, pt, 2.0, want_hit=True, want_on_top=exp_top)

    got_box_exact = run_boxx("boxx exact face no push", id_frame, h, hh,
                             (4.0, 0.0, 0.0), 2.0, want_hit=True, want_on_top=None)
    check_vec3(got_box_exact, (4.0, 0.0, 0.0), "boxx exact face stayed put", tol=0.0)

    # Interior all 6 faces, tie-breaks (+Z > -Z > +Y > -Y > +X > -X), and extended lower-Z quirk.
    for tag, pt in (
        ("+Z nearest", (0.0, 0.0, 3.0)),
        ("-Z nearest", (0.0, 0.0, -3.0)),
        ("+Y nearest", (0.0, 3.0, 0.0)),
        ("-Y nearest", (0.0, -3.0, 0.0)),
        ("+X nearest", (3.0, 0.0, 0.0)),
        ("-X nearest", (-3.0, 0.0, 0.0)),
        ("tie all 6 -> +Z", (0.0, 0.0, 0.0)),
        ("tie -Z vs +Y -> -Z", (0.0, 1.0, -1.0)),
        ("tie -Y vs +X -> -Y", (1.0, -1.0, 0.0)),
    ):
        run_boxx(f"boxx interior {tag}", id_frame, h, hh, pt, 1.5, want_hit=True, want_on_top=1)

    # At -5 the center is inside the extended lower bound of -6.
    # The interior distance still uses -4 and the new Z is -4.5.
    got_ext_z = run_boxx("boxx extended lower-Z interior quirk", id_frame, h, hh,
                         (0.5, -0.5, -5.0), 0.5, want_hit=True, want_on_top=1)
    check_vec3(got_ext_z, (0.5, -0.5, -4.5), "boxx extended lower-Z pushes to -h-r")

    # Flat panels have zero thickness in Y.
    run_boxx("boxx panel +Y push no onTop", id_frame, h, hh, (1.0, 0.5, -2.0), 1.5,
             box_flags=1, want_hit=True, want_on_top=None)
    run_boxx("boxx panel -Y push in extended Z", id_frame, h, hh, (0.0, -0.5, -5.0), 1.5,
             box_flags=1, want_hit=True, want_on_top=None)
    got_panel_exact = run_boxx("boxx panel exact Y=0 plane no push", id_frame, h, hh,
                               (0.5, 0.0, 0.5), 1.5, box_flags=1, want_hit=True, want_on_top=None)
    check_vec3(got_panel_exact, (0.5, 0.0, 0.5), "boxx panel exact plane stayed put", tol=0.0)
    # Tilted panel whose local +Y points down (world -Z < -0.8) sets onTop in world space.
    tilt_w, _ = tilted_frame
    run_boxx("boxx tilted panel world-space downLimit", tilted_frame, h, hh,
             _transform_point((0.0, 0.5, 0.0), tilt_w), 1.5, box_flags=1, want_hit=True, want_on_top=1)

    # Translated and rotated+translated 3D frames for Boxx.
    for frame_name, frame in (("translated", trans_frame), ("rotated", rot_frame)):
        to_w, _ = frame
        for case_name, local_pt, exp_hit in (
            ("interior +X", (3.2, 0.2, -0.4), True),
            ("interior -Y", (0.2, -3.1, 0.3), True),
            ("interior ext -Z", (0.3, 0.4, -4.8), True),
            ("exterior +Y", (0.5, 4.9, -1.0), True),
            ("exterior -1.5*h Z", (0.5, -0.5, -6.8), True),
            ("exterior miss", (0.0, 7.0, 0.0), False),
        ):
            run_boxx(f"boxx {frame_name} {case_name}", frame, h, hh,
                     _transform_point(local_pt, to_w), 1.5, want_hit=exp_hit)

    memory.check_guards(verify)
    if executed != ROUTINES:
        missing = sorted(hex(a) for a in ROUTINES - executed)
        raise ValueError(f"box calls routines not exercised: {missing}")
    print("MIPS block and scenery contacts passed for face ties, transforms and opposed motion")
