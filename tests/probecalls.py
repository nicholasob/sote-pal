"""Exercise probe waypoint choice, turn state, hover and ground height together."""
import math
import struct

from linked import CallBuffers, guarded_calls

UPDATE = 0x80084860
TERRAIN, COUNT, SEEDED = 0x800DDCE0, 0x800DDCE4, 0x800E7F9C
DT, SEED = 0x80190068, 0x80190084
OFF, WAIT, MOVE, AIM, FIRE, FALL, GONE = range(7)
NOT_MOVED, LARGE, DEAD = 1, 8, 0x20
ROUTINES = {
    UPDATE, 0x800823B4, 0x800829C0, 0x800B9750,
    0x8000EF4C, 0x8000EF6C, 0x8000F074, 0x8000F0A4, 0x8000F1E0, 0x8000F240, 0x8000F2C8,
    0x8000F2F4, 0x800BE510, 0x8000F35C, 0x8000F380, 0x800108D8, 0x80010AF8, 0x80010B54,
    0x8000EA00, 0x800C00A0, 0x800C0210, 0x80011378, 0x800201F4, 0x8001FF58, 0x8001F860,
}


def exercise(results, sections):
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "probe", 200000,
                                               ((0x800ED74C, 12),))
    mem = CallBuffers(vm)
    ground = mem.alloc(0x11C80)
    # The first cell is planar, with height 12.5 at (5, 5).
    mem.store(ground, "h2x6fh2x", -1, 100.0, 0.0, 100.0, 0.0, 10.0, 10.0, 0)
    for idx, z in ((0, 10), (70, 14), (1, 11), (71, 15)):
        mem.store(ground + 0x20 + 4 * idx, "f", z)
    mem.store(TERRAIN, "I", ground)
    mem.store(DT, "d", 0.05)
    mem.store(SEEDED, "B", 1)
    target = mem.alloc(0x70)
    mem.store(target, "4s", b"Spdr")
    mem.store(target + 0x20, "16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 20, 30, 14, 1)
    mem.store(target + 0x68, "ff", 0, 6)

    def test(state, index=0, reach=4, *, options=0, flags=0, arrive=None, z=20, ground_on=True,
             timer=10, angle=0, aim=False, nodes=True, expect=None):
        p, head, shadow = mem.alloc(0x214), mem.alloc(0x44), mem.alloc(0x44)
        for node in (head, shadow):
            mem.store(node, "HH", 0xD064, 0x0100)
        mem.store(COUNT, "I", int(ground_on))
        # For these seeds the absolute value of the next signed RNG result,
        # scaled by 3 / 2**31, selects slot 0, 1 or 2 respectively.
        seed = 0 if arrive is None else arrive
        mem.store(SEED, "I", seed)
        mem.store(p, "4shh6f", b"PRBT", 1, flags, 5, 5, z, 10, 0, 0)
        mem.store(p + 0x60, "f", -5 if arrive is not None else 5)
        mem.store(p + 0xF4, "I", head if nodes else 0)
        mem.store(p + 0x13C, "3I", shadow if nodes else 0, options, target if aim else 0)
        mem.store(p + 0x15C, "f", 30)
        mem.store(p + 0x174, "4f", 40, 0, 1, 0)
        mem.store(p + 0x188, "2i", state, 50)
        mem.store(p + 0x198, "fif", 0.5, timer, angle)
        mem.store(p + 0x1A8, "10fi", 25, 5, 20.5, 5, 15, 20.5, 5, 5, 30.5, reach, index)
        early = state == OFF or (options & NOT_MOVED and state not in (FALL, GONE))
        outputs = [] if early and not options & LARGE else [(p, 0x214)]
        if not early and nodes:
            outputs.append((head, 0x44))
            if state in (WAIT, MOVE, AIM, FIRE):
                outputs.append((shadow, 0x44))
        if arrive is not None:
            outputs.append((SEED, 4))
        call(UPDATE, p, writable=outputs)
        if early:
            if options & LARGE:
                verify(p + 0xB0, mem.read(p + 0x20, 64))
                verify(p + 0xE0, struct.pack(">3f", 5, 5, z))
            return

        verify(p + 0x138, struct.pack(">f", z - (12.5 if ground_on else 0)))
        verify(p + 0x19C, struct.pack(">i", timer - 1 or 28))
        turn = angle + (5 if timer >= 15 else -5)
        turn += 360 if turn < -180 else -360 if turn > 180 else 0
        verify(p + 0x1A0, struct.pack(">f", turn))
        if arrive is not None:
            verify(SEED, struct.pack(">I", (seed * 1103515245 + 12345) & 0xFFFFFFFF))
            verify(p + 0x60, struct.pack(">f", 5))
        verify(p + 0x188, struct.pack(">ii", state, 50) if arrive is None else struct.pack(">ii", WAIT, 240))
        verify(p + 0x1D0, struct.pack(">i", index if arrive is None else arrive))
        pos = mem.load(p + 8, "3f")
        goal = expect or (5, 5, z + 0.5)
        if not all(math.isclose(a, b, abs_tol=0.00001) for a, b in zip(pos, goal)):
            raise ValueError(f"probe state {state} toward slot {index} reached {pos}, expected {goal}")
        verify(p + 0x50, struct.pack(">3f", *pos))

    test(OFF)
    test(MOVE, options=NOT_MOVED)
    test(MOVE, options=LARGE | NOT_MOVED)
    test(WAIT, 1, aim=True, timer=15, angle=178)
    test(MOVE, 2, flags=DEAD, timer=1, angle=-178, ground_on=False)
    test(MOVE, expect=(7, 5, 20.5))
    test(MOVE, 1, 10, expect=(5, 7, 20.5))  # Exactly at reach, still moves.
    test(AIM, 2, nodes=False, expect=(5, 5, 22.5))
    test(MOVE, 1, 12, arrive=0)
    test(MOVE, 0, 25, arrive=1)
    test(MOVE, 1, 12, arrive=2)
    test(FIRE, 2, z=30, arrive=0)  # Exact arrival, same X and Y.
    test(FALL, 2, expect=(5, 5, 21.85))
    test(FALL, 1, options=NOT_MOVED, expect=(5, 7, 20.5))
    test(GONE, options=NOT_MOVED, flags=DEAD)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"probe missed {sorted(hex(a) for a in ROUTINES - executed)}")
    print("MIPS probe passed three waypoints, reach boundary, seeded choices, hover and state guards")
