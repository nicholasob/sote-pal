"""Check the two face policies and the last writable contact point."""
import struct

from linked import CallBuffers, guarded_calls

SPHERE, RAY = 0x80002208, 0x80002830
ROUTINES = {SPHERE, RAY, 0x80001E40, 0x800026E4, 0x8000F240, 0x800B9A6C, 0x800B9AF4}
POLICY, COUNT, RECORD = 0x800D1180, 0x800D1188, 0x800D118C
DISTANCE, POINT, NORMAL = 0x800EFD00, 0x800EFD08, 0x800EFD18
RADIUS_SQUARED, TRACE, LOG = 0x800EFD28, 0x800EFD30, 0x800EFD60


def exercise(results, sections):
    if sections.get(("src/intersection.c", ".bss")) != (DISTANCE, LOG + 63 * 12 - DISTANCE):
        raise ValueError("the contact array must extend to the last observed entry")
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "contacts", 30000,
                                               ((POLICY, 16),))
    mem = CallBuffers(vm)
    verify(POLICY, struct.pack(">4I", 0, 1, 0, 0))

    def vec(*values):
        addr = mem.alloc(4 * len(values))
        mem.store(addr, f"{len(values)}f", *values)
        return addr

    triangle = vec(0, 0, 1, 0), vec(0, 0, 0), vec(10, 0, 0), vec(0, 10, 0)
    hit = ((DISTANCE, 4), (POINT, 12))
    mem.store(DISTANCE, "f", 100)
    mem.store(RADIUS_SQUARED, "f", 100)

    # By default only a sphere sees the back face.
    mem.store(TRACE, "7f", 2, 2, -5, 0, 0, 1, 20)
    call(RAY, *triangle, TRACE)
    call(SPHERE, *triangle, vec(2, 3, -2), writable=hit)
    verify(DISTANCE, struct.pack(">f", 4))
    verify(POINT, struct.pack(">3f", 2, 3, 0))
    mem.store(POLICY, "II", 1, 0)
    call(SPHERE, *triangle, vec(3, 2, -1))
    mem.store(DISTANCE, "f", 100)
    call(RAY, *triangle, TRACE, writable=hit + ((NORMAL, 12),))
    verify(DISTANCE, struct.pack(">f", 5))
    verify(POINT, struct.pack(">3f", 2, 2, 0))
    verify(NORMAL, struct.pack(">3f", 0, 0, 1))

    # Log each contact even if a closer point is already known.
    # After the cap the nearest point can still change, the log cannot.
    mem.store(RECORD, "I", 1)
    mem.store(COUNT, "h", 61)
    mem.store(LOG + 63 * 12, "16s", b"\xA5" * 16)
    for i, center, point, nearer in ((61, (-1, 2, 0), (0, 2, 0), True),
                                     (62, (4, 1, 2), (4, 1, 0), False),
                                     (63, (1, 1, 0.5), (1, 1, 0), True)):
        addr = LOG + i * 12
        append = ((COUNT, 2), (addr, 12)) if i < 63 else ()
        call(SPHERE, *triangle, vec(*center), writable=append + (hit if nearer else ()))
        verify(COUNT, struct.pack(">h", min(i + 1, 63)))
        if append:
            verify(addr, struct.pack(">3f", *point))
        if nearer:
            verify(POINT, struct.pack(">3f", *point))
    verify(DISTANCE, struct.pack(">f", 0.25))
    verify(LOG + 63 * 12, b"\xA5" * 16)
    mem.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError(f"contact routines missed {ROUTINES - executed}")
    print("MIPS contact tests passed face selection, edge projection and the 63-point limit")
