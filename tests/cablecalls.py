"""Follow the tow cable through two turns and delivery of Trip to the walker."""
import struct

from linked import CallBuffers, guarded_calls
from resources import GUARD, RAM

ATTACH, ADVANCE, TRIP, DROP = 0x80087464, 0x800870E8, 0x80087060, 0x80087030
SEND, WALKER, SOUND = 0x80026744, 0x800B9180, 0x800072C0
SUBTRACT, LENGTH, ROOT = 0x8000F040, 0x8000F0A4, 0x800BE510
ROUTINES = {ATTACH, ADVANCE, TRIP, DROP, SEND, WALKER, SOUND, SUBTRACT, LENGTH, ROOT}

ACTIVE, TARGET, COUNT = 0x800E2F00, 0x800E2F04, 0x800E2F08
LAST, DIRECTION, RELEASE = 0x800E2F0C, 0x800E2F10, 0x800E2F14
POINTS, TRIPPED, FALL_TIMER = 0x8018FA78, 0x8018F370, 0x8018F7B0
MESSAGE_TIME = 0x800E2D10


def exercise(results, sections):
    tables = ((ACTIVE, 0x4C), (0x800ED800, 8))
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "tow cable", 30000, tables)
    mem = CallBuffers(vm)
    ship, walker = mem.alloc(0x25C), mem.alloc(0x248)
    health = walker + 0x1FC
    group, lists = mem.alloc(0x28), mem.alloc(8)
    kind = int.from_bytes(b"ATAT", "big")
    mem.store(walker, "I", kind)
    mem.store(walker + 0x50, "3f", 10, 0, 8)
    mem.store(group, "5I", kind, 0, 1, 0x248, walker)
    mem.store(group + 0x24, "I", WALKER)
    mem.store(lists, "2I", group, 0)
    mem.store(0x80113E00, "I", lists)
    mem.store(0x800D5B40, "f", 0)  # volume zero keeps the audio thread out of this test
    mem.store(TARGET, "I", walker)
    corners = ((44, 14.5), (-24, 14.5), (-24, -14.5), (44, -14.5))
    adjacent = POINTS + 9 * 12
    vm.mem_write(adjacent - RAM, GUARD[:12])

    def expect(address, fmt, *values):
        verify(address, struct.pack(">" + fmt, *values))

    def attach(y, height, difficulty, index):
        mem.store(0x80113DFA, "h", difficulty)
        mem.store(ship + 0x50, "3f", 44, y, height)
        mem.store(ship + 0x30, "3f", 0, 1 if y > 0 else -1, 0)
        mem.store(ACTIVE, "i", 1)
        mem.store(COUNT, "h", 0)
        mem.store(LAST, "h", -1)
        mem.store(DIRECTION, "h", -1)
        mem.store(RELEASE, "f", 0)
        vm.mem_write(POINTS - RAM, b"\xA5" * 108)
        changes = ((ACTIVE, 4), (COUNT, 2), (LAST, 2), (DIRECTION, 2), (RELEASE, 4))
        if index is not None:
            changes += ((POINTS, 12),)
        call(ATTACH, ship, writable=changes)
        if index is None:
            expect(ACTIVE, "i", 0)
            expect(COUNT, "h", 0)
            expect(RELEASE, "f", 3)
        else:
            expect(ACTIVE, "i", 1)
            expect(COUNT, "h", 1)
            expect(LAST, "h", index)
            expect(DIRECTION, "h", 0)
            expect(POINTS, "3f", *corners[index], height / 2)

    # Strict horizontal limits of 170 and 250 units. At altitude 54 attachment still works.
    attach(184.5, 54, 2, None)
    attach(184.5, 54, 1, 0)
    attach(264.5, 54, 1, None)
    attach(14.5, 54, 1, None)
    for direction, first in ((1, 0), (-1, 3)):
        attach(90 * direction, 54, 2, first)
        mem.store(health, "f", 1000)
        mem.store(TRIPPED, "h", 6)
        mem.store(FALL_TIMER, "f", 0)
        z = 27.0
        for n in range(1, 9):
            point = POINTS + 12 * n
            writable = ((point, 12), (COUNT, 2), (LAST, 2), (DIRECTION, 2))
            call(ADVANCE, ship, direction, writable=writable)
            z = (54.0 + z) / 2
            corner = (first + direction * n) % 4
            expect(COUNT, "h", n + 1)
            expect(LAST, "h", corner)
            expect(DIRECTION, "h", direction)
            expect(point, "3f", *corners[corner], z)
        # No space for a tenth point. Follow the actual message through the actor list.
        writable = ((health, 4), (ACTIVE, 4), (RELEASE, 4), (TRIPPED, 2), (FALL_TIMER, 4))
        call(ADVANCE, ship, direction, writable=writable)
        expect(health, "f", -1)
        expect(ACTIVE, "i", 0)
        expect(RELEASE, "f", 3)
        expect(TRIPPED, "h", 7)
        expect(FALL_TIMER, "f", 6)
        call(ADVANCE, ship, direction)

    attach(90, 50, 2, 0)
    call(ADVANCE, ship, 1, writable=((POINTS + 12, 12), (COUNT, 2), (LAST, 2), (DIRECTION, 2)))
    call(ADVANCE, ship, -1, writable=((ACTIVE, 4), (RELEASE, 4), (MESSAGE_TIME, 8)))
    expect(ACTIVE, "i", 0)
    expect(COUNT, "h", 2)
    expect(MESSAGE_TIME, "fi", 2, 14)
    verify(adjacent, GUARD[:12])
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"unvisited cable code {sorted(ROUTINES - executed)}")
    print("MIPS tow cable passed both directions, attachment limits, release and walker trip")
