"""Test both sets of level rings with the rebuilt allocator, shot and node routines."""
import struct

from linked import CallBuffers, guarded_calls
from nodecalls import LEVEL_DATA, LOAD_LEVEL, LEVEL_SIZE, LEVEL_WRITABLE
from resources import GUARD, RAM

ALLOC_PARTICLE = 0x800645C0     # func_800645C0 (src/particles.c)
RESET_PARTICLE = 0x80064700     # func_80064700 (src/particles.c)
FREE_PARTICLE = 0x800655C0      # func_800655C0 (src/particles.c)
SPAWN_SHOT = 0x800324B0         # func_800324B0 (src/shot.c)

CODE_ROUTINES = {
    LOAD_LEVEL, ALLOC_PARTICLE, RESET_PARTICLE, FREE_PARTICLE, SPAWN_SHOT,
    0x8001193C,                 # func_8001193C (src/geometry.c)
    0x80019038,                 # func_80019038 (src/area.c)
    0x800102E0,                 # mat4TransformDirection (src/geometry.c)
    0x8000F2C8,                 # vec3Scale (src/geometry.c)
    0x800BAE60, 0x800BB3F0, 0x800C1F60, 0x800C1D30,
    0x800CB430, 0x800CB530, 0x800C00A0, 0x800C0210,
}
ROUTINES = CODE_ROUTINES | {LEVEL_DATA}

# Verified PAL ring tables and actor base pointers
SHOT_CURSOR = 0x800DE0E0        # short D_800DE0E0[6] (.data, initial -1)
SHOT_FIRST = 0x800DE0EC         # short D_800DE0EC[6] (.data, initial -1)
SHOT_END = 0x800DE0F8           # short D_800DE0F8[6] (.data, exclusive end, initial -1)
PART_FIRST = 0x8018F340         # short D_8018F340[6] (.bss, inclusive first)
PART_CURSOR = 0x8018F350        # short D_8018F350[6] (.bss, cursor, -1 disables)
PART_LAST = 0x8018F360          # short D_8018F360[6] (.bss, inclusive last)
SHOT_ARRAY_PTR = 0x80114430     # Shot *D_80114430
PART_ARRAY_PTR = 0x80114460     # Particle *D_80114460
AREA_SIZE = 0x2BC
ITEM_NEIGHBORS = 7

PART_SIZE = 0x12C               # 300 bytes (verified at 0x800645E4..0x80064604)
SHOT_SIZE = 0xB8                # 184 bytes (verified at 0x80032500..0x8003251C)
SURFACE_SIZE = 0x0C
NODE_SIZE = 0x18

PARTICLE_FREE = 0
PARTICLE_NEW = 2
SURFACE_COLOR = 0x80
SURFACE_ALPHA = 0x100

SHOT_SILENT = 0x10
SHOT_IN_USE = 0x10000
SHOT_NEW = 0x20000
SHOT_ENDS = 0x40000
SHOT_NO_SOUND = 0x80000
SHOT_BOTH_SIDES = 0x100000

# Slot order, including a ring starting halfway through and one of length one.
FIRST = (0, 3, 4, 6, 9, 11)
CURSOR = (0, 3, 4, 7, 9, 11)
END = (3, 4, 6, 9, 11, 13)
LAST = (2, 3, 5, 8, 10, 12)
ORDER = ((0, 1, 2), (3,), (4, 5), (7, 8, 6), (9, 10), (11, 12))


