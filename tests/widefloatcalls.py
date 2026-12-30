"""O32 integer and floating-point conversions in the PAL run-time library."""
import struct

import unicorn as uc
from unicorn import mips_const as reg

from rebuild import verified_image
from resources import FR, RAM, STACK, STOP, ULL_TO_F, machine, o32

D_TO_LL, F_TO_LL = 0x800C3300, 0x800C331C
D_TO_ULL, F_TO_ULL = 0x800C3338, 0x800C33D8
LL_TO_D, LL_TO_F, ULL_TO_D = 0x800C3474, 0x800C348C, 0x800C34A4
ROUTINES = {D_TO_LL, F_TO_LL, D_TO_ULL, F_TO_ULL, LL_TO_D, LL_TO_F, ULL_TO_D, ULL_TO_F}
STATUS, FCSR = reg.UC_MIPS_REG_CP0_STATUS, reg.UC_MIPS_REG_FCSR
F0 = reg.UC_MIPS_REG_F0
MASK = 0xFFFFFFFF


def conversion_sites(image, items):
    """Locate only the ten long conversions. Four occupy branch delay slots."""
    sites = {}
    for item in items:
        body = next(data[item.address - base:item.address - base + item.size]
                    for base, data in image.items() if base <= item.address and
                    item.address + item.size <= base + len(data))
        for i, (word,) in enumerate(struct.iter_unpack(">I", body)):
            if word >> 26 != 0x11:
                continue
            fmt, op = (word >> 21) & 31, word & 63
            if not (fmt in (16, 17) and op in (9, 37) or fmt == 21 and op in (32, 33)):
                continue
            pc = item.address + 4 * i
            # cvt.s.l and cvt.d.l follow jr ra or bgez. Keep each pair together.
            first = pc - 4 if fmt == 21 else pc
            src, dst = F0 + ((word >> 11) & 31), F0 + ((word >> 6) & 31)
            sites[first] = (pc, src, dst, fmt != 16, op != 32)
    return sites


