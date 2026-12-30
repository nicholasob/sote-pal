"""Pass the rebuilt loader's actual CPU state to the bounded main-program tests."""
from dataclasses import dataclass, replace
import struct

from unicorn import mips_const as reg
from resources import machine as boot_machine, o32
from rom import BOOT, BOOT_DATA, DISTANCE_TABLES, MAIN, loader_parts, original
from startup import BASE, CLEAR, ENTRY, STACK, TEMP, load, machine

END = 0x800EFD00
WORK = 0x80001BC0
POINTERS = DISTANCE_TABLES - 32
LINKED = 0x80001BD0  # start of the .data in src/boot_main.c
REGS = (*range(reg.UC_MIPS_REG_ZERO, reg.UC_MIPS_REG_ZERO + 32),
        reg.UC_MIPS_REG_HI, reg.UC_MIPS_REG_LO)
NMI = b"\xA5" * 64


@dataclass(frozen=True)
class Handoff:
    pc: int
    registers: tuple
    low: bytes
    decoder: bytes
    main: bytes
    clear: bytes

    def check(self, code, reset=0):
        """Check static image bytes before mounting hardware models or fixtures."""
        if (len(self.low) != BOOT_DATA + 16 - BASE or len(self.registers) != len(REGS)
                or len(self.decoder) != MAIN - WORK or len(self.main) != END - MAIN):
            raise ValueError("incomplete handoff snapshot")
        if (self.pc != ENTRY or self.registers[29] != STACK - 0x30
                or self.registers[31] != 0x80001258):
            raise ValueError("wrong loader entry, stack or return address")
        if any(self.registers[i] for i in (*range(16, 24), 28, 30, 32, 33)):
            raise ValueError("unexpected loader register state")
        if (self.low[0x308:0x310] != struct.pack(">II", 0x10000000, reset)
                or self.low[0x31C:0x35C] != NMI):
            raise ValueError("loader changed IPL state")
        header = struct.unpack_from(">4sHHII", self.low, BOOT_DATA - BASE)
        if header != (b"Ogre", 0x1000, 1, 0x2A40, 0x84350):
            raise ValueError("wrong PAL header at handoff")
        if self.clear != bytes(BASE + CLEAR - END):
            raise ValueError("uncleared RAM at handoff")
        offsets = (0x142B4, 0x13278, 0xF270, 0x7268, 0x3260, 0x225C, 0x1888, 0x9D4)
        # Only the bit buffer (a word) and the remaining count (a byte)
        # may change before the workspace pointers.
        for start, stop in ((LINKED, 0x80001BD4), (0x80001BD9, POINTERS)):
            if any(self.decoder[start - WORK:stop - WORK]):
                raise ValueError(f"altered loader storage at {start:08X}")
        workspace = struct.unpack_from(">8I", self.decoder, POINTERS - WORK)
        if workspace != tuple(TEMP - n for n in offsets):
            raise ValueError("wrong live decoder pointers")
        for pc, body in code.items():
            end = pc + len(body)
            if BOOT <= pc < end <= BOOT_DATA:
                actual = self.low[pc - BASE:end - BASE]
            elif LINKED <= pc < end <= MAIN:
                # The linked initializer precedes the writes to the bit reader
                # and the eight pointers. Check its zero fields and the
                # surviving tables.
                initial = bytes(DISTANCE_TABLES - LINKED) + self.decoder[DISTANCE_TABLES - WORK:]
                actual = initial[pc - LINKED:end - LINKED]
            elif MAIN <= pc < end <= END:
                actual = self.main[pc - MAIN:end - MAIN]
            else:
                raise ValueError(f"unverified handoff range at {pc:08X}")
            if actual != body:
                i = next(i for i, (a, b) in enumerate(zip(actual, body)) if a != b)
                raise ValueError(f"linked bytes differ from loader at {pc+i:08X}")

    def install(self, vm, code):
        # The second machine has 4 MiB. Keep the synthetic directory and
        # unmapped main ranges empty. Install only selected linked ranges
        # and test helpers after the clear, including relocated OS models.
        vm.mem_write(0, self.low)
        vm.mem_write(WORK - BASE, self.decoder)
        vm.mem_write(END - BASE, self.clear)
        for pc, body in code.items():
            if pc >= MAIN:
                vm.mem_write(pc - BASE, body)
        for register, value in zip(REGS[1:], self.registers[1:]):
            vm.reg_write(register, o32(value))
        return self.pc


