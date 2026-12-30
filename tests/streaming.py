"""Differential examples for the incremental PAL resource reader. No device I/O."""
import struct

import unicorn as uc
from unicorn import mips_const as reg
from resources import GUARD, OUTPUT, RAM, SOURCE, examples, machine, packed_flags
from rom import BOOT

OPEN = 0x8001AE78
READ = 0x8001B2E8
ROUTINES = (0x8001AD48, 0x8001ADBC, OPEN, 0x8001B1B4, READ)
TRANSFER = 0x800196B8
CLOCK = 0x800BAD48
DEVICE = 0x40000
STATE = 0x8018BD58
STATE_END = 0x8018CDB4


def requests(length, whole):
    """Offset, byte count, whether to write the result and whether to bypass streaming."""
    yield 0, -1, True, 0
    if length:
        # Stop just after a literal and in the middle of an overlapping copy.
        yield 0, 1, True, 0
        yield 1, 1, True, 0
        yield 2, min(6, length - 2), True, 0
        yield 2, 1, False, 0
        yield 3, length - 3, True, 0
        yield 1, -1, True, 0
    if length > 100:
        yield 0, 4, True, 0
        yield 75, 6, True, 0
        yield 81, 7, False, 0
        yield 88, 1, True, 0
        yield 12, 4, True, 0
    if length > 4132:
        yield 4094, 7, True, 0
        yield 4101, 31, True, 0
        yield 2000, 1990, True, 0
        yield 3990, -1, True, 0
    if whole:
        yield 0, -1, True, 1


def trace(code, payload, expected, capacity, steps):
    vm, call, verify = machine(code)
    transfers = []

    def external(cpu, address, size, data):
        if address == TRANSFER:
            offset = cpu.reg_read(reg.UC_MIPS_REG_A0) - DEVICE
            dst = cpu.reg_read(reg.UC_MIPS_REG_A1)
            count = cpu.reg_read(reg.UC_MIPS_REG_A2)
            if not (0 <= offset <= len(payload) - count and SOURCE <= dst <= SOURCE + capacity - count):
                raise ValueError(f"out-of-range transfer of {count} bytes at {offset} to {dst:08X}")
            transfers.append((offset, dst, count))
            cpu.mem_write(dst - RAM, payload[offset:offset + count])
        cpu.reg_write(reg.UC_MIPS_REG_V0, 0)
        cpu.reg_write(reg.UC_MIPS_REG_V1, 0)
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))

    for pc in (TRANSFER, CLOCK):
        vm.hook_add(uc.UC_HOOK_CODE, external, begin=pc, end=pc)
    vm.mem_write(0x8018D010 - RAM, struct.pack(">I", SOURCE + capacity))
    vm.mem_write(SOURCE - RAM - len(GUARD), GUARD + bytes(capacity) + GUARD)
    call(OPEN, DEVICE, len(payload), 1, OUTPUT, capacity)
    snapshots = []
    for offset, size, output, whole in steps:
        result = expected[offset:offset + size] if size >= 0 else expected[offset:]
        if not output:
            result = b""
        vm.mem_write(OUTPUT - RAM - len(GUARD), GUARD + b"\xFF" * len(result) + GUARD)
        call(READ, offset, size, OUTPUT if output else 0, whole)
        verify(OUTPUT - len(GUARD), GUARD + result + GUARD)
        verify(SOURCE - len(GUARD), GUARD)
        verify(SOURCE + capacity, GUARD)
        state = bytes(vm.mem_read(STATE - RAM, STATE_END - STATE))
        snapshots.append((tuple(transfers), state))
        transfers.clear()
    return snapshots


def exercise(results, memory):
    compiled = {r.item.address: r.actual for r in results}
    original = {}
    for r in results:
        addr = r.item.address
        if not r.actual or r.error or len(r.actual) > r.item.size:
            raise ValueError(f"cannot place {r.item.id} in the stream test: {r.error or 'check its size'}")
        original[addr] = memory[addr - BOOT:addr - BOOT + r.item.size]
    count = 0
    for tokens, expected in examples():
        # Leave room for the reader's 17-byte lookahead at the final flag group.
        packed = packed_flags(tokens) + bytes(32)
        for capacity in sorted({64, 96, 128, (len(packed) + 15) & ~15}):
            payload = packed.ljust(capacity, b"\0")
            steps = list(requests(len(expected), capacity >= len(packed)))
            reference = trace(original, payload, expected, capacity, steps)
            actual = trace(compiled, payload, expected, capacity, steps)
            for request, (reads, state), (other_reads, other_state) in zip(steps, reference, actual, strict=True):
                if reads != other_reads:
                    raise ValueError(f"stream transfers differ for {request} with capacity {capacity}")
                if state != other_state:
                    diff = next(i for i, (a, b) in enumerate(zip(state, other_state)) if a != b)
                    raise ValueError(f"stream state differs at {STATE + diff:08X} for {request} with capacity {capacity}")
                count += 1
    print(f"PAL and compiled readers agree on {count} requests, including transfers and window state")
