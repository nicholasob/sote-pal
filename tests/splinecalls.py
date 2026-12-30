"""Exercise rebuilt cubic B-spline path routines and verified basis matrices in src/path.c."""
import math
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

EVAL_CURVE = 0x8001C548
STEP_POINT = 0x8001C9FC
ADVANCE_CURVE = 0x8001CBEC
ADVANCE_MATRIX = 0x8001CDC8

VEC3_LENGTH = 0x8000F0A4
VEC3_NORMALIZE = 0x8000F1E0
VEC3_CROSS = 0x8000F240
MAT4_SET_ROW3 = 0x8000F338
MAT4_GET_ROW3 = 0x8000F35C
MAT4_TRANSFORM4 = 0x800104C4
SQRT_FLOAT = 0x800BE510

ROUTINES = {
    EVAL_CURVE, STEP_POINT, ADVANCE_CURVE, ADVANCE_MATRIX,
    VEC3_LENGTH, VEC3_NORMALIZE, VEC3_CROSS,
    MAT4_SET_ROW3, MAT4_GET_ROW3, MAT4_TRANSFORM4, SQRT_FLOAT,
}

PATH_DATA = 0x800D5C20          # D_800D5C20 (PathPoint *) + D_800D5C24/64/A4 (3 Mat4s), 196 B
PATH_RODATA = 0x800EAB20        # src/path.c .rodata (16 B)
VECTOR_RODATA = 0x800EA1B0      # src/geometry.c .rodata (8 B)
FRAME_DT = 0x80190068           # double D_80190068

CURVE_POSITION = 1
CURVE_TANGENT = 2
CURVE_BEND = 4
CURVE_UP = 8
FORWARD = 1
BACKWARD = 2

POINT_SIZE = 0x54               # sizeof(PathPoint)
CURVE_SIZE = 0x30               # sizeof(CurveState)
FOLLOWER_SIZE = 0x28            # sizeof(PathFollower)
MAT4_SIZE = 0x40                # sizeof(Mat4)


