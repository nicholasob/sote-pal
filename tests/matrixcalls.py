"""Exercise PAL fixed-matrix buffer selection, indexing and render_nodes callers."""
import math
import struct

from linked import CallBuffers, guarded_calls
from resources import GUARD, RAM

GET_MOVING_MTX = 0x80019680
GET_STATIC_MTX = 0x800196A4
MAT3_TO_FIXED = 0x800BB288
FIXED_TO_MAT4 = 0x800BB3F0
SELECT_FRAME = 0x800BB5F8
DRAW_NODE = 0x800BC6D0
SET_TRANSFORM = 0x80011378
GET_TYPE = 0x800114F8
GET_COUNT = 0x80011500
GET_CHILD = 0x80011508

ROUTINES = {
    GET_MOVING_MTX, GET_STATIC_MTX, MAT3_TO_FIXED, FIXED_TO_MAT4,
    SELECT_FRAME, DRAW_NODE, SET_TRANSFORM, GET_TYPE, GET_COUNT, GET_CHILD,
}

MOVING_BASE = 0x8013E518
STATIC_BASE = 0x8015E518
DEPTH_BASE = 0x80166518
DYNAMIC_BASE = 0x80116FA0
FRAME_BANK = 0x8013E4E9
PIC_INDEX = 0x8013E4E8
PIC_ADDRS = 0x8018D008
CUR_PIC = 0x8013E514
CUR_DYNAMIC = 0x800D5B8C
GLIST_CURSOR = 0x801945F8
SCALE_PUSHED = 0x800E90B8
MTX_DEPTH = 0x800E90BC
FRAME_COUNTER = 0x80190080

NODE_TRANSFORM = 0xD064
NODE_MOVING = 0xD065
G_MTX_PUSH_W0 = 0x01040040
G_POPMTX_W0 = 0xBD000000


def _pack_fixed(rows):
    hi, lo = [], []
    for r in rows:
        for v in r:
            fx = int(v * 65536.0) & 0xFFFFFFFF
            hi.append((fx >> 16) & 0xFFFF)
            lo.append(fx & 0xFFFF)
    return struct.pack(">16H16H", *hi, *lo)


def _check_floats(got, want, label, tol=1e-3):
    for i, (g, w) in enumerate(zip(got, want, strict=True)):
        if not math.isclose(g, w, abs_tol=tol):
            raise ValueError(f"{label}[{i}]={g} != {w}")


