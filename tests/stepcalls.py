"""Exercise PAL camera dolly step interpreter (func_80061860), camera move, and actor dispatch."""
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

CAMERA_MOVE = 0x8000987C
MAT4_COPY = 0x8000F380
FIND_ACTOR = 0x800265F0
SEND_MSG = 0x80026744
BROADCAST_MSG = 0x800267BC
DOLLY_STEPS = 0x80061860
DOLLY_HANDLER = 0x800636C4

ROUTINES = {
    CAMERA_MOVE, MAT4_COPY, FIND_ACTOR, SEND_MSG, BROADCAST_MSG,
    DOLLY_STEPS, DOLLY_HANDLER,
}

SWITCH_TABLE = 0x800EC890
CAMERAS_PTR = 0x800D1380
CAMERA_INDEX = 0x800D1388
CAMERA_MOVE_STATE = 0x80112D20
ACTOR_LISTS = 0x80113E00
FRAME_DT = 0x80190068

DOLLY_SIZE = 0x26C
STEP_BASE = 0xAC
STEP_STRIDE = 0x1C
STEP_SLOTS = 16
CAMERA_SIZE = 0x80

KIND_DOLY = 0x446F6C79
MSG_DIST = 0x64697374
MSG_SKIP = 0x534B4950

STEP_WAIT = 0
STEP_WAIT_NEAR = 1
STEP_WAIT_FAR = 2
STEP_CAMERA = 3
STEP_SEND = 4
STEP_JUMP = 5
STEP_END = 6

DOLLY_FLAG_STEPS = 0x20


def _f32(val):
    return struct.unpack(">I", struct.pack(">f", val))[0]