def capture(results, reset=0):
    data = original()
    loader = [r for r in results if r.item.address < MAIN]
    code = loader_parts(loader)
    vm = machine(data, code)
    vm.mem_write(0x308, struct.pack(">II", 0x10000000, reset))
    vm.mem_write(0x31C, NMI)
    vm.mem_write(BOOT_DATA - BASE, data[0x1E70:0x1E80])
    vm.reg_write(reg.UC_MIPS_REG_RA, 0x81234560)  # sentinel
    # load verifies the decoded SHA-256, full linear clear and end guard in
    # a 5 MiB address space. The saved return address is inside that clear.
    main = load(data, code, vm=vm)
    if MAIN + len(main) != END:
        raise ValueError("unexpected loader extent")
    state = Handoff(vm.reg_read(reg.UC_MIPS_REG_PC), tuple(map(vm.reg_read, REGS)),
                    bytes(vm.mem_read(0, BOOT_DATA + 16 - BASE)),
                    bytes(vm.mem_read(WORK - BASE, MAIN - WORK)), main,
                    bytes(vm.mem_read(END - BASE, BASE + CLEAR - END)))
    state.check(code, reset)
    return state


def controls(state, code):
    """Distinguish a broken transfer from a later error in the boot path."""
    # Check the transfer itself against a machine filled with a nonzero
    # marker. A fresh zeroed VM could hide a missing write of the clear.
    vm, _, verify = boot_machine({}, name="loader transfer", wide=True)
    vm.mem_write(0, b"\x75" * CLEAR)
    if state.install(vm, code) != ENTRY:
        raise ValueError("loader start address lost")
    if tuple(vm.reg_read(r) for r in REGS) != tuple(map(o32, state.registers)):
        raise ValueError("lost register in loader transfer")
    verify(BASE, state.low)
    verify(BOOT_DATA + 16, b"\x75" * (WORK - BOOT_DATA - 16))
    verify(WORK, state.decoder)
    verify(END, state.clear)
    for address, blob in code.items():
        if address >= MAIN:
            verify(address, blob)
    regs = list(state.registers)
    regs[29] += 16
    saved_regs = list(state.registers)
    saved_regs[16] ^= 1
    pc = next(a for a, body in code.items() if a <= ENTRY < a + len(body))

    def flip(data, i):
        return data[:i] + bytes([data[i] ^ 1]) + data[i+1:]

    cases = (
        (replace(state, main=state.main[:-1]), code, "incomplete handoff"),
        (replace(state, pc=state.pc + 4), code, "wrong loader entry"),
        (replace(state, registers=tuple(regs)), code, "stack or return"),
        (replace(state, registers=tuple(saved_regs)), code, "loader register state"),
        (replace(state, low=flip(state.low, 0x308)), code, "IPL state"),
        (replace(state, low=state.low[:0x1274] + b"\0" + state.low[0x1275:]), code, "PAL header"),
        (replace(state, clear=flip(state.clear, STACK - 0x1C - END)), code, "uncleared RAM"),
        (replace(state, clear=flip(state.clear, STACK - 0x98 - END)), code, "uncleared RAM"),
        (replace(state, decoder=flip(state.decoder, LINKED - WORK)), code, "altered loader storage at 80001BD0"),
        (replace(state, decoder=flip(state.decoder, POINTERS - WORK - 1)), code, "altered loader storage at 80001BD9"),
        (replace(state, decoder=flip(state.decoder, POINTERS - WORK)), code, "decoder pointers"),
        (state, {**code, pc: flip(code[pc], ENTRY - pc)}, "differ from loader at 80019120"),
    )
    for sample, image, message in cases:
        try:
            sample.check(image)
        except ValueError as exc:
            if message not in str(exc):
                raise
        else:
            raise ValueError(f"missed altered handoff ({message})")
    return len(cases)