def exercise(results, sections):
    """Verify fixed-matrix bank indexing, dirty flags, conversion, and bounds."""
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "matrix calls", 50000, ())
    mem = CallBuffers(vm)

    # Exercise the largest observed level handles in both banks.
    # The bank stride independently establishes a moving capacity of 1024.
    mem.store(PIC_INDEX, "B", 0)
    mem.store(PIC_ADDRS, "3I", 0x803DA800, 0x803B5000, 0x8038F800)
    for bank in (0, 1):
        mem.store(FRAME_BANK, "B", bank)
        call(SELECT_FRAME, writable=((CUR_DYNAMIC, 4), (CUR_PIC, 4)))
        verify(CUR_DYNAMIC, struct.pack(">I", DYNAMIC_BASE + bank * 0x139C8))
        for idx in (0, 1, 925, 1023):
            want_m = MOVING_BASE + bank * 0x10000 + idx * 64
            if call(GET_MOVING_MTX, idx, writable=()) != want_m:
                raise ValueError(f"func_80019680(bank={bank}, idx={idx}) mismatch")
        # Indices above 116 test the inferred capacity only. The last
        # address must be one matrix short of the depth allocation.
        for idx in (0, 1, 116, 117, 511):
            want_s = DEPTH_BASE - 64 if idx == 511 else STATIC_BASE + idx * 64
            if call(GET_STATIC_MTX, idx, writable=()) != want_s:
                raise ValueError(f"func_800196A4(bank={bank}, idx={idx}) mismatch")
    slot_m0 = MOVING_BASE + 1023 * 64
    slot_m1 = MOVING_BASE + 0x10000 + 1023 * 64 # 0x8015E4D8..0x8015E517
    slot_s = STATIC_BASE + 116 * 64
    guards = (slot_m0 - 16, slot_m0 + 64, slot_m1 - 16, STATIC_BASE, slot_s - 16,
              slot_s + 64, DEPTH_BASE)
    for edge in guards:
        vm.mem_write(edge - RAM, GUARD)

    glist = mem.alloc(64 * 8)
    moving = mem.alloc(0x48)
    static = mem.alloc(0x48)
    children = mem.alloc(8)
    src_mat = mem.alloc(64)
    out_mat = mem.alloc(64)
    mem.store(FRAME_COUNTER, "i", 7)
    mem.store(SCALE_PUSHED, "h", 0)
    mem.store(MTX_DEPTH, "h", 0)

    # The converter clamps large entries and clears values close to zero.
    mem.store(moving, "HHiii", NODE_MOVING, 0x0100, 0, 0, 0)
    mem.store(moving + 0x44, "i", 1023)
    mat_in = (
        1.5, 5e-7, -5e-7, 99.0,
        0.0, -2.25, 0.5, 99.0,
        0.25, 0.0, 1.0, 99.0,
        40000.0, -50000.0, 12.75, 99.0,
    )
    mem.store(src_mat, "16f", *mat_in)
    call(SET_TRANSFORM, moving, src_mat, writable=((moving + 2, 2), (moving + 0x14, 48)))
    verify(moving + 2, struct.pack(">H", 0x0103))

    want_rows = (
        (1.5, 0.0, 0.0, 0.0),
        (0.0, -2.25, 0.5, 0.0),
        (0.25, 0.0, 1.0, 0.0),
        (32000.0, -32000.0, 12.75, 1.0),
    )
    want_fixed = _pack_fixed(want_rows)

    def update(node, bank, slot, flags):
        mem.store(FRAME_BANK, "B", bank)
        mem.store(GLIST_CURSOR, "I", glist)
        call(DRAW_NODE, node, writable=(
            (node + 2, 2), (slot, 64), (MTX_DEPTH, 2), (GLIST_CURSOR, 4), (glist, 16),
        ))
        verify(node + 2, struct.pack(">H", flags))
        verify(slot, want_fixed)
        verify(glist, struct.pack(">4I", G_MTX_PUSH_W0, slot, G_POPMTX_W0, 0))
        verify(GLIST_CURSOR, struct.pack(">I", glist + 16))
        verify(MTX_DEPTH, struct.pack(">h", 0))

    # Drawing each moving bank clears its own dirty bit.
    update(moving, 0, slot_m0, 0x0101)
    call(FIXED_TO_MAT4, out_mat, slot_m0, writable=((out_mat, 64),))
    _check_floats(mem.load(out_mat, "16f"), [v for r in want_rows for v in r], "fixed_to_mat4")
    update(moving, 1, slot_m1, 0x0100)

    # With both bits clear a change to the input alone must leave the slot intact.
    mem.store(FRAME_BANK, "B", 0)
    mem.store(moving + 0x14, "f", 9.0)
    mem.store(GLIST_CURSOR, "I", glist)
    call(DRAW_NODE, moving, writable=((MTX_DEPTH, 2), (GLIST_CURSOR, 4), (glist, 16)))
    verify(slot_m0, want_fixed)
    verify(glist, struct.pack(">4I", G_MTX_PUSH_W0, slot_m0, G_POPMTX_W0, 0))

    # Static nodes use one slot and clear bit zero in either bank.
    mem.store(static, "HHiii", NODE_TRANSFORM, 0x0100, 0, 0, 0)
    mem.store(static + 0x44, "i", 116)
    call(SET_TRANSFORM, static, src_mat, writable=((static + 2, 2), (static + 0x14, 48)))
    verify(static + 2, struct.pack(">H", 0x0103))
    update(static, 1, slot_s, 0x0102)

    # Draw a moving parent and its static child with clean flags.
    mem.store(moving + 0x0C, "iI", 1, children)
    mem.store(children, "I", static)
    mem.store(FRAME_BANK, "B", 0)
    mem.store(GLIST_CURSOR, "I", glist)
    call(DRAW_NODE, moving, writable=((MTX_DEPTH, 2), (GLIST_CURSOR, 4), (glist, 32)))
    verify(glist, struct.pack(">8I", G_MTX_PUSH_W0, slot_m0, G_MTX_PUSH_W0, slot_s, G_POPMTX_W0, 0, G_POPMTX_W0, 0))
    verify(MTX_DEPTH, struct.pack(">h", 0))

    # The depth limit suppresses the node matrix. The scale matrix is still popped.
    mem.store(moving + 0x0C, "i", 0)
    mem.store(SCALE_PUSHED, "h", 1)
    mem.store(MTX_DEPTH, "h", 9)
    mem.store(GLIST_CURSOR, "I", glist)
    call(DRAW_NODE, moving, writable=((SCALE_PUSHED, 2), (MTX_DEPTH, 2), (GLIST_CURSOR, 4), (glist, 8)))
    verify(glist, struct.pack(">2I", G_POPMTX_W0, 0))
    verify(SCALE_PUSHED, struct.pack(">h", 0))
    verify(MTX_DEPTH, struct.pack(">h", 9))

    for edge in guards:
        verify(edge, GUARD)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"matrixcalls missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print("MIPS node matrices passed for both banks, dirty flags, conversion and depth")
