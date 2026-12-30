"""Exercise the compiled PAL display-list setup. Stop before any hardware submission."""
import struct

from linked import CallBuffers, guarded_calls

INIT, SEGMENT, LIGHTS = 0x800BBDD8, 0x800BB648, 0x800BB848
SET_FOG, PHYSICAL, TO_FLOAT, PREPARE = 0x800BBBA8, 0x800BEBC0, 0x800CB5E8, 0x800BB670
ROUTINES = {INIT, SEGMENT, LIGHTS, SET_FOG, PHYSICAL, TO_FLOAT, PREPARE}

FRAME, CURSOR, DEPTH = 0x800D5B8C, 0x801945F8, 0x8018D000
PACKET, AMBIENT, DIFFUSE, DIRECTION = 0x800E8F10, 0x800E8F2C, 0x800E8F34, 0x800E8F44
FOG_NEAR, FOG_FAR, FOG_RGB, LOCKED = 0x800E8F58, 0x800E8F5C, 0x80194600, 0x80194608
VIEWPORT, SETUP_SP, SETUP_DP = 0x800E8F60, 0x800E8F70, 0x800E8F90
TASK, TASK_PTR, SCALE = 0x800E9038, 0x80194610, 0x800E9078


def setup_commands(frame, depth, norm, *, lighting=True, fog=False, dither=True):
    """Expected setup for the 320 by 240 viewport in the frame and boot tests."""
    # opcode, operand fields, second word, in display-list order
    commands = [
        (0xBC, 6, 0), (0x03, 0x80 << 16 | 16, VIEWPORT),
        (0x06, 0, SETUP_SP), (0xED, 0, (320 * 4 << 12) | 240 * 4),
        (0x06, 0, SETUP_DP), (0xFE, 0, depth),
        (0x01, 3 << 16 | 64, frame + 0xC0), (0x01, 2 << 16 | 64, frame + 0x80),
        (0xB4, 0, norm)
    ]
    if lighting:
        commands += [(0xBC, 2, 0x80000040), (0x03, 0x86 << 16 | 16, PACKET + 8),
                     (0x03, 0x88 << 16 | 16, PACKET)]
    if fog:
        commands += [(0xBC, 8, 160 << 16 | 128), (0xF8, 0, int.from_bytes(bytes((12, 34, 56, 255)), "big"))]
    commands.append((0xBA, 6 << 8 | 2, (2 if dither else 3) << 6))
    return b"".join(struct.pack(">II", op << 24 | fields, value) for op, fields, value in commands)


def exercise(results, sections):
    ranges = ((PACKET, 42), (DIRECTION, 26), (VIEWPORT, 350))
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "frame setup", 5000, ranges)
    mem = CallBuffers(vm)
    frame = mem.alloc(0x148 + 8 * 32)
    glist = frame + 0x148
    out = mem.alloc(64, fill=0x93)

    # Run the game's own split fixed-point decoder on the matrix pushed
    # by the mesh renderer. Positions are scaled, homogeneous W stays 1.
    call(TO_FLOAT, out, SCALE, writable=((out, 64),))
    for row in range(4):
        expected = [0.0] * 4
        expected[row] = 0.125 if row < 3 else 1.0
        verify(out + row * 16, struct.pack(">4f", *expected))
    verify(VIEWPORT, struct.pack(">8h", *(640, 480, 511, 0) * 2))

    # The render task points to the end of the FIFO, which is also the view.
    mem.store(FRAME, "I", frame)
    mem.store(TASK_PTR, "I", TASK)
    task = list(mem.load(TASK, "16I"))
    if task[8:12] != [0x801900E0, 1024, 0x801904E0, 0x801944E0] or task[14:] != [0x80194720, 3072]:
        raise ValueError("unexpected graphics task buffers")
    for preserve in (1, 0):
        call(PREPARE, preserve, writable=((TASK, 64),))
        task[2:4] = [0x800CEE60, 0xD0]
        if not preserve:
            task[4], task[6] = 0x800CEF30, 0x800EF240
        task[12] = glist
        verify(TASK, struct.pack(">16I", *task))

    mem.store(DEPTH, "I", 0x80234000)
    mem.store(frame + 0x140, "H", 0x1234)
    mem.store(0x800D5BD0, "h", 1)
    mem.store(AMBIENT, "3h", 123, 45, 67)
    mem.store(DIFFUSE, "3h", 98, 76, 54)
    mem.store(DIRECTION, "6h", -10, 80, 90, 15, -20, -35)

    # The fifth argument to SET_FOG is an O32 stack argument.
    mem.store(LOCKED, "I", 1)
    call(SET_FOG, 100, 900, 12, 34, 56)
    verify(FOG_NEAR, struct.pack(">h", -1))
    verify(FOG_FAR, struct.pack(">h", -1))
    mem.store(LOCKED, "I", 0)
    call(SET_FOG, 100, 900, 12, 34, 56, writable=((FOG_NEAR, 2), (FOG_FAR, 2), (FOG_RGB, 6)))
    verify(FOG_RGB, struct.pack(">3h", 12, 34, 56))

    for lighting, fog, dither in ((False, False, False), (True, False, True),
                                  (False, True, True), (True, True, False)):
        mem.store(0x800D5B50, "B", not lighting)
        mem.store(0x800D5B54, "B", not fog)
        mem.store(0x800D5BD4 + 10, "5h", 320, 240, 16, dither, 0)
        expected = setup_commands(frame, 0x234000, 0x1234, lighting=lighting, fog=fog, dither=dither)
        writable = [(glist, len(expected)), (CURSOR, 4)]
        if lighting:
            writable.append((PACKET, 19))
        call(INIT, writable=writable)
        verify(glist, expected)
        verify(CURSOR, struct.pack(">I", glist + len(expected)))
        if lighting:
            verify(PACKET, bytes((123, 45, 67, 0)) * 2 + bytes((98, 76, 54, 0)) * 2 +
                   struct.pack(">3b", -10, 80, 90) + bytes(5))
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError("incomplete frame setup call graph")
    print("MIPS frame setup passed for matrix scale, task buffers, viewport, lighting and fog")