def _f32(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def _cox_de_boor(i, degree, u):
    """Uniform B-spline basis N_{i,degree}(u) on knots u_k = k, right-closed at u = 4."""
    if degree == 0:
        if u == 4.0:
            return 1.0 if i == 3 else 0.0
        return 1.0 if i <= u < i + 1 else 0.0
    left = ((u - i) / degree) * _cox_de_boor(i, degree - 1, u)
    right = ((i + degree + 1 - u) / degree) * _cox_de_boor(i + 1, degree - 1, u)
    return left + right


def _bspline_reference(t, control_points):
    """Independent uniform cubic B-spline position, 1st and 2nd derivatives via Cox-de Boor."""
    u = 3.0 + t
    w0 = [_cox_de_boor(j, 3, u) for j in range(4)]
    w1 = [_cox_de_boor(j, 2, u) - _cox_de_boor(j + 1, 2, u) for j in range(4)]
    w2 = [_cox_de_boor(j, 1, u) - 2.0 * _cox_de_boor(j + 1, 1, u) + _cox_de_boor(j + 2, 1, u) for j in range(4)]

    def blend(weights):
        return tuple(sum(weights[j] * control_points[j][axis] for j in range(4)) for axis in range(3))

    return blend(w0), blend(w1), blend(w2)


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _norm(v):
    return math.sqrt(sum(c * c for c in v))


def _unit(v):
    n = _norm(v)
    return tuple(c / n for c in v)


def _check_vec(got, want, label, tol=1e-4):
    for idx, (g, w) in enumerate(zip(got, want, strict=True)):
        if not math.isclose(g, w, rel_tol=tol, abs_tol=tol):
            raise ValueError(f"{label}[{idx}]={g} != {w}")


def _pack_point(nxt, prev, pos, up, unk50=0):
    nxt_pad = list(nxt) + [0] * (6 - len(nxt))
    prev_pad = list(prev) + [0] * (6 - len(prev))
    return struct.pack(">2i6i6i3f3fi", len(nxt), len(prev), *nxt_pad, *prev_pad, *pos, *up, unk50)


def _pack_follower(speed, t, length, pts, at_end, at_start, branch):
    return struct.pack(">3f4i3i", speed, t, length, *pts, at_end, at_start, branch)


def _unpack_follower(mem, addr):
    vals = mem.load(addr, "3f4i3i")
    return {
        "speed": vals[0], "t": vals[1], "length": vals[2],
        "points": list(vals[3:7]), "atEnd": vals[7], "atStart": vals[8], "branch": vals[9],
    }


def _build_synthetic_graph():
    """Nine non-monotone control points with forks, joins, linear/quadratic runs and cusps."""
    return [
        # 0: start terminal, branches to [5, 1]
        ([5, 1], [], (-12.0, 4.0, 2.0), (0.0, 0.0, 1.0), 100),
        # 1: middle non-monotone node, branches to [6, 2, 3], prev [5, 0]
        ([6, 2, 3], [5, 0], (3.0, -5.0, 8.0), (0.1, 0.2, 0.95), 101),
        # 2: end terminal (nextCount == 0), prev [6, 1]
        ([], [6, 1], (20.0, 14.0, -4.0), (0.0, 1.0, 0.0), 102),
        # 3: collinear point 0 for linear/cusp tests
        ([4], [1], (10.0, 20.0, 30.0), (0.0, 0.0, 1.0), 103),
        # 4: collinear point 1
        ([7], [3], (16.0, 29.0, 42.0), (0.0, 0.0, 1.0), 104),
        # 5: non-monotone node between 0 and 1
        ([1, 6], [0], (-4.0, 9.0, 1.0), (-0.2, 0.1, 0.97), 105),
        # 6: non-monotone node between 1 and 2
        ([2], [1, 5], (11.0, 3.0, 15.0), (0.2, -0.3, 0.93), 106),
        # 7: collinear point 2
        ([8], [4], (22.0, 38.0, 54.0), (0.0, 0.0, 1.0), 107),
        # 8: collinear point 3 (terminal)
        ([], [7], (28.0, 47.0, 66.0), (0.0, 0.0, 1.0), 108),
    ]


def exercise(results, sections):
    tables = ((PATH_DATA, 196), (PATH_RODATA, 16), (VECTOR_RODATA, 8))
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "spline path", 25000, tables)
    mem = CallBuffers(vm)

    # Initial D_800D5C20 pointer must be null before binding a synthetic path table.
    verify(PATH_DATA, bytes(4))
    matrices_before = bytes(vm.mem_read(PATH_DATA + 4 - RAM, 192))

    graph = _build_synthetic_graph()
    points_buf = mem.alloc(len(graph) * POINT_SIZE)
    for idx, spec in enumerate(graph):
        vm.mem_write(points_buf + idx * POINT_SIZE - RAM, _pack_point(*spec))
    vm.mem_write(PATH_DATA - RAM, struct.pack(">I", points_buf))

    idx_buf = mem.alloc(16)
    curve_buf = mem.alloc(CURVE_SIZE)
    follower_buf = mem.alloc(FOLLOWER_SIZE)
    mat_buf = mem.alloc(MAT4_SIZE)

    # func_8001C548: bitmask selectivity, non-monotone indices, Cox-de Boor reference & C2 continuity.
    sentinel = struct.pack(">12I", *(0xDEADBEEF ^ (i * 0x1111) for i in range(12)))
    non_mono = (5, 1, 6, 2)
    mem.store(idx_buf, "4i", *non_mono)
    pos_pts = [graph[i][2] for i in non_mono]
    up_pts = [graph[i][3] for i in non_mono]

    # parts == 0 writes nothing.
    vm.mem_write(curve_buf - RAM, sentinel)
    call(EVAL_CURVE, 0, _f32(0.35), idx_buf, curve_buf, writable=())
    verify(curve_buf, sentinel)

    # Individual mask bits write only their own 12-byte Vec3 slot.
    for bit, slot_off, expect_idx in (
        (CURVE_POSITION, 0, 0),
        (CURVE_TANGENT, 12, 1),
        (CURVE_BEND, 24, 2),
        (CURVE_UP, 36, 3),
    ):
        for t in (0.0, 0.25, 0.5, 0.75, 1.0):
            vm.mem_write(curve_buf - RAM, sentinel)
            call(EVAL_CURVE, bit, _f32(t), idx_buf, curve_buf, writable=((curve_buf + slot_off, 12),))
            ref_pos, ref_tan, ref_bend = _bspline_reference(t, pos_pts)
            ref_up, _, _ = _bspline_reference(t, up_pts)
            want = (ref_pos, ref_tan, ref_bend, ref_up)[expect_idx]
            got = mem.load(curve_buf + slot_off, "3f")
            _check_vec(got, want, f"mask{bit}@t={t}")

    # Linear reproduction on collinear equidistant points [3, 4, 7, 8]: pos(t)=P1+t*V, tan=V, bend=0.
    mem.store(idx_buf, "4i", 3, 4, 7, 8)
    call(EVAL_CURVE, 0xF, _f32(0.3), idx_buf, curve_buf, writable=((curve_buf, CURVE_SIZE),))
    p_lin, t_lin, b_lin, u_lin = (mem.load(curve_buf + o, "3f") for o in (0, 12, 24, 36))
    _check_vec(p_lin, (16.0 + 0.3 * 6.0, 29.0 + 0.3 * 9.0, 42.0 + 0.3 * 12.0), "linear.pos")
    _check_vec(t_lin, (6.0, 9.0, 12.0), "linear.tan")
    _check_vec(b_lin, (0.0, 0.0, 0.0), "linear.bend")
    _check_vec(u_lin, (0.0, 0.0, 1.0), "linear.up")

    # C2 continuity across junction [0, 5, 1, 6]@t=1 == [5, 1, 6, 2]@t=0.
    mem.store(idx_buf, "4i", 0, 5, 1, 6)
    call(EVAL_CURVE, 0xF, _f32(1.0), idx_buf, curve_buf, writable=((curve_buf, CURVE_SIZE),))
    end_seg = mem.load(curve_buf, "12f")
    mem.store(idx_buf, "4i", 5, 1, 6, 2)
    call(EVAL_CURVE, 0xF, _f32(0.0), idx_buf, curve_buf, writable=((curve_buf, CURVE_SIZE),))
    start_next = mem.load(curve_buf, "12f")
    _check_vec(end_seg, start_next, "C2_junction")

    # func_8001C9FC: forward/backward stepping, branch wrap-around, terminal clamps & sticky guards.
    # Node 1 has next=[6, 2, 3]; branch=4 wraps 4%3==1 -> point 2, clearing atStart.
    vm.mem_write(follower_buf - RAM, _pack_follower(10.0, 0.4, 5.0, (0, 5, 0, 1), 0, 1, 4))
    call(STEP_POINT, FORWARD, follower_buf, writable=((follower_buf, FOLLOWER_SIZE),))
    f = _unpack_follower(mem, follower_buf)
    if f["points"] != [5, 0, 1, 2] or f["atEnd"] != 0 or f["atStart"] != 0:
        raise ValueError(f"forward branch wrap failed: {f}")

    # Node 2 has nextCount==0 -> sets atEnd=1, t=1.0, points unchanged; repeated FORWARD stays clamped.
    call(STEP_POINT, FORWARD, follower_buf, writable=((follower_buf, FOLLOWER_SIZE),))
    call(STEP_POINT, FORWARD, follower_buf, writable=((follower_buf, FOLLOWER_SIZE),))
    f = _unpack_follower(mem, follower_buf)
    if f["points"] != [5, 0, 1, 2] or f["atEnd"] != 1 or not math.isclose(f["t"], 1.0, abs_tol=1e-6):
        raise ValueError(f"forward end clamp failed: {f}")

    # Backward from [1, 6, 2, 2]: clears atEnd, node 1 prev=[5, 0], branch=3 wraps 3%2==1 -> 0.
    vm.mem_write(follower_buf - RAM, _pack_follower(10.0, 0.4, 5.0, (1, 6, 2, 2), 1, 0, 3))
    call(STEP_POINT, BACKWARD, follower_buf, writable=((follower_buf, FOLLOWER_SIZE),))
    f = _unpack_follower(mem, follower_buf)
    if f["points"] != [0, 1, 6, 2] or f["atEnd"] != 0 or f["atStart"] != 0:
        raise ValueError(f"backward branch wrap failed: {f}")

    # Node 0 has previousCount==0 -> sets atStart=1, t=0.0, points unchanged; repeated BACKWARD stays clamped.
    call(STEP_POINT, BACKWARD, follower_buf, writable=((follower_buf, FOLLOWER_SIZE),))
    call(STEP_POINT, BACKWARD, follower_buf, writable=((follower_buf, FOLLOWER_SIZE),))
    f = _unpack_follower(mem, follower_buf)
    if f["points"] != [0, 1, 6, 2] or f["atStart"] != 1 or not math.isclose(f["t"], 0.0, abs_tol=1e-6):
        raise ValueError(f"backward start clamp failed: {f}")

    # func_8001CBEC: multi-segment advance, reverse step, endpoint guards & length < 0.0001f edges.
    vm.mem_write(FRAME_DT - RAM, struct.pack(">d", 0.05))
    # speed=1.0, dt=0.05, length=10.0 -> step=(200/10)*0.05=1.0; from t=0.6 -> 1.6 -> crosses 1 seg to t=0.6.
    vm.mem_write(curve_buf - RAM, sentinel)
    vm.mem_write(follower_buf - RAM, _pack_follower(1.0, 0.6, 10.0, (0, 5, 1, 6), 0, 0, 0))
    call(ADVANCE_CURVE, follower_buf, curve_buf,
         writable=((follower_buf, FOLLOWER_SIZE), (curve_buf, 24), (curve_buf + 36, 12)))
    verify(curve_buf + 24, sentinel[24:36])  # bend untouched by func_8001CBEC
    f = _unpack_follower(mem, follower_buf)
    if f["points"] != [5, 1, 6, 2] or f["atEnd"] != 0 or not math.isclose(f["t"], 0.6, abs_tol=1e-5):
        raise ValueError(f"advance cross-segment failed: {f}")
    ref_p, ref_t, _ = _bspline_reference(f["t"], [graph[i][2] for i in f["points"]])
    _check_vec(mem.load(curve_buf, "3f"), ref_p, "advance.pos")
    _check_vec(mem.load(curve_buf + 12, "3f"), ref_t, "advance.tan")
    if not math.isclose(f["length"], _norm(ref_t), rel_tol=1e-4, abs_tol=1e-4):
        raise ValueError(f"advance.length {f['length']} != {_norm(ref_t)}")

    # Normal backward cross-segment step: speed=-1.0, dt=0.05, length=10.0 -> step=-1.0; t=0.2 -> -0.8 -> 0.2 on [0,5,1,6].
    vm.mem_write(follower_buf - RAM, _pack_follower(-1.0, 0.2, 10.0, (5, 1, 6, 2), 0, 0, 0))
    call(ADVANCE_CURVE, follower_buf, curve_buf,
         writable=((follower_buf, FOLLOWER_SIZE), (curve_buf, 24), (curve_buf + 36, 12)))
    f = _unpack_follower(mem, follower_buf)
    if f["points"] != [0, 5, 1, 6] or f["atStart"] != 0 or not math.isclose(f["t"], 0.2, abs_tol=1e-5):
        raise ValueError(f"reverse cross-segment failed: {f}")

    # Sticky endpoint guard in func_8001CBEC: speed > 0 with atEnd==1 does not advance t.
    vm.mem_write(follower_buf - RAM, _pack_follower(5.0, 0.75, 10.0, (5, 1, 6, 2), 1, 0, 0))
    call(ADVANCE_CURVE, follower_buf, curve_buf,
         writable=((follower_buf, FOLLOWER_SIZE), (curve_buf, 24), (curve_buf + 36, 12)))
    if not math.isclose(_unpack_follower(mem, follower_buf)["t"], 0.75, abs_tol=1e-6):
        raise ValueError("atEnd guard failed")

    # Negative length guard: step = 0.0 -> t stays unchanged.
    vm.mem_write(follower_buf - RAM, _pack_follower(5.0, 0.25, -1.0, (5, 1, 6, 2), 0, 0, 0))
    call(ADVANCE_CURVE, follower_buf, curve_buf,
         writable=((follower_buf, FOLLOWER_SIZE), (curve_buf, 24), (curve_buf + 36, 12)))
    if not math.isclose(_unpack_follower(mem, follower_buf)["t"], 0.25, abs_tol=1e-6):
        raise ValueError("negative length guard failed")

    # Near-zero nonnegative length with speed > 0 -> step = +1.0 -> advances past t=1.0 into endpoint clamp.
    vm.mem_write(follower_buf - RAM, _pack_follower(2.0, 0.3, 0.0, (5, 1, 6, 2), 0, 0, 0))
    call(ADVANCE_CURVE, follower_buf, curve_buf,
         writable=((follower_buf, FOLLOWER_SIZE), (curve_buf, 24), (curve_buf + 36, 12)))
    f = _unpack_follower(mem, follower_buf)
    if f["atEnd"] != 1 or not math.isclose(f["t"], 1.0, abs_tol=1e-6):
        raise ValueError(f"zero-length forward step failed: {f}")

    # Near-zero nonnegative length with speed < 0 -> step = -1.0 -> clamps atStart=1, t=0.0.
    vm.mem_write(follower_buf - RAM, _pack_follower(-2.0, 0.4, 0.0, (0, 5, 1, 6), 0, 0, 0))
    call(ADVANCE_CURVE, follower_buf, curve_buf,
         writable=((follower_buf, FOLLOWER_SIZE), (curve_buf, 24), (curve_buf + 36, 12)))
    f = _unpack_follower(mem, follower_buf)
    if f["atStart"] != 1 or not math.isclose(f["t"], 0.0, abs_tol=1e-6):
        raise ValueError(f"zero-length backward step failed: {f}")

    # func_8001CDC8: orthonormal basis matrix & zero-tangent fallback branches (t < 0.5 -> 0.001f, t >= 0.5 -> 0.999f).
    vm.mem_write(follower_buf - RAM, _pack_follower(0.0, 0.5, 10.0, (5, 1, 6, 2), 0, 0, 0))
    call(ADVANCE_MATRIX, follower_buf, mat_buf, writable=((follower_buf, FOLLOWER_SIZE), (mat_buf, MAT4_SIZE)))
    rows = [mem.load(mat_buf + r * 16, "4f") for r in range(4)]
    ref_p, ref_t, _ = _bspline_reference(0.5, [graph[i][2] for i in (5, 1, 6, 2)])
    ref_u, _, _ = _bspline_reference(0.5, [graph[i][3] for i in (5, 1, 6, 2)])
    side = _unit(_cross(ref_t, ref_u))
    ortho_up = _unit(_cross(side, ref_t))
    fwd = _unit(ref_t)
    _check_vec(rows[0], (*side, 0.0), "mat.row0")
    _check_vec(rows[1], (*fwd, 0.0), "mat.row1")
    _check_vec(rows[2], (*ortho_up, 0.0), "mat.row2")
    _check_vec(rows[3], (*ref_p, 1.0), "mat.row3")

    # Zero-tangent fallback (t=0.0 < 0.5): P0==P2 -> B'(0)=0.5*(P2-P0)=0 -> re-evaluates at t=0.001f.
    cusp_low = (3, 4, 3, 7)
    vm.mem_write(follower_buf - RAM, _pack_follower(0.0, 0.0, 1.0, cusp_low, 0, 0, 0))
    call(ADVANCE_MATRIX, follower_buf, mat_buf, writable=((follower_buf, FOLLOWER_SIZE), (mat_buf, MAT4_SIZE)))
    _, tan_low, _ = _bspline_reference(0.001, [graph[i][2] for i in cusp_low])
    _check_vec(mem.load(mat_buf + 16, "3f"), _unit(tan_low), "cusp_low.fwd", tol=1e-3)

    # Zero-tangent fallback boundary (t=0.5 >= 0.5): symmetric [3,4,4,3] -> B'(0.5)=0 -> uses 0.999f (opposite of 0.001f).
    cusp_half = (3, 4, 4, 3)
    vm.mem_write(follower_buf - RAM, _pack_follower(0.0, 0.5, 1.0, cusp_half, 0, 0, 0))
    call(ADVANCE_MATRIX, follower_buf, mat_buf, writable=((follower_buf, FOLLOWER_SIZE), (mat_buf, MAT4_SIZE)))
    _, tan_half, _ = _bspline_reference(0.999, [graph[i][2] for i in cusp_half])
    _check_vec(mem.load(mat_buf + 16, "3f"), _unit(tan_half), "cusp_half.fwd", tol=1e-3)

    # Zero-tangent fallback (t=1.0 >= 0.5): P1==P3 -> B'(1)=0.5*(P3-P1)=0 -> re-evaluates at t=0.999f.
    cusp_high = (3, 4, 7, 4)
    vm.mem_write(follower_buf - RAM, _pack_follower(0.0, 1.0, 1.0, cusp_high, 0, 0, 0))
    call(ADVANCE_MATRIX, follower_buf, mat_buf, writable=((follower_buf, FOLLOWER_SIZE), (mat_buf, MAT4_SIZE)))
    _, tan_high, _ = _bspline_reference(0.999, [graph[i][2] for i in cusp_high])
    _check_vec(mem.load(mat_buf + 16, "3f"), _unit(tan_high), "cusp_high.fwd", tol=1e-3)

    # Verify basis matrices were never mutated and all guard buffers are intact.
    verify(PATH_DATA + 4, matrices_before)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"incomplete spline call graph: missing {[hex(a) for a in sorted(ROUTINES - executed)]}")
    print("MIPS cubic spline path routines passed: Cox-de Boor ref, bitmasks, forks/wraps, guards and zero-tangent fallbacks")
