"""Run the linked boss task table and all five callbacks with synthetic actors."""
import math
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM

SORT, INIT, DISPATCH = 0x800052B4, 0x8000537C, 0x8000547C
TABLE, ALIGN_COS = 0x800D1190, 0x800EBAF4
HANDLERS = (0, 0x8003E990, 0x8003EB44, 0x8003EB54, 0x8003EBB4, 0x8003ECBC)
ROUTINES = {
    SORT, INIT, DISPATCH, *HANDLERS[1:],
    0x800049E0, 0x800105F8, 0x80010B54, 0x800108D8,  # aim and pose
    0x8000EA00, 0x8000EA60, 0x8000EC58, 0x8000EC80,  # angles
    0x8000EF4C, 0x8000EF6C, 0x8000F074, 0x8000F0A4, 0x8000F1E0,  # vectors
    0x800BE510, 0x800C00A0, 0x800C0210,  # square root, cosine and sine
}
ACTIVE, DEAD, LOW = 0x8000, 0x20, -255


def yaw_matrix(degrees):
    rad = math.radians(degrees)
    s, c = math.sin(rad), math.cos(rad)
    return (c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)


def exercise(results, sections):
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "boss tasks", 80000,
                                               ((TABLE, 24), (ALIGN_COS, 4)))
    mem = CallBuffers(vm)
    store = mem.store

    def expect(address, fmt, *values):
        verify(address, struct.pack(">" + fmt, *values))

    expect(TABLE, "6I", *HANDLERS)
    expect(ALIGN_COS, "f", 0.99939)
    boss, target = mem.alloc(0x7C8), mem.alloc(0x70)
    tasks = boss + 0x5F8
    order, total, clock, goal = tasks + 0xB0, tasks + 0xC0, tasks + 0xC8, tasks + 0xCC
    store(boss + 0x20, "16f", *yaw_matrix(0))
    store(boss + 0x5C8, "I", target)
    store(target + 0x20, "16f", *yaw_matrix(0))
    store(target + 0x50, "3f", 20, 30, 40)

    def slot(i):
        return tasks + i * 0x2C

    def put(i, kind, priority, flags=ACTIVE, interval=0, last=0, active=0, turn=0):
        store(slot(i), "5f3i2fi", active, turn, 0, 0, 0, kind, priority, priority, interval, last, flags)

    def sort(before, after):
        store(order, "4H", *before)
        call(SORT, tasks, writable=((order, 8),))
        expect(order, "4H", *after)

    def tick(dt, expected, stamped=(), extra=()):
        before, = mem.load(clock, "f")
        limit, = mem.load(total + 4, "i")
        elapsed, = struct.unpack(">I", struct.pack(">f", dt))
        writes = ((order, 8), (total, 4), (clock, 4)) + tuple((slot(i) + 0x24, 4) for i in stamped)
        call(DISPATCH, boss, tasks, elapsed, writable=writes + extra)
        expect(total, "2if", expected, limit, before + dt)
        for i in stamped:
            expect(slot(i) + 0x24, "f", before + dt)

    vm.mem_write(tasks - RAM, b"\xA5" * 0xF0)
    call(INIT, tasks, writable=((tasks, 0xF0),))
    expect(order, "4H4i10f", 0, 1, 2, 3, 0xFFFF, LOW, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0)
    for i in range(4):
        expect(slot(i), "5f3i2fi", 0, 0, 0, 0, 0, 0, LOW, LOW, 0, 0, 0)

    # Descending insertion sort preserves the prior order on a tie.
    put(0, 2, 10)
    put(1, 4, 50)
    put(2, 3, 25)
    sort(range(4), (1, 2, 0, 3))
    put(0, 0, LOW, flags=0)
    put(1, 3, 25)
    put(2, 4, 50)
    put(3, 2, 10, flags=0)
    sort(range(4), (2, 1, 3, 0))
    for i, kind in enumerate((2, 5, 4, 3)):
        put(i, kind, 20)
    sort((3, 1, 2, 0), (3, 1, 2, 0))

    # A zero limit still advances time, resets the total and sorts.
    for i, priority in enumerate((10, 40, 30, 20)):
        put(i, 3, priority)
    store(order, "4H", *range(4))
    store(total, "i", 99)
    tick(0.5, 0)
    expect(order, "4H", 1, 2, 3, 0)

    store(tasks + 0xB8, "4i", 15, 10, 0, 100)
    put(0, 3, 50, 1)                         # inactive
    put(1, 3, 5, ACTIVE | 1)                  # below minimum priority
    put(2, 3, 40, ACTIVE | 16)                # masked out
    put(3, 3, 30, ACTIVE | 1, 1, 0.5)         # not due
    store(order, "4H", 0, 2, 3, 1)
    tick(0.5, 0)
    expect(goal, "3f", 0, 0, 0)

    # Zero skips the timestamp. Kind 6 skips the callback but records the time.
    put(0, 0, 50, ACTIVE | 1)
    put(1, 6, 40, ACTIVE | 1, 0.25, 0.5)
    put(2, 0, LOW, flags=0)
    put(3, 0, LOW, flags=0)
    store(order, "4H", *range(4))
    tick(0.25, 0, (1,))

    # At exactly the interval boundary, kinds 2 and 5 consume no budget.
    store(tasks + 0xB8, "4i", 0xFFFF, 0, 0, 5)
    for i, kind in enumerate((2, 5, 3, 4)):
        put(i, kind, 40 - 10 * i, interval=0.25, last=1.25)
    tick(0.25, 5, (0, 1, 2), ((goal, 12),))
    expect(goal, "3f", 20, 30, 40)

    store(boss + 6, "h", DEAD)
    store(target + 0x50, "3f", 77, 88, 99)
    store(total + 4, "i", 10)
    put(0, 3, 40)
    put(1, 4, 30)
    put(2, 0, LOW, flags=0)
    put(3, 0, LOW, flags=0)
    tick(0.5, 0, (0, 1))
    store(boss + 6, "h", 0)
    tick(0.5, 10, (0, 1), ((goal, 12),))
    expect(goal, "3f", 77, 88, 99)

    # The turn callback is inactive at zero. State 7 spends five without turning.
    put(0, 1, 50, turn=15)
    put(1, 0, LOW, flags=0)
    tick(0.5, 0, (0,))
    store(boss + 0x584, "i", 7)
    put(0, 1, 50, active=1, turn=15)
    tick(0.5, 5, (0,))
    store(boss + 0x584, "i", 0)
    turn_writes = ((boss + 8, 24), (boss + 0x20, 64), (boss + 0x5C8, 48))
    for initial, x, y, want in ((0, -100, 0, 15), (0, 100, 0, -15), (175, 100, 0, -170),
                                 (-175, -100, 0, 170), (0, -1, 100, math.degrees(math.atan2(1, 100)))):
        store(boss + 0x20, "16f", *yaw_matrix(initial))
        store(target + 0x50, "3f", x, y, 0)
        tick(0.5, 5, (0,), turn_writes)
        heading, = mem.load(boss + 0x14, "f")
        if not math.isclose(heading, want, abs_tol=0.05):
            raise ValueError(f"task turn from {initial} to {heading}, expected {want}")
    if not mem.load(boss + 0x5E4, "f")[0] >= 0.9999:
        raise ValueError("the last turn should face the target")

    # The changed priority affects the following tick.
    store(total + 4, "i", 5)
    put(0, 4, 5)
    put(1, 3, 90)
    store(target + 0x50, "3f", 11, 22, 33)
    tick(0.5, 5, (0,))
    expect(order, "4H", 1, 0, 2, 3)
    tick(0.5, 5, (1,), ((goal, 12),))
    expect(goal, "3f", 11, 22, 33)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"boss tasks missed {ROUTINES - executed}")
    print("MIPS boss tasks passed initialization, priority, timing, budget and all five handlers")
