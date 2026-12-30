"""Follow the loader handoff through OS startup and the first manager waits.

The linked C runs with a synthetic cartridge clock, serial replies and VI lines.
IDO builds the MIPS processor helpers and the C interrupt mask table.
"""
import struct

import handoff

import unicorn as uc
from unicorn import mips_const as reg
from contexts import (ACTIVE, DISPATCH, EVENTS, EXCEPTION, INSERT, POP, READY,
                      SENTINEL, THREAD_RETURN, YIELD)
from processor import (Hardware, STATUS, HI, FPC, GET_STATUS, SET_STATUS, SET_FPC,
                       DISABLE, RESTORE, MAP_DEBUG, WRITEBACK, ICACHE, MI,
                       MASK_TABLE, LOOKUP, U32)
from linked import boot_image
from os_calls import REMOVE as REMOVE_THREAD
from resources import RAM, o32, machine
from startup import ENTRY

IDLE, MAIN, HOLD = 0x800191BC, 0x80019308, 0x800192A4
VI_PROC, PI_PROC, RESUME = 0x800C17D4, 0x800CB2B0, 0x800C1C64
IDLE_T, MAIN_T, VI_T, PI_T = 0x80114A10, 0x80114CC0, 0x801957F0, 0x80196A00
VI_MGR, PI_MGR = 0x800E91C0, 0x800E91E0
VI_Q, PI_Q, DMA_Q, ACCESS_Q = 0x801969A0, 0x80116F80, 0x80197BB0, 0x80197D08
SI, PI, PIF, CART, VI = 0x04800018, 0x04600010, 0x1FC007FC, 0x10000004, 0x04400000
BZERO, EPC = 0x800C9A80, 14

ROUTINES = {
    ENTRY, IDLE, 0x8001C2B4, 0x8001C2C0, 0x800C0690, 0x800C13B0, 0x800C1500,
    0x800C1BA0, 0x800C9860, 0x800C98B0, 0x800C99E0, 0x800CEC20, 0x800C0538,
    0x800C0438, 0x800C1650, VI_PROC, 0x800C19B0, 0x800C12A0, 0x800CA980,
    0x800BEBC0, 0x800CACE0, 0x800C1A20, PI_PROC, 0x800CB110, 0x800BE940,
    0x800BE6E0, 0x800C4A90, 0x800C0950, 0x800CB0E0, 0x800CB100, REMOVE_THREAD,  # initial thread lists
}
CPU = {GET_STATUS, SET_STATUS, SET_FPC, WRITEBACK, ICACHE, MAP_DEBUG, BZERO,
       DISABLE, RESTORE, INSERT, POP, DISPATCH, YIELD, LOOKUP}


def exercise(results, sections, items, memory, mask_table):
    code, sizes = boot_image(results, sections, items, memory, ROUTINES, CPU,
                             code_slices=[(EXCEPTION, 16)])
    if code.get(MASK_TABLE) != mask_table:
        raise ValueError("first boot lost the compiled MI mask table")
    cold = handoff.capture(results)
    warm = handoff.capture(results, reset=1)
    cold.check(code)
    warm.check(code, reset=1)
    for reset, clock, hold in [(0, 0, 0), (1, 0x0320000F, 0), (0, 15, 1)]:
        run(code, sizes, reset, clock, hold, warm if reset else cold)
    return cold