def exercise(results, sections):
    """Verify func_80061860 step interpreter, 16-slot 0x26C boundary, camera, and dispatch."""
    vm, call, verify, executed = guarded_calls(
        results, sections, ROUTINES, "step calls", 80000, ((SWITCH_TABLE, 28),)
    )
    mem = CallBuffers(vm)

    doly_arr = mem.alloc(2 * DOLLY_SIZE)
    doly0, doly1 = doly_arr, doly_arr + DOLLY_SIZE
    target = mem.alloc(0x60)
    cams = mem.alloc(3 * CAMERA_SIZE)
    cam0, cam1, cam2 = cams, cams + CAMERA_SIZE, cams + 2 * CAMERA_SIZE

    list_doly = mem.alloc(0x28)
    ptrs = mem.alloc(8)

    def step(slot, kind, number=0, *, actor_kind=0, message=0, unk10=0, value=0, owner=doly0):
        if not 0 <= slot < STEP_SLOTS:
            raise ValueError(f"no step {slot}")
        word = _f32(value) if isinstance(value, float) else value
        mem.store(owner + STEP_BASE + slot * STEP_STRIDE, "Hh6I",
                  kind, number, 0, actor_kind, message, unk10, word, 0)

    mem.store(list_doly, "5I", KIND_DOLY, 0, 2, DOLLY_SIZE, doly_arr)
    mem.store(list_doly + 0x24, "I", DOLLY_HANDLER)
    mem.store(ptrs, "2I", list_doly, 0)
    mem.store(ACTOR_LISTS, "I", ptrs)

    mem.store(doly0, "Ihh", KIND_DOLY, 0, 0)
    mem.store(doly0 + 0x08, "3f", 1.0, 2.0, 3.0)
    mem.store(doly0 + 0x50, "3f", 1.0, 2.0, 3.0)
    mem.store(doly0 + 0x60, "I", target)
    mem.store(doly0 + 0x68, "3f", 5.0, 6.0, 7.0)
    mem.store(doly0 + 0x80, "2f", -1.0, -2.0)

    mem.store(doly1, "Ihh", KIND_DOLY, 1, 0)
    mem.store(doly1 + 0x08, "3f", 10.0, 20.0, 30.0)
    mem.store(doly1 + 0x50, "3f", 10.0, 20.0, 30.0)
    mem.store(doly1 + 0x64, "I", 0)
    mem.store(doly1 + 0x68, "3f", 40.0, 50.0, 60.0)
    mem.store(doly1 + 0x80, "2f", 77.0, 88.0)
    step(0, STEP_CAMERA, number=1, value=9.0, owner=doly1)
    doly1_initial = mem.read(doly1, DOLLY_SIZE)

    mem.store(target + 0x50, "3f", 4.0, 6.0, 15.0)

    cam0_mat = tuple(float(i + 1) for i in range(16))
    mem.store(cam0, "IhhI", 1, 2, 0, doly0)
    mem.store(cam0 + 0x0C, "hHI", 1, 0, target)
    mem.store(cam0 + 0x14, "16f", *cam0_mat)
    mem.store(cam1, "IhhI", 0, 0, 0, 0)
    mem.store(cam2, "IhhI", 0, 3, 0, doly0)
    mem.store(cam2 + 0x0C, "hHI", 2, 0, target)
    mem.store(CAMERAS_PTR, "I", cams)
    mem.store(CAMERA_INDEX, "i", 0)
    mem.store(FRAME_DT, "d", 0.25)

    # With all the other bits set, the disabled dolly must stay untouched.

    mem.store(doly0 + 0x64, "I", 0xFFFFFFDF)
    mem.store(doly0 + 0xA4, "if", 0, 0.0)
    step(0, STEP_WAIT, value=0.5)
    call(DOLLY_STEPS, doly0, writable=())
    verify(doly0 + 0xA4, struct.pack(">if", 0, 0.0))

    mem.store(doly0 + 0x64, "I", DOLLY_FLAG_STEPS)
    # The target is 169 units away in squared 3D distance, 25 in the XY plane.
    step(1, STEP_WAIT, value=0.1)
    step(2, STEP_WAIT_NEAR, value=169.0)
    step(3, STEP_WAIT_NEAR, value=0.0)
    step(4, STEP_WAIT_FAR, value=169.0)
    step(5, STEP_WAIT_FAR, value=200.0)
    # The second camera change arrives while the first is still active.
    step(7, STEP_CAMERA, number=1, value=2.0)
    step(8, STEP_SEND, number=99, actor_kind=KIND_DOLY, message=MSG_DIST)
    step(9, STEP_SEND, number=0, actor_kind=KIND_DOLY, message=MSG_DIST,
         unk10=_f32(12.5), value=34.25)
    step(10, STEP_SEND, number=-1, actor_kind=KIND_DOLY, message=MSG_SKIP,
         unk10=_f32(3.0))
    step(11, STEP_WAIT_NEAR, value=161.0)
    # A jump increments the destination. Slot 14 would alter the other dolly.
    step(12, STEP_JUMP, number=14)
    step(14, STEP_SEND, number=1, actor_kind=KIND_DOLY, message=MSG_DIST,
         unk10=_f32(999.0), value=999.0)
    step(15, STEP_JUMP, number=-1)

    # Each call adds 0.25 seconds. Equality waits and advancing discards the excess.
    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA8, 4),))
    verify(doly0 + 0xA4, struct.pack(">if", 0, 0.25))
    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA8, 4),))
    verify(doly0 + 0xA4, struct.pack(">if", 0, 0.5))

    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA4, 8),))
    verify(doly0 + 0xA4, struct.pack(">if", 1, 0.0))

    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA4, 8),))
    verify(doly0 + 0xA4, struct.pack(">if", 2, 0.0))

    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA8, 4),))
    verify(doly0 + 0xA4, struct.pack(">if", 2, 0.25))
    step(2, STEP_WAIT_NEAR, value=170.0)
    mem.store(doly0 + 0x60, "I", target)
    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA4, 8),))
    verify(doly0 + 0xA4, struct.pack(">if", 3, 0.0))
    mem.store(doly0 + 0x60, "I", 0)
    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA8, 4),))
    verify(doly0 + 0xA4, struct.pack(">if", 3, 0.25))
    step(3, STEP_WAIT_NEAR, value=0.5)
    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA4, 8),))
    verify(doly0 + 0xA4, struct.pack(">if", 4, 0.0))

    mem.store(doly0 + 0x60, "I", target)
    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA8, 4),))
    verify(doly0 + 0xA4, struct.pack(">if", 4, 0.25))
    step(4, STEP_WAIT_FAR, value=168.0)
    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA4, 8),))
    verify(doly0 + 0xA4, struct.pack(">if", 5, 0.0))
    mem.store(doly0 + 0x60, "I", 0)
    step(5, STEP_WAIT_FAR, value=0.0)
    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA8, 4),))
    verify(doly0 + 0xA4, struct.pack(">if", 5, 0.25))

    step(5, STEP_WAIT_FAR, value=-0.5)
    step(6, STEP_WAIT, value=0.5)
    call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA4, 8),))
    verify(doly0 + 0xA4, struct.pack(">if", 6, 0.0))

    mem.store(doly0 + 0x60, "I", target)
    # The broadcast moves X by 3. Distance squared falls to 160 before slot 11.
    step(6, STEP_CAMERA, number=2, value=1.5)
    chain_writable = (
        (doly0 + 0xA4, 8),
        (cam2, 4), (CAMERA_INDEX, 4),
        (CAMERA_MOVE_STATE + 0x04, 4), (CAMERA_MOVE_STATE + 0x20, 8),
        (CAMERA_MOVE_STATE + 0x28, 64), (CAMERA_MOVE_STATE + 0x80, 2), (CAMERA_MOVE_STATE + 0x84, 4),
        (doly0 + 0x80, 8),
        (doly0 + 0x08, 4), (doly0 + 0x50, 4), (doly0 + 0x68, 4),
        (doly1 + 0x08, 4), (doly1 + 0x50, 4), (doly1 + 0x68, 4),
    )
    call(DOLLY_STEPS, doly0, writable=chain_writable)

    verify(doly0 + 0xA4, struct.pack(">if", 0, 0.0))
    verify(cam2, struct.pack(">I", 1))
    verify(cam1, struct.pack(">I", 0))
    verify(CAMERA_INDEX, struct.pack(">i", -1))
    verify(CAMERA_MOVE_STATE + 0x04, struct.pack(">hh", 0, 2))
    verify(CAMERA_MOVE_STATE + 0x20, struct.pack(">2f", 0.0, 1.5))
    verify(CAMERA_MOVE_STATE + 0x28, struct.pack(">16f", *cam0_mat))
    verify(CAMERA_MOVE_STATE + 0x80, struct.pack(">h", 1))
    verify(CAMERA_MOVE_STATE + 0x84, struct.pack(">I", target))
    verify(doly0 + 0x80, struct.pack(">2f", 12.5, 34.25))
    verify(doly1 + 0x80, struct.pack(">2f", 77.0, 88.0))
    verify(doly0 + 0x08, struct.pack(">f", 4.0))
    verify(doly0 + 0x50, struct.pack(">f", 4.0))
    verify(doly0 + 0x68, struct.pack(">f", 8.0))
    verify(doly1 + 0x08, struct.pack(">f", 13.0))
    verify(doly1 + 0x50, struct.pack(">f", 13.0))
    verify(doly1 + 0x68, struct.pack(">f", 43.0))

    # All terminal kinds must leave the following 0x26C record intact.
    vm.mem_write(doly1 - RAM, doly1_initial)
    for term_kind in (STEP_END, 7, 0xFFFF):
        mem.store(doly0 + 0xA4, "if", 12, 0.0)
        step(15, term_kind)
        call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA4, 8),))
        verify(doly0 + 0xA4, struct.pack(">if", 15, 0.0))
        call(DOLLY_STEPS, doly0, writable=((doly0 + 0xA8, 4),))
        verify(doly0 + 0xA4, struct.pack(">if", 15, 0.25))
        verify(doly1, doly1_initial)

    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"stepcalls missed routines: {sorted(hex(a) for a in ROUTINES - executed)}")
    print("MIPS camera script passed (16 slots, waits, jumps, camera changes and actor messages)")
