"""Exercise rebuilt PAL controller init with real OS timing, timer and SI DMA helpers."""
import struct
import unicorn as uc
from unicorn import mips_const as reg
from rebuild import verified_image
from os_calls import REMOVE as REMOVE_THREAD
from resources import GUARD, RAM, STOP, machine, o32

CONT_SET_CH, CONT_INIT, SET_TIMER = 0x800C2090, 0x800C2100, 0x800CA250
SI_RAW_DMA, SI_BUSY, CLOCK_DATA_FN = 0x800CA8D0, 0x800CEC20, 0x800C0690
TIMER_INIT, TIMER_ISR, CREATE_MQ, SEND_MESG = 0x800CACE0, 0x800CAD6C, 0x800BE940, 0x800C4A90
ROUTINES = {
    CONT_SET_CH, CONT_INIT, SET_TIMER, SI_RAW_DMA, SI_BUSY, 0x800BEBC0,
    TIMER_INIT, TIMER_ISR, 0x800CAEE4, 0x800CAF58, 0x800CB6A0,
    0x800BE6E0, SEND_MESG, CREATE_MQ, 0x800CA810, 0x800CA860, 0x800CA8A4,
    0x800C22FC, 0x800C23CC, 0x800C0438, 0x800C0538, CLOCK_DATA_FN, REMOVE_THREAD,
}
DISABLE, RESTORE, GET_COUNT, SET_COMPARE = 0x800C4BE0, 0x800C4C00, 0x800C3510, 0x800CEC50
DCACHE_WB, DCACHE_INV, YIELD = 0x800C2010, 0x800BE520, 0x800C52A0
HOOKS = {DISABLE, RESTORE, GET_COUNT, SET_COMPARE, DCACHE_WB, DCACHE_INV, YIELD}
PIF, LAST_CMD, EEPROM_MQ, EEPROM_BUF = 0x80197BD0, 0x80197C10, 0x80197C38, 0x80197C50
SI_ACCESS_MQ, SI_QUEUE, SI_MSGS = 0x80197CA8, 0x8013E360, 0x8013E490
STATUS, PRESENT, CONT_DONE, SI_MMIO, POWER_UP = 0x80114638, 0x80114648, 0x800E9200, 0x04800000, 31250000
WANT_IO = [("wb", PIF, 64), ("dma_w", 0xFF), ("dma_r", 0xFF), ("inv", PIF, 64)]


