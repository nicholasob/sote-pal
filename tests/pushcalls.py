"""Exercise the compiled push history ring buffer and opposing-velocity removal."""
import math
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

RECORD_PUSH = 0x800756F8        # func_800756F8 (src/human_update.c)
REMOVE_PUSH = 0x80075750        # func_80075750 (src/human_update.c)
VEC3_DOT = 0x8000F074           # src/geometry.c
VEC3_LENGTH = 0x8000F0A4        # src/geometry.c
VEC3_NORMALIZE = 0x8000F1E0     # src/geometry.c
VEC3_ADD_SCALED = 0x8000F2F4    # src/geometry.c
SQRT_FLOAT = 0x800BE510         # sqrtf
ROUTINES = {
    RECORD_PUSH, REMOVE_PUSH,
    VEC3_DOT, VEC3_LENGTH, VEC3_NORMALIZE, VEC3_ADD_SCALED, SQRT_FLOAT,
}

LAST_START = 0x800E28EC         # Prop *D_800E28EC (4 B before D_800E28F0)
PUSHES = 0x800E28F0             # Vec3 D_800E28F0[5] (60 B)
AFTER_PUSHES = 0x800E292C       # two 1.0 words beyond the exclusive limit
PUSH_INDEX = 0x800E2934         # int D_800E2934 (4 B in src/human_update.c)
LATE_STATICS = 0x800E2938       # 12 B statics after D_800E2934
PUSH_COUNT = 5

PRE_SENTINEL = bytes.fromhex("A1B2C3D4")
LIMIT_SENTINEL = bytes.fromhex("A55AC33C9669E11E")
POST_SENTINEL = bytes.fromhex("D1D2D3D4E1E2E3E4F1F2F3F4")


def _norm(v):
    length = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    if length >= 0.0001:
        return (v[0] / length, v[1] / length, v[2] / length)
    return v


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _ref_remove(slots, direction):
    """Independent Python numerical reference for func_80075750."""
    sx = sy = sz = 0.0
    valid = 0
    for x, y, z in slots:
        cz = 0.0 if z > 0.0 else z
        if x * x + y * y + cz * cz >= 0.0025:
            nx, ny, nz = _norm((x, y, cz))
            sx += nx
            sy += ny
            sz += nz
            valid += 1
    heading = _norm(direction)
    if valid == 0:
        return direction, False, None
    normal = _norm((sx / valid, sy / valid, sz / valid))
    if _dot(heading, normal) < 0.0:
        proj = _dot(normal, direction)
        out = (direction[0] - proj * normal[0],
               direction[1] - proj * normal[1],
               direction[2] - proj * normal[2])
        return out, True, normal
    return direction, False, normal


def exercise(results, sections):
    vm, call, verify, executed = guarded_calls(
        results, sections, ROUTINES, "pushcalls", 50000, ((LAST_START, 88),)
    )
    # Check the original values and then guard both ends of the five-slot ring.
    verify(LAST_START, bytes(4))
    verify(PUSHES, bytes(60))
    verify(AFTER_PUSHES, struct.pack(">2f", 1.0, 1.0))
    verify(PUSH_INDEX, bytes(4))
    verify(LATE_STATICS, bytes(12))
    vm.mem_write(LAST_START - RAM, PRE_SENTINEL)
    vm.mem_write(AFTER_PUSHES - RAM, LIMIT_SENTINEL)
    vm.mem_write(LATE_STATICS - RAM, POST_SENTINEL)

    buf = CallBuffers(vm)
    push_arg = buf.alloc(12)
    dir_arg = buf.alloc(12)
    slots = [(0.0, 0.0, 0.0)] * PUSH_COUNT
    cursor = 0

    def push(vec):
        nonlocal cursor
        buf.store(push_arg, "3f", *vec)
        slot_addr = PUSHES + cursor * 12
        call(RECORD_PUSH, push_arg, writable=((slot_addr, 12), (PUSH_INDEX, 4)))
        slots[cursor] = vec
        cursor = (cursor + 1) % PUSH_COUNT
        verify(slot_addr, struct.pack(">3f", *vec))
        verify(PUSH_INDEX, struct.pack(">i", cursor))

    def check_dir(direction, label):
        want, changed, normal = _ref_remove(slots, direction)
        buf.store(dir_arg, "3f", *direction)
        call(REMOVE_PUSH, 0, dir_arg, writable=((dir_arg, 12),) if changed else ())
        got = buf.load(dir_arg, "3f")
        if not changed:
            if got != direction:
                raise ValueError(f"{label}: expected unchanged {direction}, got {got}")
            return
        if not all(math.isclose(a, b, rel_tol=0, abs_tol=1e-5) for a, b in zip(got, want)):
            raise ValueError(f"{label}: got {got}, expected {want}")
        if not abs(_dot(got, normal)) <= 1e-5:
            raise ValueError(f"{label}: residual normal component {_dot(got, normal)}")

    # Initial empty buffer leaves direction untouched.
    check_dir((-2.5, 3.0, -1.0), "initial empty")

    # The first five samples are too small after clamping upward pushes.
    for vec in ((0.049, 0.0, 0.0), (0.0, 0.0, 5.0), (0.03, 0.03, 2.0), (0.0, 0.0, 0.0), (0.0, 0.049, 0.0)):
        push(vec)
    check_dir((-4.0, 2.0, -1.0), "all small or clamped")

    # The sixth push wraps to slot zero and clears the length threshold.
    push((0.051, 0.0, 0.0))
    check_dir((-4.0, 2.0, -1.0), "threshold opposing")
    check_dir((4.0, 2.0, -1.0), "threshold parallel")
    check_dir((0.0, 2.0, -1.0), "threshold orthogonal")

    # Cancelling pushes (+3,0,0) and (-3,0,0) yield zero normal -> untouched.
    for vec in ((3.0, 0.0, 0.0), (-3.0, 0.0, 0.0), (0.0, 0.0, 4.0), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)):
        push(vec)
    check_dir((-2.0, 1.0, -1.0), "cancelling pushes")

    # Unequal magnitudes (50:1), maxUp clamping, negative z preservation, and asymmetric weighting (2:1:1).
    for vec in ((10.0, 0.0, 7.0), (0.0, 0.2, 0.0), (0.0, 0.0, -3.0), (10.0, 0.0, 0.0), (0.02, 0.02, 9.0)):
        push(vec)
    check_dir((-3.0, -2.0, 4.0), "weighted opposing")
    check_dir((3.0, 2.0, -1.0), "weighted parallel")
    check_dir((0.0, 0.0, 0.0), "zero direction")

    verify(LAST_START, PRE_SENTINEL)
    verify(AFTER_PUSHES, LIMIT_SENTINEL)
    verify(LATE_STATICS, POST_SENTINEL)
    buf.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"incomplete pushcalls graph: {sorted(hex(a) for a in ROUTINES ^ executed)}")
    print("MIPS push history passed wraparound, clamping, cancellation and velocity projection")
