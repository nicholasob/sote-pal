"""Exercise delay initialization and envelope-rate arithmetic with synthetic inputs."""
import math
import struct

from unicorn import mips_const as reg
from linked import CallBuffers, guarded_calls
from resources import RAM

INIT, FILTER, HEAP, LOW_PASS = 0x800C5930, 0x800CCEA0, 0x800BE820, 0x800C5890
RATE, SPLIT = 0x800C6F84, 0x800C6DB8
ROUTINES = {INIT, FILTER, HEAP, LOW_PASS, RATE, SPLIT}
PRESETS, PAN, LOG = 0x800E9B10, 0x800E9CA0, 0x800E9DA0


def exercise(results, sections):
    vm, call, verify, executed = guarded_calls(results, sections, ROUTINES, "effects", 150000,
                                               ((PRESETS, 368), (PAN, 256), (LOG, 64)))
    buf = CallBuffers(vm)
    arena = buf.alloc(0x4100)
    fx, config, heap = buf.alloc(44), buf.alloc(36), buf.alloc(16)
    custom = buf.alloc(40)
    buf.store(custom, "10i", 1, 72, 4, 56, -40, 20, -8, 320, 100, 8192)

    # Exercise the default, each built-in preset and a custom row with both filters.
    for kind, address, count, size in (
        (0, 0x800E9C78, 0, 0), (1, PRESETS, 3, 4000), (2, 0x800E9B78, 4, 4000),
        (3, 0x800E9C28, 1, 800), (4, 0x800E9C50, 1, 800), (5, 0x800E9C00, 1, 8000),
        (6, custom, 1, 72),
    ):
        vm.mem_write(arena - RAM, b"\xCC" * 0x4100)
        vm.mem_write(fx - RAM, b"\xDD" * 44)
        buf.store(config + 28, "B3xI", kind, custom)
        buf.store(heap, "4I", arena, arena, 0x4100, 0)
        call(INIT, fx, config, heap, writable=((fx, 44), (heap + 4, 4), (arena, 0x4100)))
        base = arena + ((40 * count + 15) & ~15)
        limit = base + 2 * size
        verify(fx, struct.pack(">9IB", 0, 0x800CD788, 0x800CD770, 0, 5, base, base, size, arena, count))
        verify(fx + 40, struct.pack(">I", 0x800CD558))
        verify(base, bytes(size * 2))
        for i in range(count):
            row = arena + 40 * i
            start, end, feedback, feedforward, gain, rate, depth, cutoff = buf.load(address + 8 + 32*i, "8i")
            verify(row, struct.pack(">IIhhh", start, end, feedforward, feedback, gain))
            low, resample = buf.load(row + 32, "II")
            if resample != (limit if rate else 0):
                raise ValueError(f"wrong resampler in preset {kind} row {i}")
            if rate:
                verify(row + 16, struct.pack(">ffif", rate / 16777215, 1, 0,
                                             depth * (end - start) / 173123.404906676))
                verify(resample + 20, struct.pack(">I", resample + 64))
                verify(resample + 32, struct.pack(">fI", 0, 1))
                limit += 64 + 32
            if low != (limit if cutoff else 0):
                raise ValueError(f"wrong low-pass filter in preset {kind} row {i}")
            if cutoff:
                verify(low, struct.pack(">hh", cutoff, 16384 - cutoff // 2))
                taps = [int(16384 * (cutoff / 32768)**n) for n in range(1, 9)]
                verify(low + 8, struct.pack(">8h8hII", *([0]*8), *taps, low + 48, 1))
                limit += 48 + 16
        verify(heap + 4, struct.pack(">I", limit))
        verify(limit, b"\xCC" * (arena + 0x4100 - limit))

    verify(PAN, struct.pack(">128h", *(round(32767 * math.cos(i*math.pi/254)) for i in range(128))))
    logs = [round(math.log2((i + 8.5) / 16), 6) for i in range(8)]
    verify(LOG, struct.pack(">8d", *logs))
    # IDO -O3 passes the private rate helper's arguments in f16, f14, a0 and s1.
    fraction = buf.alloc(4, 0xCC)
    rates = [(4, 2, 0), (4, 4, 0), (0, 0, 64)]
    rates.extend((16, i, 32) for i in range(8, 24))
    for initial, target, ticks in rates:
        for register, value in ((reg.UC_MIPS_REG_F16, initial), (reg.UC_MIPS_REG_F14, target)):
            # FR=0 pairs the low word in the even register with the high word in the odd one.
            high, low = struct.unpack(">II", struct.pack(">d", value))
            vm.reg_write(register, low)
            vm.reg_write(register + 1, high)
        vm.reg_write(reg.UC_MIPS_REG_S1, fraction)
        buf.store(fraction, "H", 0xD00D)
        whole = call(RATE, ticks, writable=((fraction, 2),))
        part, = buf.load(fraction, "H")
        if ticks == 0:
            expected = (32767, 65535) if target >= initial else (0, 0)
            if (whole, part) != expected:
                raise ValueError(f"wrong zero-duration rate from {initial} to {target}")
        else:
            mantissa, exponent = math.frexp(max(1, target) / max(1, initial))
            slope = (exponent + logs[int(16 * mantissa) - 8]) * 8 / ticks
            if abs(whole + part / 65535 - 2**slope) > 2/65535:
                raise ValueError(f"wrong rate from {initial} to {target} in {ticks} ticks")
    buf.check_guards(verify)
    if executed != ROUTINES:
        raise ValueError("incomplete effects call graph")
    print("MIPS effects passed delay presets, custom filter, pan table and envelope rates")