def exercise(results, sections):
    selected = [r for r in results if r.item.address in ROUTINES and r.passed]
    if {r.item.address for r in selected} != ROUTINES:
        raise ValueError("coldpad missing required compiled routines")
    vm, call, verify = machine(verified_image(selected, sections), name="coldpad", limit=200000, wide=True)
    vm.mem_map(SI_MMIO, 0x1000)
    ranges = [(r.item.address, r.item.address + r.item.size) for r in selected if r.item.address != CLOCK_DATA_FN]
    executed, fault, ie, cp0_count, pending_cmp = set(), None, 1, 1250000, None
    si_dram, si_irq, replies, compares, io_log = None, None, [], [], []

    def put(addr, data):
        vm.mem_write(addr - RAM, bytes(data))

    def on_block(cpu, pc, size, data):
        nonlocal fault
        pc32 = pc & 0xFFFFFFFF
        if pc32 in ROUTINES:
            executed.add(pc32)
        if pc32 != STOP and pc32 not in HOOKS and not any(a <= pc32 < b for a, b in ranges):
            fault = pc32
            cpu.emu_stop()

    def on_hw(cpu, pc, size, data):
        nonlocal ie, cp0_count, pending_cmp, si_irq
        pc32 = pc & 0xFFFFFFFF
        a0, a1 = (cpu.reg_read(reg.UC_MIPS_REG_A0 + i) & 0xFFFFFFFF for i in (0, 1))
        res = 0
        if pc32 == DISABLE:
            res, ie = ie, 0
        elif pc32 == RESTORE:
            ie = a0 & 1
        elif pc32 == GET_COUNT:
            res = cp0_count
        elif pc32 == SET_COMPARE:
            compares.append(a0)
            pending_cmp = a0 or None
        elif pc32 in (DCACHE_WB, DCACHE_INV):
            if a0 != PIF or a1 != 64:
                raise ValueError(f"unexpected cache op {a0:08X} size {a1}")
            io_log.append(("wb" if pc32 == DCACHE_WB else "inv", a0, a1))
        elif pc32 == YIELD:
            if ie != 0:
                raise ValueError("yield called with interrupts enabled")
            if a0 == SI_QUEUE and si_irq is not None:
                tok, si_irq = si_irq, None
                for i, v in enumerate((SI_QUEUE, tok, 0)):
                    cpu.reg_write(reg.UC_MIPS_REG_A0 + i, o32(v))
                cpu.reg_write(reg.UC_MIPS_REG_PC, o32(SEND_MESG))
                return
            if a0 != SI_QUEUE and pending_cmp is not None:
                cp0_count, pending_cmp = pending_cmp, None
                cpu.reg_write(reg.UC_MIPS_REG_PC, o32(TIMER_ISR))
                return
            raise ValueError(f"blocking wait on {a0:08X} without pending IRQ")
        cpu.reg_write(reg.UC_MIPS_REG_V0, o32(res))
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))

    def on_si(cpu, access, addr, size, value, data):
        nonlocal si_dram, si_irq
        off, val = addr & 0xFFF, value & 0xFFFFFFFF
        if size != 4 or off not in (0x00, 0x04, 0x10):
            raise ValueError(f"unexpected SI write at {addr:08X} of width {size}")
        if off == 0x00:
            si_dram = val
        else:
            if val != 0x1FC007C0 or si_dram != PIF - RAM:
                raise ValueError(f"bad SI MMIO 0x{off:X} dram={si_dram} val={val:X}")
            if off == 0x10:
                raw = bytes(vm.mem_read(PIF - RAM, 64))
                if any(raw[8 * n:8 * n + 4] != b"\xff\x01\x03\xff" for n in range(4)) or raw[32] != 0xFE or raw[60:64] != struct.pack(">I", 1):
                    raise ValueError("bad PIF reset request packet")
                io_log.append(("dma_w", raw[3]))
                si_irq = 0x111100FF
            else:
                for n, (tl, th, st, err) in enumerate(replies):
                    put(PIF + 8 * n, bytes([0xFF, 0x01, 3 | err, 0xFF, tl, th, st, 0xFF]))
                io_log.append(("dma_r", 0xFF))
                si_irq = 0x222200FF

    vm.hook_add(uc.UC_HOOK_BLOCK, on_block)
    for hpc in HOOKS:
        vm.hook_add(uc.UC_HOOK_CODE, on_hw, begin=o32(hpc), end=o32(hpc))
    vm.hook_add(uc.UC_HOOK_MEM_WRITE, on_si, begin=SI_MMIO, end=SI_MMIO + 0x17)

    def run(pc, *args):
        res = call(pc, *args)
        if fault is not None or ie != 1:
            raise ValueError(f"fault={fault} ie={ie} after {pc:08X}")
        return res

    verify(0x800E90F0, struct.pack(">Q", 62500000))
    verify(CONT_DONE, bytes(4))
    verify(0x800E9E30, bytes(4))
    verify(0x800E9E90, struct.pack(">I", 0x80197CC0))
    tail = 0x800E9AD0
    verify(tail, struct.pack(">IiIIII", 0, -1, tail, tail, 0, 0))
    put(0x800E9AE0, struct.pack(">I", 0x80200000))  # Synthetic running thread.
    run(TIMER_INIT)
    run(CREATE_MQ, SI_QUEUE, SI_MSGS, 16)
    for req, want in ((0, 0), (1, 1), (4, 4), (5, 4), (255, 4), (1, 1)):
        if run(CONT_SET_CH, req) != 0:
            raise ValueError(f"osContSetCh({req}) returned non-zero")
        verify(LAST_CMD, bytes([0xFE, want]))
        verify(SI_ACCESS_MQ + 8, struct.pack(">I", 1))
    # Before 500 ms the timer interrupt must wake the thread before the SI reset.
    replies[:] = [(5, 0, 1, 0), (0, 0, 0, 0x80), (5, 0, 2, 0), (5, 0, 0, 0x40)]
    put(STATUS - len(GUARD), GUARD + b"\x5A" * 17 + GUARD)
    if run(CONT_INIT, SI_QUEUE, PRESENT, STATUS) != 0 or compares != [POWER_UP, 0] or cp0_count != POWER_UP or io_log != WANT_IO:
        raise ValueError(f"cold <500ms mismatch: cmp={compares} cnt={cp0_count} io={io_log}")
    want_st = struct.pack(">HBB", 5, 1, 0) + b"\x5A\x5A\x5A\x08" + struct.pack(">HBB", 5, 2, 0) + b"\x5A\x5A\x5A\x04"
    verify(STATUS - len(GUARD), GUARD + want_st + bytes([0b0101]) + GUARD)
    verify(CONT_DONE, struct.pack(">I", 1))
    verify(LAST_CMD, bytes([0xFF, 4]))
    verify(EEPROM_MQ + 16, struct.pack(">II", 1, EEPROM_BUF))
    # A second call must preserve the channel setting and skip the reset.
    compares.clear()
    io_log.clear()
    run(CONT_SET_CH, 1)
    if run(CONT_INIT, SI_QUEUE, PRESENT, STATUS) != 0 or compares or io_log:
        raise ValueError("warm osContInit had unexpected side effects")
    verify(LAST_CMD, bytes([0xFE, 1]))
    # At exactly 500 ms there is no timer wait. All four channels still reset.
    put(CONT_DONE, bytes(4))
    replies[:] = [(0, 0, 0, 0x80), (5, 0, 1, 0), (0, 0, 0, 0x80), (5, 0, 0, 0)]
    if run(CONT_INIT, SI_QUEUE, PRESENT, STATUS) != 0 or compares or io_log != WANT_IO:
        raise ValueError(f"cold ==500ms mismatch: cmp={compares} io={io_log}")
    verify(PRESENT, bytes([0b1010]))
    verify(LAST_CMD, bytes([0xFF, 4]))
    # Busy SI status rejects DMA immediately without cache ops or MMIO writes.
    io_log.clear()
    vm.mem_write(SI_MMIO + 0x18, struct.pack(">I", 1))
    if run(SI_RAW_DMA, 1, PIF) != 0xFFFFFFFF or io_log:
        raise ValueError("busy SI status did not return -1 cleanly")
    vm.mem_write(SI_MMIO + 0x18, bytes(4))
    if executed != ROUTINES - {CLOCK_DATA_FN, REMOVE_THREAD}:
        raise ValueError(f"coldpad missed routines: {sorted(hex(a) for a in ROUTINES - {CLOCK_DATA_FN, REMOVE_THREAD} - executed)}")
    print(f"MIPS coldpad passed ({len(executed)} real OS routines, <500ms/500ms/warm/busy)")
