"""Run the rebuilt PAL directory scan and two window decoders on bounded examples."""
import struct

import unicorn as uc
from unicorn import mips_const as reg
from rom import BOOT, MAIN

RAM = 0x80000000
HEADER = 0x80001270
SOURCE = 0x80200000
OUTPUT = 0x80210000
STACK = 0x803FF000
STOP = 0x803FFFF0
GUARD = b"\xA5" * 16
FR = 1 << 26
ULL_TO_F = 0x800C34D8


def packed_bits(tokens):
    """Literal bytes and (window slot, length) pairs, most significant bit first."""
    parts = []
    for token in tokens:
        if isinstance(token, int):
            parts.append(f"1{token:08b}")
        else:
            slot, length = token
            parts.append(f"0{slot:012b}{length - 2:04b}")
    bits = "".join(parts) + "0" * 13
    bits += "0" * (-len(bits) % 8)
    return int(bits, 2).to_bytes(len(bits) // 8, "big") + bytes(4)


def packed_flags(tokens):
    """One flag byte for each eight token payloads, least significant bit first."""
    tokens = [*tokens, (0, 2)]
    out = bytearray()
    for start in range(0, len(tokens), 8):
        group = tokens[start:start + 8]
        out.append(sum(1 << i for i, t in enumerate(group) if isinstance(t, int)))
        for token in group:
            if isinstance(token, int):
                out.append(token)
            else:
                slot, length = token
                out.extend(struct.pack(">H", (length - 2) << 12 | slot))
    return bytes(out)


def examples():
    yield [], b""
    yield list(range(256)), bytes(range(256))
    yield [1, 2, (1, 2), (3, 5)], bytes([1, 2] * 4 + [1])
    # Each overlapping copy extends a short period. Cross the 4096-byte
    # boundary both as a destination and as the source of a later copy.
    seed = b"sample!"
    tokens = list(seed)
    size = len(seed)
    for _ in range(250):
        slot = (size + 1 - len(seed)) % 4096
        if slot == 0:
            slot = 4096 - len(seed)
        tokens.append((slot, 17))
        size += 17
    yield tokens, (seed * (size // len(seed) + 1))[:size]


def o32(value):
    """Sign extend one 32-bit argument or kernel address on a 64-bit MIPS CPU."""
    word = value & 0xFFFFFFFF
    return word | 0xFFFFFFFF00000000 if word >= 0x80000000 else word


def conversion_mode(vm):
    """Use full-width FPRs only in __ull_to_f. Called on entry to each block."""
    status = reg.UC_MIPS_REG_CP0_STATUS
    entry = o32(ULL_TO_F)
    resume = None

    def select(pc):
        nonlocal resume
        if pc == entry and resume is None:
            # Unicorn 2.1 requires FR=1 for cvt.s.l. The caller needs O32
            # pairs, including for double values constructed with two mtc1.
            resume = vm.reg_read(reg.UC_MIPS_REG_RA)
            vm.reg_write(status, vm.reg_read(status) | FR)
        elif pc == resume:
            resume = None
            vm.reg_write(status, vm.reg_read(status) & ~FR)
        else:
            return False
        # Restart this block in the new mode without resetting the instruction
        # count or the timeout. No instruction has executed in this block yet.
        vm.reg_write(reg.UC_MIPS_REG_PC, pc)
        return True

    return select


def machine(code, *, name="resource", limit=200000, wide=False, wide_fp=False,
            ull_to_f=False, timeout_us=1_000_000):
    """Run O32 calls on mapped buffers, including stack arguments after a3."""
    if wide_fp and not wide:
        raise ValueError("wide_fp requires wide=True")
    if ull_to_f and (not wide or wide_fp):
        raise ValueError("ull_to_f requires wide=True with FR=0")
    mode = uc.UC_MODE_MIPS64 if wide else uc.UC_MODE_MIPS32
    vm = uc.Uc(uc.UC_ARCH_MIPS, mode | uc.UC_MODE_BIG_ENDIAN)
    status = reg.UC_MIPS_REG_CP0_STATUS
    if wide:
        # A 64-bit integer instruction does not require full-width FPRs.
        vm.ctl_set_cpu_model(reg.UC_CPU_MIPS64_MIPS64R2_GENERIC)
        value = vm.reg_read(status)
        vm.reg_write(status, value | FR if wide_fp else value & ~FR)
    extend = o32 if wide else lambda word: word & 0xFFFFFFFF
    vm.mem_map(0, 0x400000)
    for address, body in code.items():
        vm.mem_write(address - RAM, body)
    if ull_to_f:
        select = conversion_mode(vm)
        vm.hook_add(uc.UC_HOOK_BLOCK, lambda cpu, pc, size, data: select(pc))

    def call(pc, *args):
        vm.reg_write(reg.UC_MIPS_REG_SP, extend(STACK))
        vm.reg_write(reg.UC_MIPS_REG_RA, extend(STOP))
        for i, value in enumerate(args):
            if i < 4:
                vm.reg_write(reg.UC_MIPS_REG_A0 + i, extend(value))
            else:
                vm.mem_write(STACK - RAM + 4 * i, struct.pack(">I", value & 0xFFFFFFFF))
        start = extend(pc)
        stop = extend(STOP)
        try:
            vm.emu_start(start, stop, timeout=timeout_us, count=limit)
            if ull_to_f and pc == ULL_TO_F and vm.reg_read(reg.UC_MIPS_REG_PC) == stop:
                # A top-level call ends before the return block runs.
                select(stop)
            if ull_to_f and vm.reg_read(status) & FR:
                raise ValueError(f"{name} returned with unpaired FP registers")
        except uc.UcError as e:
            raise ValueError(f"{name} example failed at {vm.reg_read(reg.UC_MIPS_REG_PC):08X}: {e}") from e
        if vm.reg_read(reg.UC_MIPS_REG_PC) != stop or vm.reg_read(reg.UC_MIPS_REG_SP) != extend(STACK):
            raise ValueError(f"{name} example did not return normally at {pc:08X}")
        return vm.reg_read(reg.UC_MIPS_REG_V0) & 0xFFFFFFFF

    def verify(address, expected):
        if vm.mem_read(address - RAM, len(expected)) != expected:
            raise ValueError(f"{name} example differs at {address:08X}")

    return vm, call, verify


def exercise(results, memory):
    entries = {r.item.address: r.actual for r in results}
    routines = (0x800197D8, 0x800BE940, 0x8001AC7C, 0x8001AF38, 0x8001B1B4)
    vm, call, verify = machine({pc: entries[pc] for pc in routines})

    def skip(machine, address, size, data):
        machine.reg_write(reg.UC_MIPS_REG_V0, 0)
        machine.reg_write(reg.UC_MIPS_REG_PC, machine.reg_read(reg.UC_MIPS_REG_RA))

    # The queue constructors run. Simulate the receive and video/event calls.
    for pc in (0x800BE6E0, 0x800C1CC0, 0x800C0950, 0x8001C0A4, 0x8001C2F0, 0x800C19B0):
        vm.hook_add(uc.UC_HOOK_CODE, skip, begin=pc, end=pc)
    header = memory[HEADER - BOOT:HEADER - BOOT + 0x940]
    vm.mem_write(HEADER - RAM, header)
    call(0x800197D8)
    begin, end = struct.unpack_from(">II", header, 8)
    verify(0x8013E4EC, struct.pack(">4I", MAIN, 0x80198010 - MAIN, begin, end - begin))
    verify(0x8013E510, struct.pack(">H", 36))
    verify(0x8013E4E4, b"\x00\x01")
    verify(0x8013E360 + 16, struct.pack(">II", 16, 0x8013E490))
    verify(HEADER, header)
    for index in range(32):
        if call(0x8001AC7C, index) != HEADER + 0x140 + 64 * index:
            raise ValueError(f"wrong resource name address for slot {index}")
    vm.mem_write(HEADER - RAM + 0x40, bytes(4))
    if call(0x8001AC7C, 0):
        raise ValueError("the missing resource still has a name")
    vm.mem_write(HEADER - RAM + 6, bytes(2))
    call(0x800197D8)
    verify(HEADER + 0xC0, struct.pack(">I", 0x7E75D0 - 0x7BD4E0))
    verify(0x8013E510, b"\x00\x01")
    verify(0x8013E4E4, bytes(2))

    for pc, encode in [(0x8001AF38, packed_bits), (0x8001B1B4, packed_flags)]:
        for tokens, expected in examples():
            payload = encode(tokens)
            vm.mem_write(SOURCE - RAM - 4096 - len(GUARD), GUARD + bytes(4096) + payload + GUARD)
            vm.mem_write(OUTPUT - RAM - len(GUARD), GUARD + bytes(len(expected)) + GUARD)
            if call(pc, SOURCE, OUTPUT) != OUTPUT + len(expected):
                raise ValueError(f"wrong unpacked length for {pc:08X}")
            verify(OUTPUT - len(GUARD), GUARD + expected + GUARD)
            verify(SOURCE - 4096 - len(GUARD), GUARD)
            verify(SOURCE, payload + GUARD)
    print("MIPS resource example passed with both startup paths, 32 name slots and both window decoders")
