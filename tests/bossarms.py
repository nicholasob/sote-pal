"""Run the arm selector through its last word and both descent paths."""
import unicorn as uc

from linked import CallBuffers, guarded_calls
from resources import RAM

ARM, MOVE = 0x8003EDD0, 0x8004F858
SEQUENCE, DESCENT, INDEX = 0x800DE6E0, 0x800DE728, 0x800DF714
SMOKE, SIGHT = 0x800DF81C, 0x8018F310
ROUTINES = {ARM, MOVE, 0x8000EA00, 0x8000EA60, 0x8000EC58, 0x8000F0A4, 0x800105F8,
            0x800108D8, 0x80010B54, 0x800BE510, 0x800C00A0, 0x800C0210}


def exercise(results, sections):
    tables = ((SEQUENCE, 19 * 4), (INDEX, 4), (SMOKE - 4, 8))
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "boss arms", 20000, tables)
    m = CallBuffers(vm)
    boss = m.alloc(0x7C8)
    arm = boss + 0x104 + 2 * 64
    step = boss + 0x750
    m.store(arm, "16f", *(float(i % 5 == 0) for i in range(16)))
    initial = m.load(SEQUENCE, "19I")
    if initial[-1] or set(initial[:-1]) != {0, 1} or m.load(SMOKE - 4, "II") != (0, 0):
        raise ValueError("unexpected initial arm or smoke data")

    reads = []

    def observe(cpu, kind, address, size, value, data):
        reads.append((address + RAM, size))

    vm.hook_add(uc.UC_HOOK_MEM_READ, observe, begin=SEQUENCE - RAM, end=DESCENT + 3 - RAM)

    def advance(index, expected):
        m.store(INDEX, "I", index)
        m.store(boss + 0x584, "II", 5, 0)
        m.store(step, "I", 22)
        reads.clear()
        # As in the left arm caller. At 90 degrees the reach has no height.
        call(ARM, boss, step, boss + 0x590, boss + 0x594, 2, 0x42B40000,
             writable=((arm, 64), (step, 4), (boss + 0x758, 4), (boss + 0x588, 4), (INDEX, 4)))
        slot = (index + 1) % 19
        if reads != [(SEQUENCE + slot * 4, 4)]:
            raise ValueError(f"wrong read for arm slot {slot}: {reads}")
        if (m.load(step, "I") != (0,) or m.load(INDEX, "I") != (slot,)
                or m.load(boss + 0x588, "I") != (expected,)):
            raise ValueError(f"wrong arm result for slot {slot}")

    for i in range(19):
        advance(i, initial[(i + 1) % 19])

    # Distinct states use the same address. Deliberately keep the first
    # actor's nonzero descent when exercising the other actor's lookup.
    m.store(0x80190078, "d", 0.0)
    m.store(0x800DE72C, "f", -1.0)
    for stage, seconds, height in ((1, 15, 121.0), (2, 5, 111.75), (2, 40, 102.0)):
        m.store(DESCENT, "f", 0.0)
        m.store(boss + 0x584, "II", 10, stage)
        m.store(0x80190068, "d", seconds)
        call(MOVE, boss, writable=((boss + 0x10, 4), (boss + 0x58, 4),
                                   (DESCENT, 4), (SMOKE, 4), (SIGHT, 4)))
        if (m.load(boss + 0x10, "f") != (height,) or m.load(boss + 0x58, "f") != (height,)
                or m.load(SIGHT, "f") != (height + 20,)):
            raise ValueError(f"wrong descent height at stage {stage}")
        advance(17, 0x3F800000 if seconds == 40 else 0x3E800000)
    if executed != ROUTINES or m.load(SMOKE - 4, "I") != (0,):
        raise ValueError("missing boss arm call or changed word before smoke")
    m.check_guards(verify)
    print("MIPS boss arms passed 19 sequence entries, wrap and three shared-word cases")