def bits(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def exercise(results, sections):
    tables = ((SHOT_CURSOR, 36), (0x800EC9D0, 4), (0x800D4040, 8), (0x800EA9F0, 4))
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "level rings", 80000, tables)
    mem = CallBuffers(vm)

    def expect(address, fmt, *values):
        verify(address, struct.pack(">" + fmt, *values))

    expect(SHOT_CURSOR, "18h", *([-1] * 18))
    expect(0x800EC9D0, "f", 0.05)
    gaps = ((PART_FIRST - len(GUARD), GUARD), (PART_FIRST + 12, b"abcd"),
            (PART_CURSOR + 12, b"efgh"), (PART_LAST + 12, GUARD))
    for address, pattern in gaps:
        vm.mem_write(address - RAM, pattern)

    level = mem.alloc(LEVEL_SIZE)
    mem.store(level + 0xFEC, "3f", 10.0, 500.0, 60.0)

    def load(shot, start, end, particle, last):
        for i, row in enumerate((shot, start, end, FIRST, particle, last)):
            mem.store(level + 0x2A8 + i * 12, "6h", *row)
        call(LOAD_LEVEL, level, writable=LEVEL_WRITABLE)
        expect(SHOT_CURSOR, "18h", *shot, *start, *end)
        for address, row in ((PART_FIRST, FIRST), (PART_CURSOR, particle), (PART_LAST, last)):
            expect(address, "6h", *row)

    load(CURSOR, FIRST, END, (0, 3, -1, 7, 9, 11), LAST)
    parts = mem.alloc(13 * PART_SIZE)
    surfaces = mem.alloc(13 * SURFACE_SIZE)
    nodes = mem.alloc(13 * NODE_SIZE)
    mem.store(PART_ARRAY_PTR, "I", parts)
    identity = (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)
    ignored = mem.alloc(12)
    mem.store(ignored, "3f", 777, -888, 999)
    for i in range(13):
        p = parts + i * PART_SIZE
        surface = surfaces + i * SURFACE_SIZE
        node = nodes + i * NODE_SIZE
        mem.store(p + 0x60, "hhh", PARTICLE_FREE, 0x3A55, 7)
        mem.store(p + 0x88, "IfIH", 0x80212340, 99.0, 0 if i == 7 else node, 123)
        mem.store(p + 0x98, "I", surface)
        mem.store(p + 0xD4, "ffiI", 9.0, 8.0, i + 2, 0x80254320)
        mem.store(surface, "I", SURFACE_COLOR | SURFACE_ALPHA | (i + 1))
        mem.store(node, "HH", 0x3064, 0x1230 + i)

    def take(kind, slot, following, optional=1):
        p = parts + slot * PART_SIZE
        surface = surfaces + slot * SURFACE_SIZE
        node = nodes + slot * NODE_SIZE
        writes = [(PART_CURSOR + 2 * kind, 2), (p, PART_SIZE), (surface, 4)]
        if slot != 7:
            writes.append((node + 2, 2))
        if kind == 4:
            # The reset routine ignores the supplied position.
            scale = 1.75 if slot == 9 else 3.25
            got = call(RESET_PARTICLE, kind, ignored, bits(scale), optional, writable=writes)
            expect(p + 0x20, "16f", *identity)
            expect(p + 0x62, "h", 0)
            expect(p + 0x88, "I", 0)
            expect(p + 0xD4, "f", scale)
            expect(p + 0xE0, "I", 0)
        else:
            got = call(ALLOC_PARTICLE, kind, optional, writable=writes)
        if got != p:
            raise ValueError(f"Particle kind {kind} should use slot {slot}, got {got:08X}")
        expect(PART_CURSOR + kind * 2, "h", following)
        expect(p + 0x60, "h", PARTICLE_NEW)
        expect(p + 0x64, "h", -1)
        expect(p + 0xD8, "f", 0.05)
        expect(p + 0x8C, "f", mem.load(p + 0xD8, "f")[0] * (slot + 2))
        expect(p + 0x94, "h", slot + 1)
        expect(surface, "I", SURFACE_ALPHA | (slot + 1))
        expect(node + 2, "H", (0x1200 if slot == 7 else 0xFF00) | (0x30 + slot))

    for kind, slots in enumerate(ORDER):
        if kind == 2:
            for optional in (0, 1):
                if call(ALLOC_PARTICLE, kind, optional, writable=()):
                    raise ValueError("disabled particle ring returned a slot")
            continue
        for i, slot in enumerate(slots):
            take(kind, slot, slots[(i + 1) % len(slots)])
        if call(ALLOC_PARTICLE, kind, 1, writable=()):
            raise ValueError("optional particle overwrote a busy slot")

    # Free the second slot. An optional request still stops at the busy first one.
    second = parts + PART_SIZE
    call(FREE_PARTICLE, second, writable=((second, PART_SIZE), (nodes + NODE_SIZE + 2, 2)))
    expect(second + 0x60, "h", PARTICLE_FREE)
    expect(second + 0x94, "h", 0)
    expect(second + 0x50, "3f", 0.0, 0.0, -2000.0)
    expect(nodes + NODE_SIZE + 2, "H", 0x0031)
    if call(ALLOC_PARTICLE, 0, 1, writable=()):
        raise ValueError("optional particle scanned beyond the cursor")
    take(0, 0, 1, optional=0)
    take(0, 1, 2)

    # Guard slots immediately before and after the table also contain invalid cursors safely.
    shots = mem.alloc(15 * SHOT_SIZE, fill=0x55) + SHOT_SIZE
    mem.store(SHOT_ARRAY_PTR, "I", shots)
    area, empty, neighbors = mem.alloc(AREA_SIZE), mem.alloc(AREA_SIZE), mem.alloc(16)
    mem.store(area + 0x18, "3B", 1, ITEM_NEIGHBORS, 0)
    mem.store(area + 0x38, "2I", 0x80280000, neighbors)
    matrix, offset = mem.alloc(64), mem.alloc(12)

    def shoot(kind, slot, following):
        shot = shots + slot * SHOT_SIZE
        actor = 0 if kind in (1, 4) else 0x80290000
        origin = (area, empty, 0)[slot % 3]
        flags = kind | (SHOT_NO_SOUND if kind == 2 else SHOT_SILENT)
        if kind == 4:
            flags |= SHOT_BOTH_SIDES
        if kind == 2:
            mem.store(matrix, "16f", 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 100, -50, 25, 1)
            mem.store(offset, "3f", 2, 5, -3)
            xyz, direction = (95, -48, 22), (-1, 0, 0)
        else:
            mem.store(matrix, "16f", *identity[:12], 10, 20, 30, 1)
            mem.store(offset, "3f", 0, 0, 0)
            xyz, direction = (10, 20, 30), (0, 1, 0)
        call(SPAWN_SHOT, matrix, offset, origin, bits(1.5), bits(200), bits(40), bits(5),
             flags | SHOT_ENDS, actor, writable=((SHOT_CURSOR + 2 * kind, 2), (shot, SHOT_SIZE)))
        expect(SHOT_CURSOR + 2 * kind, "h", following)
        expect(shot + 0x50, "3f", *xyz)
        expect(shot + 0x60, "II4f", flags | SHOT_IN_USE | SHOT_NEW, actor or shot, 1.5, 5, 40, 200)
        expect(shot + 0x78, "6f", *(rate * axis for rate in (200, 40) for axis in direction))
        expect(shot + 0x94, "7fI", *xyz, *direction, 40, neighbors if origin == area else 0)

    for kind, slots in enumerate(ORDER):
        for i, slot in enumerate(slots):
            shoot(kind, slot, slots[(i + 1) % len(slots)])
    mem.store(shots + 0x60, "I", SHOT_IN_USE | SHOT_ENDS)
    shoot(0, 0, 1)
    verify(shots - SHOT_SIZE, b"\x55" * SHOT_SIZE)
    verify(shots + 13 * SHOT_SIZE, b"\x55" * SHOT_SIZE)

    # The shot routine uses even a negative cursor, and wraps only on equality.
    load((0, 3, -1, 12, 9, 11), (0, 3, -1, 11, 9, 11), (3, 4, -1, 12, 11, 13),
         (0, 3, -1, 7, 9, 12), (2, 3, 5, 8, 10, 11))
    shoot(2, -1, 0)
    shoot(3, 12, 13)
    take(5, 12, 11, optional=0)
    for address, pattern in gaps:
        verify(address, pattern)
    mem.check_guards(verify)
    if executed != CODE_ROUTINES:
        raise ValueError(f"Unexpected ring coverage {CODE_ROUTINES ^ executed}")
    print("MIPS level rings passed for six kinds each of shots and particles, including wrap, reuse and refusal")
