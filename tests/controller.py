"""Run the rebuilt PAL input path with synthetic SI replies and interrupt state."""
import struct

import unicorn as uc
from unicorn import mips_const as reg


RAM = 0x80000000
STOP = 0x803FFFF0
STACK = 0x803FF000
PIF = 0x80197BD0
SI_QUEUE = 0x8013E360
ACCESS_QUEUE = 0x80197CA8
HAS_CONTROLLER = 0x800D3EE8
INPUT = 0x80114668
SELECTED = 0x80114630
LAST_BUTTONS = 0x80114634
STATUS = 0x80114638
PRESENT = 0x80114648
FALLBACK_MASK = INPUT + 44
GAP = INPUT + 48
GAP_SIZE = 112
ALTERNATING = 0x80114908
CHANNEL = 2
POISONS = (0xA5, 0x5A)
GUARDS = (
    (0x80114628, 8),
    (0x80114636, 2),
    (0x80114649, 7),
    (GAP, GAP_SIZE),
    (0x80114708, 512),
    (0x80114909, 263),
)


def exercise(results):
    for poison in POISONS:
        _exercise_once(results, poison)
    print("MIPS controller example passed with simulated SI, 16 buttons, read error, fallback mask and dual-poison guards")


def _exercise_once(results, poison):
    vm = uc.Uc(uc.UC_ARCH_MIPS, uc.UC_MODE_MIPS32 | uc.UC_MODE_BIG_ENDIAN)
    vm.mem_map(0, 0x400000)
    entries = {}
    for result in results:
        entries[result.item.address] = result.item.symbol
        vm.mem_write(result.item.address - RAM, result.actual)

    def put(address, data):
        vm.mem_write(address - RAM, data)

    def read(address, size):
        return bytes(vm.mem_read(address - RAM, size))

    def expect(address, wanted):
        actual = read(address, len(wanted))
        if actual != wanted:
            raise ValueError(f"input example at {address:08X} (poison {poison:02X}): {actual.hex()} != {wanted.hex()}")

    def fill_guards():
        for address, size in GUARDS:
            put(address, bytes([poison]) * size)
        put(INPUT + 24, bytes([poison]) * 24)

    def check_guards(*, second_slot=True):
        for address, size in GUARDS:
            expect(address, bytes([poison]) * size)
        if second_slot:
            expect(INPUT + 24, bytes([poison]) * 24)
        else:
            expect(FALLBACK_MASK, bytes([poison]) * 4)

    def args(*words):
        for i, word in enumerate(words):
            vm.reg_write(reg.UC_MIPS_REG_A0 + i, word)

    def call(address, *words):
        if address not in entries:
            raise ValueError(f"missing input example function {address:08X}")
        vm.reg_write(reg.UC_MIPS_REG_SP, STACK)
        vm.reg_write(reg.UC_MIPS_REG_RA, STOP)
        args(*words)
        vm.emu_start(address, STOP, timeout=1_000_000, count=10000)
        if vm.reg_read(reg.UC_MIPS_REG_PC) != STOP or vm.reg_read(reg.UC_MIPS_REG_SP) != STACK:
            raise ValueError(f"{entries[address]} did not return normally")
        return vm.reg_read(reg.UC_MIPS_REG_V0)

    def resume(value):
        vm.reg_write(reg.UC_MIPS_REG_V0, value)
        vm.reg_write(reg.UC_MIPS_REG_PC, vm.reg_read(reg.UC_MIPS_REG_RA))

    def interrupt(machine, address, size, data):
        nonlocal masked
        disabling = address == 0x800C4BE0
        if disabling == masked or (not disabling and machine.reg_read(reg.UC_MIPS_REG_A0) != 1):
            raise ValueError("unbalanced interrupt mask in message queue")
        masked = disabling
        resume(1)

    def dma(machine, address, size, data):
        nonlocal command
        direction = machine.reg_read(reg.UC_MIPS_REG_A0)
        if machine.reg_read(reg.UC_MIPS_REG_A1) != PIF or masked:
            raise ValueError("bad controller DMA arguments")
        if direction == 1:
            command = read(PIF + 3, 1)[0]
            if command not in (0, 1):
                raise ValueError(f"unexpected command {command}")
            for n in range(4):
                expect(PIF + 8 * n, bytes([255, 1, 3 + command, command]))
            expect(PIF + 32, b"\xfe")
            expect(PIF + 60, struct.pack(">I", 1))
        elif direction == 0 and command in (0, 1):
            for n in range(4):
                error = 0x80 if n != CHANNEL or (command == 1 and failed) else 0
                packet = bytes([255, 1, (3 + command) | error, command])
                packet += sample if command else bytes([0, 5, 1, 255])
                put(PIF + n * 8, packet)
        else:
            raise ValueError("controller read without a command")
        transfers.append((direction, command))
        # Deliver an immediate interrupt message via the compiled queue sender.
        args(SI_QUEUE, 1, 0)
        machine.reg_write(reg.UC_MIPS_REG_PC, 0x800C4A90)

    masked = False
    command = None
    transfers = []
    for address in (0x800C4BE0, 0x800C4C00):
        vm.hook_add(uc.UC_HOOK_CODE, interrupt, begin=address, end=address)
    vm.hook_add(uc.UC_HOOK_CODE, dma, begin=0x800CA8D0, end=0x800CA8D0)
    call(0x800BE940, SI_QUEUE, 0x8013E490, 16)
    put(0x80197C10, bytes([255, 4]))
    put(HAS_CONTROLLER, b"\x01")
    put(ALTERNATING, b"\x00")
    fill_guards()

    # Selection skips a controller with the no-response bit.
    put(PRESENT, bytes([0b1101]))
    put(STATUS + 3, b"\x08")
    call(0x80014550)
    expect(SELECTED, struct.pack(">i", CHANNEL))
    expect(HAS_CONTROLLER, b"\x01")
    expect(ALTERNATING, b"\x00")
    check_guards()
    for mask in [0, 0xFFFF, *(1 << i for i in range(16))]:
        failed = False
        transfers.clear()
        sample = struct.pack(">Hbb", mask, -128, 127)
        if call(0x800145D4) != INPUT or transfers != [(1, 0), (0, 0), (1, 1), (0, 1)] or masked:
            raise ValueError("unexpected controller transfer sequence")
        expect(SI_QUEUE + 8, bytes(4))
        expect(ACCESS_QUEUE + 8, struct.pack(">I", 1))
        expect(STATUS + 4 * CHANNEL, bytes([5, 0, 1, 0]))
        expect(LAST_BUTTONS, struct.pack(">H", mask))
        state = struct.pack(">hh", -128, 127) + bytes((mask >> i) & 1 for i in range(16))
        state += struct.pack(">I", mask)
        expect(INPUT, state)
        expect(ALTERNATING, b"\x00")
        check_guards()
        call(0x80017B50, 0x80200000)
        expect(0x80200000, struct.pack(">I", 0x1000000 if mask & 0x2002 else 0))

    last_mask = struct.pack(">H", 0x8000)
    failed = True
    sample = bytes(4)
    call(0x800145D4)
    expect(INPUT, state)
    expect(LAST_BUTTONS, last_mask)
    expect(ALTERNATING, b"\x00")
    check_guards()

    put(PRESENT, b"\0")
    call(0x80014550)
    expect(SELECTED, b"\xff" * 4)
    expect(HAS_CONTROLLER, b"\x00")
    expect(LAST_BUTTONS, last_mask)
    expect(ALTERNATING, b"\x00")
    check_guards()

    transfers.clear()
    put(INPUT + 24, bytes([poison]) * 24)
    for toggle in (1, 0, 1):
        call(0x800145D4)
        buttons = bytearray(16)
        buttons[8] = buttons[11] = 1
        buttons[1] = toggle
        expect(INPUT, bytes(4) + buttons + bytes(4))
        expect(INPUT + 24, bytes(20))
        expect(FALLBACK_MASK, bytes([poison]) * 4)
        expect(LAST_BUTTONS, last_mask)
        expect(ALTERNATING, bytes([toggle]))
        check_guards(second_slot=False)
    if transfers or masked:
        raise ValueError("unexpected SI activity without a controller")
