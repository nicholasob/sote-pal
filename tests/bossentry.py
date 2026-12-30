"""Enter PAL boss states, sharing the caller stack across complete O32 calls."""
import unicorn as uc
from unicorn import mips_const as reg

from linked import CallBuffers, guarded_calls
from resources import RAM, STACK


ENTER, ROUTE, MESSAGE = 0x80040478, 0x80005724, 0x80052B6C
ROUTINES = {
    ENTER, ROUTE, MESSAGE, 0x80040018, 0x8003DF54, 0x8003E850, 0x800B9A64, 0x800B9750,
    0x80004B40, 0x800055D8, 0x80005BA4, 0x8000C454, 0x8000C570,
    0x8000EA00, 0x8000EA60, 0x8000EC58, 0x8000EC80, 0x8000EF4C, 0x8000EF6C,
    0x8000F040, 0x8000F0A4, 0x8000F1E0, 0x8000F2C8, 0x800105F8, 0x800108D8,
    0x80010B54, 0x800113E8, 0x80011508, 0x8001193C, 0x800185CC, 0x80018834,
    0x80018904, 0x80018D24, 0x80019038, 0x800265F0, 0x800266CC, 0x80026744,
    0x800267BC, 0x80065624, 0x80065738, 0x80065CF4, 0x800A3BA8, 0x800BE510,
    0x800C00A0, 0x800C0210,
}

FRAME, LABELS, GOAL = STACK - 0x318, 0x800DF718, 0x800DF6FC
GAPS = ((0x264, 4), (0x280, 32), (0x2B8, 4), (0x2C8, 4))
BOSS, BOSS_LIST, GLAD_POINTS = 0x7C8, 0x80113FB8, 0x8018D510
SEED, MOVED, STEPS, NEAREST = 0x80190084, 0x8018EB48, 0x8018EB70, 0x8018F278