def run_cases(image, items, *, only=None):
    vm, call, _ = machine(image, name="wide conversions", wide=True, limit=150)
    sites = conversion_sites(image, items)
    ends = {item.address: item.address + item.size for item in items}
    seen = set()
    active = None
    entry = None
    read, write = vm.reg_read, vm.reg_write

    def pair(r):
        return ((read(r + 1) & MASK) << 32) | (read(r) & MASK)

    def convert(cpu, address, size, data):
        # Unicorn 2.1 requires FR=1 only for the .l conversion. Pack its
        # input pair, run the instruction and unpack its result before any
        # further operation. Keep FCSR, branches and delay slots live.
        nonlocal active
        pc = address & MASK
        if pc != STOP and not entry <= pc < ends[entry]:
            raise ValueError(f"{entry:08X} ran outside its body at {pc:08X}")
        if active is not None:
            start, last, src, dst, high = active
            if start <= pc <= last:
                return
            active = None
            write(STATUS, read(STATUS) & ~FR)
            if src != dst:
                write(src, read(src) & MASK)
            if high:
                write(dst + 1, (read(dst) >> 32) & MASK)
            write(dst, read(dst) & MASK)
        elif pc in sites:
            last, src, dst, wide_input, high = sites[pc]
            seen.add(pc)
            active = pc, last, src, dst, high
            if wide_input:
                write(src, pair(src))
            write(STATUS, read(STATUS) | FR)
        else:
            return
        write(reg.UC_MIPS_REG_PC, address)

    vm.hook_add(uc.UC_HOOK_CODE, convert)

    def store(cpu, access, addr, size, value, data):
        addr = (addr & MASK) | RAM
        if entry < LL_TO_D or not (STACK <= addr and addr + size <= STACK + 8):
            raise ValueError(f"conversion store outside argument homes at {addr:08X}")

    vm.hook_add(uc.UC_HOOK_MEM_WRITE, store)

    def invoke(pc, bits, csr=0):
        nonlocal entry
        entry = pc
        for r in range(F0, F0 + 14):
            write(r, 0xDEADBEEF)
        write(FCSR, csr)
        if pc < LL_TO_D:
            write(reg.UC_MIPS_REG_F12, bits & MASK)
            write(reg.UC_MIPS_REG_F13, bits >> 32 & MASK)
            call(pc, 0x98765432, 0xABCDEF01)
        else:
            call(pc, bits >> 32 & MASK, bits & MASK)
        # When jr returns at STOP there is no next code hook.
        convert(vm, o32(STOP), 0, None)
        if read(STATUS) & FR:
            raise ValueError("conversion left a wide register active")
        if pc in (D_TO_ULL, F_TO_ULL) and read(FCSR) != csr:
            raise ValueError(f"{pc:08X} failed to restore FCSR")

    for tag, signed, unsigned, largest in (("d", D_TO_LL, D_TO_ULL, (1 << 64) - 2048),
                                           ("f", F_TO_LL, F_TO_ULL, (1 << 64) - (1 << 40))):
        for pc in (signed, unsigned):
            if only is not None and pc != only:
                continue
            edge = (0, 1 << 63, largest) if pc == unsigned else (-1.9, -(1 << 63), largest // 2)
            for number in (-0.0, 0.875, 1.99, 2**31 + 1, 2**32, 2**55, *edge):
                packed = struct.pack(">" + tag, number)
                expected = int(struct.unpack(">" + tag, packed)[0])
                for csr in ((0, 2, 3, 0x01000800) if pc == unsigned else (0, 2)):
                    invoke(pc, int.from_bytes(packed, "big"), csr)
                    v0, v1 = read(reg.UC_MIPS_REG_V0), read(reg.UC_MIPS_REG_V1)
                    if (v0, v1) != (o32((expected >> 32) & MASK), o32(expected & MASK)):
                        raise ValueError(f"{pc:08X}({number}) returned {v0:X}/{v1:X}, expected {expected}")

    for tag, signed, unsigned in (("d", LL_TO_D, ULL_TO_D), ("f", LL_TO_F, ULL_TO_F)):
        # Integers one away from ties expose double rounding through a host double.
        near = (1 << 54) + (1 << 30)
        for pc in (signed, unsigned):
            if only is not None and pc != only:
                continue
            for number in (0, 1, -1, 2**24 + 1, 2**24 + 3, 2**32 - 1, 2**53 + 1, 2**53 + 3,
                           near - 1, near, near + 1, -near - 1, -(1 << 32), -(1 << 32) + 1,
                           2**63 - 1, -(2**63), -(2**63) + 1024):
                invoke(pc, number)
                # The PAL unsigned helpers convert a signed value, then add
                # 2^32 if its sign bit was set. Round at each step.
                value = rounded_int(number, 24 if tag == "f" else 53)
                if pc == unsigned and number < 0:
                    value += 1 << 32
                expected = int.from_bytes(struct.pack(">" + tag, value), "big")
                actual = pair(F0) if tag == "d" else read(F0) & MASK
                if actual != expected:
                    raise ValueError(f"{pc:08X}({number}) returned {actual:X}, expected {expected:X}")
    if only is None and (len(seen) != 10 or seen != set(sites)):
        raise ValueError("missed a long conversion")


def rounded_int(n, precision):
    """Round once to a representable integer, using ties to even."""
    shift = max(0, abs(n).bit_length() - precision)
    unit = 1 << shift
    q, remainder = divmod(n, unit)
    if 2 * remainder > unit or (2 * remainder == unit and q & 1):
        q += 1
    return q * unit


def exercise(results, sections):
    chosen = [r for r in results if r.item.address in ROUTINES and r.passed]
    if {r.item.address for r in chosen} != ROUTINES:
        raise ValueError("need all eight wide conversions")
    image = verified_image(chosen, sections)
    items = [r.item for r in chosen]
    run_cases(image, items)
    print("MIPS wide conversions passed all eight helpers, O32 pairs, FCSR and rounding boundaries")

    # Mutate only a private linked image. Require a diagnostic from the affected helper.
    errors = ((0x800C34BC, 0x41F0 ^ 0x43F0, ULL_TO_D, "("),  # add 2^64
              (0x800C34F0, 0x4F80 ^ 0x5F80, ULL_TO_F, "("),
              (0x800C33C4, 14 << 16, D_TO_ULL, " failed to restore FCSR"),  # ctc1 zero
              (0x800EEEF0, 0x80000000, D_TO_ULL, "("),  # lose top bit of unsigned result
              (0x800EEEF8, 0x80000000, F_TO_ULL, "("))
    for address, delta, target, reason in errors:
        base = next(a for a, data in image.items() if a <= address and address + 4 <= a + len(data))
        body = bytearray(image[base])
        bits, = struct.unpack_from(">I", body, address - base)
        struct.pack_into(">I", body, address - base, bits ^ delta)
        try:
            run_cases({**image, base: bytes(body)}, items, only=target)
        except ValueError as exc:
            if not str(exc).startswith(f"{target:08X}{reason}"):
                raise
        else:
            raise ValueError(f"missed conversion error at {address:08X}")
    return len(errors)
