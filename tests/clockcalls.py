"""Run the rebuilt PAL frame clock with a controlled stream of Count values."""
import struct

import unicorn as uc
from unicorn import mips_const as reg
from rebuild import verified_image
from resources import RAM, machine, o32

RANDOM = 0x800B9750
SECONDS = 0x800B97D0
START = 0x800B9858
SET_STEP = 0x800B98D0
ADVANCE = 0x800B98DC
TICKS = 0x800BAD48
RESET_HIGH = 0x800BADCC
READ_COUNT = 0x800C3510
FREQUENCY = 62500000

# The initialization and scheduler objects supply the rate and timestamps.
ROUTINES = {RANDOM, SECONDS, START, SET_STEP, ADVANCE, TICKS, RESET_HIGH,
            0x800C0438, 0x800C0474, 0x800C0538, 0x800C34D8, 0x800C0690, 0x80013320}


def f32(value):
    return struct.unpack(">f", struct.pack(">f", value))[0]


def exercise(results, sections):
    chosen = [r for r in results if r.item.address in ROUTINES and r.passed]
    if {r.item.address for r in chosen} != ROUTINES:
        raise ValueError("clock needs all its compiled functions")
    image = verified_image(chosen, sections)
    for address, size in ((0x800E7F90, 13), (0x800E7FA8, 8), (0x800E90F0, 8), (0x800D3EB0, 24)):
        if not any(start <= address and address + size <= start + len(body) for start, body in image.items()):
            raise ValueError(f"clock missing verified data at {address:08X}")
    vm, call, verify = machine(image, name="clock", limit=2000, wide=True, ull_to_f=True)
    samples = []

    def count(cpu, pc, size, data):
        if not samples:
            raise ValueError("unexpected counter read")
        cpu.reg_write(reg.UC_MIPS_REG_V0, o32(samples.pop(0)))
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))

    vm.hook_add(uc.UC_HOOK_CODE, count, begin=o32(READ_COUNT), end=o32(READ_COUNT))

    def run(pc, *counts):
        samples.extend(counts)
        result = call(pc)
        if samples:
            raise ValueError(f"clock skipped a counter read in {pc:08X}")
        return result

    def frame(step, now, then, n):
        verify(0x80190068, struct.pack(">dddI", step, now, then, n))

    def fixed(value):
        high, low = struct.unpack(">II", struct.pack(">d", value))
        vm.reg_write(reg.UC_MIPS_REG_F12, low)
        vm.reg_write(reg.UC_MIPS_REG_F13, high)
        run(SET_STEP)
        verify(0x800E7F90, struct.pack(">d", value))

    verify(0x800E7F90, struct.pack(">dIB", -1.0, 0, 0))
    verify(0x800E7FA8, bytes(8))
    verify(0x800E90F0, struct.pack(">Q", FREQUENCY))

    # Durations below the minimum clamp the step, leaving the measured time intact.
    run(START, FREQUENCY)
    frame(f32(0.05), 1.0, 1.0 - f32(0.05), 0)
    run(ADVANCE, FREQUENCY + FREQUENCY // 100)
    frame(f32(1.01) - (1.0 - f32(0.05)), f32(1.01), f32(1.01), 1)
    run(ADVANCE, FREQUENCY + FREQUENCY // 50)
    frame(0.02, f32(1.02), f32(1.02), 2)
    run(ADVANCE, FREQUENCY * 3 // 2)
    frame(1.5 - f32(1.02), 1.5, 1.5, 3)
    fixed(0.125)
    run(START)
    frame(0.125, 1.5, 1.5, 0)
    run(ADVANCE)
    frame(0.125, 1.625, 1.5, 1)

    # Read a high counter twice, cross one wrap and check both halves at the O32 boundary.
    for low, high in ((0xFFFFFFFF, 0), (0xFFFFFFFF, 0), (0, 1), (17, 1)):
        if run(TICKS, low) != high or vm.reg_read(reg.UC_MIPS_REG_V1) & 0xFFFFFFFF != low:
            raise ValueError("clock returned the wrong extended counter")
        verify(0x800E7FA8, struct.pack(">II", high, low))

    # A reset overrides the fixed step for one frame and seeds all three scheduler timestamps.
    vm.mem_write(0x800E7F98 - RAM, struct.pack(">I", 1))
    run(ADVANCE, FREQUENCY * 2, FREQUENCY * 3)
    verify(0x800D3EB0, struct.pack(">QQQ", 2000000, 2000000, 2000000))
    verify(0x800E7F98, bytes(4))
    verify(0x80190060, struct.pack(">Q", FREQUENCY * 3))
    frame(0.02, 3.0, 3.0, 2)
    run(ADVANCE)
    frame(0.125, 3.125, 3.0, 3)
    fixed(0.0)
    run(START, FREQUENCY * 4)
    frame(f32(0.05), 4.0, 4.0 - f32(0.05), 0)
    # Positive steps below 0.05 require O32 FR=0 zeroing of f4/f5 and f6/f7.
    fixed(0.02)
    run(ADVANCE)
    frame(0.02, 4.02, 4.0, 1)
    run(START)
    frame(0.02, 4.02, 4.0, 0)

    # Repeating START after ADVANCE must clear both words of the zero double.
    fixed(0.125)
    run(START)
    run(ADVANCE)
    run(START)
    frame(0.125, 4.145, 4.02, 0)

    # Only the first call samples Count. The state retains its sign, the result is its magnitude.
    state = 0x56789ABC
    for i in range(6):
        result = run(RANDOM, state) if i == 0 else run(RANDOM)
        state = (state * 1103515245 + 12345) & 0xFFFFFFFF
        if result != min(state, 0x100000000 - state):
            raise ValueError("clock returned the wrong random value")
        verify(0x80190084, struct.pack(">I", state))
    verify(0x800E7F9C, b"\x01")
    print("MIPS frame clock passed with simulated Count, wrap, reset, fixed steps and six random draws")