def exercise(results, sections):
    tables = ((LABELS, 255), (0x800EBC98, 68), (0x800DF4E8, 432), (0x800DF440, 168),
              (0x800DE8C8, 52 * 44), (0x800D5AB0, 4), (0x800E7F9C, 1))
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "bossentry", 60000, tables)
    m = CallBuffers(vm)
    m.store(0x800E7F9C, "B", 1)  # Use the running RNG, without reading the hardware counter.
    m.store(SEED, "I", 7)
    m.store(0x80113DFA, "h", 2)

    def expect(what, actual, wanted):
        if actual != wanted:
            raise ValueError(f"bossentry {what} got {actual}, expected {wanted}")

    # Observe the actual calls. No writes to the stack, including the old link.
    entries, routes, flags, reads = [], [], [], []

    def observe(cpu, pc, size, data):
        if pc == ENTER:
            entries.append((cpu.reg_read(reg.UC_MIPS_REG_A0), cpu.reg_read(reg.UC_MIPS_REG_A1)))
        elif pc == ROUTE:
            args = m.load(cpu.reg_read(reg.UC_MIPS_REG_SP) + 16, "ii")
            routes.append((args, m.load(FRAME + 0x2A4, "i")[0], cpu.reg_read(reg.UC_MIPS_REG_A2)))
        else:
            flags.append((cpu.reg_read(reg.UC_MIPS_REG_T7), cpu.reg_read(reg.UC_MIPS_REG_T9)))

    for pc in (ENTER, ROUTE, 0x80005B68):  # The search writes the flag only on success.
        vm.hook_add(uc.UC_HOOK_CODE, observe, begin=pc, end=pc)
    vm.hook_add(uc.UC_HOOK_MEM_READ,
                lambda c, a, addr, n, v, d: reads.extend(range(addr + RAM - FRAME, addr + RAM - FRAME + n)),
                begin=FRAME + 0x260 - RAM, end=FRAME + 0x2CF - RAM)

    def enter(boss, state, nested, writable):
        for log in (entries, routes, flags, reads):
            log.clear()
        previous = m.load(boss + 0x584, "i")
        gaps = [(off, m.read(FRAME + off, size)) for off, size in GAPS]
        call(ENTER, boss, state, writable=((boss, BOSS), (SEED, 4), (MOVED, 4), *writable))
        for off, before in gaps:
            expect(f"gap {off:X}", m.read(FRAME + off, len(before)).hex(), before.hex())
            expect(f"gap {off:X} read", any(off <= r < off + len(before) for r in reads), False)
        expect("entries", entries, [(boss, state), *nested])
        expect("previous", m.load(FRAME + 0x308, "i"), previous)
        expect("tasks", m.load(FRAME + 0x268, "I"), (boss + 0x5F8,))
        if m.read(FRAME + 0x160, 255) != m.read(LABELS, 255):
            raise ValueError("bossentry labels")
        m.check_guards(verify)

    actors = m.alloc(4 * BOSS)
    ig, boba, slav, glad = (actors + i * BOSS for i in range(4))
    for i, name in enumerate((b"IG88", b"boba", b"slav", b"glad")):
        actor = actors + i * BOSS
        m.store(actor, "4sh", b"Boss", i)
        m.store(actor + 0x78, "4s", name)
        m.store(actor + 0x20, "16f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)

    # IG88. Only edge 2 -> 1 has a negative link. Use slot 3 so reading
    # flags[0] would produce the wrong result.
    points = m.alloc(3 * 0x6C)
    for i in range(3):
        point = points + 0x6C * i
        m.store(point, "8i", *([9999] * 8))
        m.store(point + 0x60, "f", 10 * i)
        if i:
            m.store(point + 12, "i", i - 1)
            m.store(point + 0x4C, "i", int(i == 2))
    clip, info = m.alloc(28), m.alloc(28)
    m.store(info, "4s", b"IAIM")
    m.store(clip, "If", info, 5)
    m.store(ig + 0x80, "I12xI", 1, clip)
    m.store(ig + 0x7B4, "iIi", 3, points, 0)
    m.store(ig + 0x620, "I", 0x8005)
    m.store(ig + 0x6DC, "f", 30)
    path = ((GOAL, 4), (NEAREST, 64), (STEPS, 36), (0x8018EB28, 12), (clip, 28))
    # Equal endpoints and no target both skip the flag store. Reusing the
    # prior frame depends on the PAL binary's stack layout.
    for state, x, goal, nxt, flag, chain, action in (
        (8, 19,  0, 1, 1, (7,), 8),     # Standing, via 1, turn
        (8, -1,  0, 0, 1, (7,), 8),     # Equal endpoints, changed waypoint
        (8, -1,  0, 0, 1, (0, 5), 3),   # Same waypoint, active then firing
        (8, 19, -1, 2, 1, (), 1),       # No target, stay standing
        (0,  9, -1, 1, 1, (7,), 8),     # Active, no target, turn
        (16, 9,  0, 0, 0, (7,), 8),     # Runaway, take the unflagged edge
    ):
        old, = m.load(ig + 0x7BC, "i")
        m.store(ig + 0x50, "f", x)
        m.store(ig + 0x5E0, "f", 25 if state == 0 else 0)
        m.store(ig + 0x7C0, "I", flag ^ 1)  # Distinguish a handoff from keeping the boss field.
        m.store(GOAL, "i", goal)
        m.store(MOVED, "i", 0)
        enter(ig, state, [(ig, s) for s in chain], path)
        start = round(x / 10)
        route = [((start, goal), start, FRAME + 0x2A0)] if goal >= 0 else []
        expect("route input", routes, route)
        expect("flag store", flags, [(FRAME + 0x2A0, flag)] if route and start != goal else [])
        expect("link and next", m.load(FRAME + 0x2A0, "ii"), (flag, nxt))
        expect("handoff", m.load(ig + 0x7BC, "3i"), (nxt, flag, old))
        expect("handoff reads", reads.count(0x2A0), 1)
        expect("moved", m.load(MOVED, "i"), (int(old != nxt),))
        expect("goal", m.load(ig + 0x6C4, "3f"), (10 * nxt, 0, 0))
        expect("state", m.load(ig + 0x584, "i"), (chain[-1] if chain else state,))
        expect("action", m.load(ig + 0x6EC, "i"), (action,))
        expect("task flags", m.load(ig + 0x620, "I"), (5 if action == 8 else 0x8005,))
        if action == 8:
            expect("turn timer", m.load(ig + 0x58C, "i"), (540,))
            expect("heading", m.load(FRAME + 0x27C, "f"), (90 if 10 * nxt < x else -90,))
            expect("turn clip", m.load(clip + 4, "ff"), (0, 25))

    # Liftoff reuses next for the current point (1), without changing the route.
    enter(ig, 9, [(ig, 7)], path)
    expect("current point", m.load(FRAME + 0x2A0, "ii"), (0, 1))
    expect("liftoff", (routes, flags, reads.count(0x2A0)), ([], [], 0))
    expect("saved route", m.load(ig + 0x7BC, "3i"), (0, 0, 1))

    # No edges leave 0. Runaway keeps the boss flag when the waypoint
    # does not change, then standing finds 0 again with no target.
    m.store(ig + 0x50, "f", 1)
    m.store(ig + 0x7C0, "i", 1)
    m.store(GOAL, "i", 2)
    enter(ig, 16, [(ig, 8)], path)
    expect("closed start", routes, [((0, 2), 0, FRAME + 0x2A0)])
    expect("skipped handoff", (flags, reads.count(0x2A0), m.load(ig + 0x7BC, "3i")), ([], 0, (0, 1, 0)))
    expect("cleared goal", m.load(GOAL, "i"), (-1,))

    # No player, ground mesh or trains. Use the actual actor list lookup,
    # view handler, ground query and jump setup for Boba.
    lists, home, node = m.alloc(8), m.alloc(0xA0), m.alloc(0x44)
    m.store(0x80113E00, "I", lists)
    m.store(lists, "I", BOSS_LIST)
    m.store(BOSS_LIST, "4s4xIII16xI", b"Boss", 4, BOSS, actors, MESSAGE)
    m.store(slav + 0x74, "I", home)
    m.store(home + 0x6C, "3f", 6, 8, 10)
    m.store(boba + 0xB0, "I", node)
    m.store(node + 0x14, "12f", 1, 0, 0, 0, 1, 0, 0, 0, 1, -190, 352, 596)
    ground = ((0x800D13B0, 4), (0x800DF6D4, 12), (0x800DE124, 1))
    flight = (*ground, (0x8018EB28, 0x20), (0x8018EB4C, 0x20))
    enter(boba, 10, [(slav, 15)], (*flight, (slav, BOSS), (0x8018F2F0, 8)))
    expect("view", m.read(FRAME + 0x2BC, 4), b"view")
    expect("recipient", m.load(FRAME + 0x2C4, "I"), (slav,))
    expect("visible", m.load(slav + 0x584, "i"), (15,))
    expect("home", m.load(slav + 0x50, "3f"), (6, 8, 10))
    target = m.alloc(0x74)
    place = m.load(0x800DF440 + 12, "3f")
    m.store(target + 0x50, "3f", place[0], place[1], place[2] + 3)
    m.store(boba + 0x5C8, "I", target)
    m.store(boba + 0x5A4, "6f", -300, -50, 150, 400, 580, 700)
    enter(boba, 9, [], flight)
    expect("target", m.load(FRAME + 0x2CC, "I"), (target,))
    expect("nearest distance", m.load(FRAME + 0x2B4, "f"), (3,))
    expect("jump goal", m.load(boba + 0x6C4, "3f"), place)

    # Glad's second stage selects five children and builds all 52 waypoints.
    nodes, children = m.alloc(9 * 0x14), m.alloc(32)
    roots = [nodes + i * 0x14 for i in range(4)]
    leaves = [nodes + i * 0x14 for i in range(4, 9)]
    m.store(roots[0] + 12, "II", 4, children)
    m.store(roots[1] + 12, "II", 4, children + 16)
    m.store(children + 12, "5I", leaves[4], *leaves[:4])
    for leaf in leaves:
        m.store(leaf + 2, "H", 0x1234)
    m.store(glad + 0xD0, "4I", *roots)
    m.store(glad + 0x588, "i", 2)
    m.store(glad + 0x50, "3f", 58, 23, 106)
    enter(glad, 10, [], (*ground, (GLAD_POINTS, 52 * 0x6C), (NEAREST, 64),
                          (0x800DE728, 8), (nodes, 9 * 0x14)))
    expect("node", m.load(FRAME + 0x260, "I"), (leaves[4],))
    expect("children", [m.load(n + 2, "H")[0] for n in leaves], [0x34, 0x34, 0xFF34, 0x34, 0x34])
    expect("Glad message", m.read(FRAME + 0x2BC, 4), b"Glad")
    expect("waypoints", m.load(glad + 0x7B4, "iIi"), (52, GLAD_POINTS, 0))
    expect("Glad goal", m.load(glad + 0x6C4, "3f"), (59, 23, 106))
    if executed != ROUTINES:
        raise ValueError(f"bossentry missed {sorted(hex(r) for r in ROUTINES - executed)}")
    print(f"MIPS bossentry passed ({len(executed)} compiled routines, 11 calls, 4 frame gaps)")