def run(code, sizes, reset, clock, hold, state):
    vm, _, verify = machine({}, name="boot", wide=True)
    entry = state.install(vm, code)
    ops = Hardware()
    cp = ops.control
    cp.update({STATUS: 0xFF01, HI: 0x1A, FPC: 0})
    writes, reads, switches, entries = [], [], [], []
    stamps, blanks = [], []
    status = [1, 2, 0, 2, 0] if reset else [0, 0]
    replies = {PI: iter([3, 2, 1, 0]), SI: iter(status), PIF: iter([0x12340410]),
               CART: iter([clock]), VI + 0x10: iter([18, 11, 10, 0])}

    def read(cpu, offset, size, base):
        addr = base + offset
        reads.append((addr, size))
        if addr == MI:
            if not switches or writes.count((MI, 4, 0xAAA)) != len(switches):
                raise ValueError("MI read without all six sources enabled")
            return 0x3F
        value = next(replies[addr], None) if addr in replies else None
        if value is None:
            raise ValueError(f"unexpected startup read at {addr:08X}")
        return value

    def write(cpu, offset, size, value, base):
        writes.append((base + offset, size, value & U32))

    for addr in (SI, PI, PIF, CART, MI, VI):
        base = addr & ~4095
        vm.mmio_map(base, 4096, read, base, write, base)

    def reg32(number):
        return vm.reg_read(number) & U32

    def dispatch(cpu, pc, size, _):
        cp[STATUS] &= ~2
        target = cp[EPC] & U32
        running, = struct.unpack(">I", cpu.mem_read(ACTIVE - RAM, 4))
        if not switches:
            verify(IDLE_T, struct.pack(">7I", SENTINEL, 10, READY, SENTINEL, 4 << 16, 1, 0))
            verify(READY, struct.pack(">4I", SENTINEL, IDLE_T, IDLE_T, 0))
        switches.append((target, running, reg32(reg.UC_MIPS_REG_SP),
                         reg32(reg.UC_MIPS_REG_A0), cp[STATUS]))
        cpu.reg_write(reg.UC_MIPS_REG_PC, o32(target))

    ops.intercept(vm, {o32(pc): code[pc] for pc in CPU}, eret=dispatch)

    def block(cpu, pc, size, _):
        pc &= U32
        if pc in (MAIN, HOLD):
            cpu.emu_stop()
        elif not any(a <= pc and pc + size <= a + n for a, n in sizes.items()):
            raise ValueError(f"unexpected startup block {pc:08X}")
        elif pc in sizes:
            entries.append(pc)
            if pc in (0x8001C2C0, 0x8001C2B4):
                stamps.append((pc, reg32(reg.UC_MIPS_REG_A0)))
            if pc == 0x800C19B0:
                blanks.append(reg32(reg.UC_MIPS_REG_A0))

    vm.hook_add(uc.UC_HOOK_BLOCK, block)
    vm.mem_write(EVENTS - RAM, b"\xA5" * 128)
    verify(0x800D5B60, bytes(2))
    if hold:
        vm.mem_write(0xD5B60, struct.pack(">H", hold))
    before = vm.mem_read(0, 0x400000)
    vm.emu_start(o32(entry), o32(THREAD_RETURN), timeout=1_000_000, count=100000)
    # The thread removal object supplies the initial lists. This path never removes a thread.
    expected = sizes.keys() - {REMOVE_THREAD}
    if reg32(reg.UC_MIPS_REG_PC) != (HOLD if hold else MAIN) or set(entries) != expected:
        difference = sorted(hex(a) for a in set(entries) ^ expected)
        raise ValueError(f"startup trace at {reg32(reg.UC_MIPS_REG_PC):08X} differs at {difference}")

    records = [0x80116E70, 0x80116EC0, 0x80116F10]
    if stamps != [(f, a) for f in (0x8001C2C0, 0x8001C2B4) for a in records] or blanks != [1] * 3:
        raise ValueError("unexpected startup log or VI blank calls")

    # The VI and PI managers start at higher priority and yield to idle on
    # their empty queues. Dropping idle to priority zero releases main.
    want = [(IDLE, IDLE_T, 0x80114CB0, 0, 0xFF01),
            (VI_PROC, VI_T, 0x80196990, VI_MGR, 0xFF01),
            (RESUME, IDLE_T, 0x80114C38, 0, 0xFF00),
            (PI_PROC, PI_T, 0x80197BA0, PI_MGR, 0xFF01),
            (RESUME, IDLE_T, 0x80114C38, 0, 0xFF00)]
    if not hold:
        want.append((MAIN, MAIN_T, 0x80116E60, 0, 0xFF01))
        if reg32(reg.UC_MIPS_REG_RA) != THREAD_RETURN:
            raise ValueError("main did not inherit the thread exit stub")
    if switches != want or cp[STATUS] != 0xFF01 or cp[FPC] != 0x01000800:
        raise ValueError(f"unexpected startup dispatch {switches}")
    if ops.tlb != {31: (o32(0xC0000000), 0, 0x02000017, 1)} or cp[HI] != 0x1A:
        raise ValueError("debug mapping or EntryHi restoration changed")
    cache = [(t[1], t[2]) for t in ops.trace if t[0] == "cpuCache"]
    if cache != [(op, RAM + i) for op, step in [(25, 16), (16, 32)] for i in range(0, 400, step)]:
        raise ValueError("wrong exception vector cache ranges")

    si = [SI, SI, SI, PIF, SI, SI] if reset else [SI, PIF, SI]
    ports = si + [PI] * 4 + [CART] + [VI + 16] * 4 + [MI] * (len(want) - 1)
    if reads != [(addr, 4) for addr in ports]:
        raise ValueError(f"unexpected startup polling {reads}")
    vi = [(0, 0), (4, 0x27F), (8, 320), (20, 0x0404233A), (24, 0x271),
          (28, 0x00150C69), (32, 0x0C6F0C6E), (36, 0), (40, 0x002F0260),
          (44, 0x0009026B), (12, 2), (48, 0x200), (52, 0x35C), (0, 0x311E)]
    mask = [(MI, 4, 0xAAA)]
    io = [(PIF, 4, 0x12340418)] + mask + [(VI + off, 4, v) for off, v in vi]
    if writes != io + mask * (len(want) - 1):
        raise ValueError(f"startup serial, interrupt or VI writes changed {writes}")

    def words(addr, *values):
        verify(addr, struct.pack(f">{len(values)}I", *values))

    for addr in (RAM, RAM + 128, RAM + 256, RAM + 384):
        verify(addr, code[EXCEPTION])
    verify(RAM + 0x31C, bytes([0xA5 if reset else 0]) * 64)
    words(0x80195720, 1)
    words(0x800E90F0, 0, ((clock & ~15) or 62500000) * 3 // 4)
    words(0x800E9160, 0x800E9130, 0x800E9100, 0, 49656530)
    for addr in (0x800E919C, 0x800E91B0):
        words(addr, 0x35C, 0x2F0260)
    words(VI_MGR, 1, VI_T, VI_Q, VI_Q, 0, 0)
    words(PI_MGR, 1, PI_T, PI_Q, DMA_Q, ACCESS_Q, 0x800CB1D0)
    words(VI_Q, VI_T, SENTINEL, 0, 0, 5, 0x801969B8)
    words(PI_Q, PI_T, SENTINEL, 0, 0, 8, 0x80116F60)
    words(DMA_Q, SENTINEL, SENTINEL, 0, 0, 1, 0x80197BC8)
    words(ACCESS_Q, SENTINEL, SENTINEL, 1, 0, 1, 0x80197D00)
    words(0x80197CC0, 0x80197CC0, 0x80197CC0, 0, 0, 0, 0, 0, 0)
    events = bytearray(b"\xA5" * 128)
    struct.pack_into(">II", events, 3 * 8, VI_Q, 0x801969E8)
    struct.pack_into(">II", events, 7 * 8, VI_Q, 0x801969D0)
    struct.pack_into(">II", events, 8 * 8, DMA_Q, 0x22222222)
    verify(EVENTS, events)
    words(READY, SENTINEL if hold else IDLE_T, MAIN_T, IDLE_T if hold else MAIN_T, 0)

    def thread(addr, nxt, prio, queue, prev, state, tid, pc, sp, ra):
        words(addr, nxt, prio, queue, prev, state << 16, tid, 0)
        words(addr + 0xF0, U32, sp)
        words(addr + 0x100, U32, ra)
        words(addr + 0x118, 0xFF03 if ra == THREAD_RETURN else 0xFF02, pc)
        words(addr + 0x128, 0x3F, 0x01000800)

    wait = 0x800BE748
    thread(VI_T, SENTINEL, 254, VI_Q, IDLE_T, 8, 0, wait, 0x80196930, wait)
    thread(PI_T, SENTINEL, 150, PI_Q, VI_T, 8, 0, wait, 0x80197B40, wait)
    thread(IDLE_T, SENTINEL, 0, READY, SENTINEL, 4 if hold else 2, 1, RESUME,
           0x80114C38 if hold else 0x80114C68, RESUME)
    thread(MAIN_T, 0 if hold else IDLE_T, 10, 0 if hold else READY, PI_T,
           1 if hold else 4, 3, MAIN, 0x80116E60, THREAD_RETURN)

    # Compare every byte outside the documented changes, including unused
    # stacks, the manager alignment holes and the next object in each unit.
    writable = [(0x0, 16), (0x80, 16), (0x100, 16), (0x180, 16), (0x31C, 64),
                (0xE90F0, 8), (0xE9100, 112), (0xE919C, 8), (0xE91B0, 8),
                (0xE91C0, 24), (0xE91E0, 24), (0xE9AD8, 12), (0xE9EA0, 4),
                (0x114980, 0x60), (0x114A10, 0x1B0), (0x114BE0, 0xE0),
                (0x114CC0, 0x1B0), (0x116F80, 24), (0x195720, 4), (0x195730, 128),
                (0x1957F0, 0x1B0), (0x1968A0, 0x100), (0x1969A0, 24),
                (0x1969D0, 20), (0x1969E8, 20), (0x1969FC, 2), (0x196A00, 0x1B0),
                (0x197AB0, 0x100), (0x197BB0, 24), (0x197CC0, 52),
                (0x197D00, 4), (0x197D08, 24)]
    after = vm.mem_read(0, len(before))
    for base, size in writable:
        before[base:base + size] = after[base:base + size]
    if before != after:
        offset = next(i for i, pair in enumerate(zip(before, after)) if pair[0] != pair[1])
        raise ValueError(f"stray startup change at {RAM + offset:08X}")
