"""Run the linked controller startup through the main thread's first port selection.

SI replies are synthetic. At a blocking wait, deliver the pending SI or timer
interrupt on the same thread. Only the emulator sees the PAL processor helpers.
"""
import struct

import unicorn as uc
from unicorn import mips_const as reg

from contexts import YIELD
from processor import (Hardware, COMPARE, COUNT, STATUS, DISABLE, RESTORE,
                       GET_COUNT, SET_COMPARE, WRITEBACK, INVALIDATE, U32)
from linked import boot_image
from os_calls import REMOVE as REMOVE_THREAD
from resources import GUARD, HEADER, RAM, STACK, STOP, machine, o32

# Compiled C routines executed on the startup path.
MAIN_THREAD, PORT_CHECK = 0x80019308, 0x8001C0A4
TIMER_INIT, TIMER_ISR, SEND_MESG = 0x800CACE0, 0x800CAD6C, 0x800C4A90
MAIN_STOP_PC, PORT_CHECK_RET = 0x80019350, 0x800198A4
FRAME, PAD, MSG = 0xE8, 0xBC, 0xE4

EXECUTED_CODE = {
    MAIN_THREAD, PORT_CHECK, 0x800197D8, 0x80014550, 0x8001C2F0,
    0x800C19B0, 0x800C1CC0, 0x800C3140, 0x800C0950,  # video and events
    0x800BE940, 0x800BE6E0, SEND_MESG,
    0x800C2090, 0x800CEC20, 0x800C2100, 0x800C22FC, 0x800C23CC,
    0x800C1040, 0x800C1104, 0x800C11AC,  # controller read
    0x800CA810, 0x800CA860, 0x800CA8A4, 0x800CA8D0, 0x800BEBC0,  # SI
    0x800CA250, TIMER_INIT, TIMER_ISR, 0x800CAEE4, 0x800CAF58,
    0x800CB6A0, 0x800C0438, 0x800C0538,
}
# Include the clock, VI context and screen data from the corresponding C units.
# The pause loop supplies the other references to the input state.
ROUTINES = EXECUTED_CODE | {0x800147C4, 0x800C0690, 0x800C12A0, 0x8001C244, REMOVE_THREAD}
CPU = {DISABLE, RESTORE, GET_COUNT, SET_COMPARE, WRITEBACK, INVALIDATE}

NO_PORT0 = 0x800D5BAC           # int D_800D5BAC (src/pak_labels.c .data, initial 0)
PAD_OK_FLAG = 0x800D3EE8        # signed char D_800D3EE8 (src/pause_state.c .data, initial 1)
PACKED_FLAG = 0x800D5B80        # int D_800D5B80 (src/resource_load.c .data)
VIDEO_CALLED = 0x800D5C1C       # static int called (src/screen_size.c .data)
VIEWPORT = 0x800E8F60
CLOCK_RATE = 0x800E90F0
CTX0, CTX1 = 0x800E9100, 0x800E9130
VI_CLOCK = 0x800E916C
PAL_MODE = 0x800E9170
CONT_DONE = 0x800E9200
MODE_TABLE = 0x800E9210
THREAD_TAIL = 0x800E9AD0
RUNNING_THREAD = 0x800E9AE0
SI_ACC_INIT = 0x800E9E30
TIMER_HEAD_PTR = 0x800E9E90

SELECTED = 0x80114630           # int D_80114630
STATUS_ARR = 0x80114638         # ControllerStatus D_80114638[4] (16 B)
PRESENT = 0x80114648            # unsigned char D_80114648
GLOBAL_PADS = 0x80114650        # ControllerPad D_80114650[4] (24 B) + InputState[2] (48 B)

MAIN_Q, RETRACE_Q, SI_Q = 0x8013E330, 0x8013E348, 0x8013E360
RESET_Q = 0x8013E3A8
MAIN_MSGS, RETRACE_MSG, RESET_MSG, SI_MSGS = 0x8013E3C0, 0x8013E488, 0x8013E48C, 0x8013E490
COMPRESSED_SHORT = 0x8013E4E4
PROG_START = 0x8013E4EC
LEVEL_COUNT = 0x8013E510

VIDEO_BUFS = 0x8018D008
EVENTS = 0x80195730
PIF = 0x80197BD0
LAST_CMD = 0x80197C10
EEPROM_Q, EEPROM_MSG = 0x80197C38, 0x80197C50
SI_ACC_MSG, SI_ACC_Q = 0x80197CA0, 0x80197CA8
TIMER_HEAD = 0x80197CC0

SI_MMIO = 0x04800000
POWER_UP = 31250000
EVENT_SI, EVENT_RESET = 5, 14

REQUIRED_TABLES = (
    (0x800D3ED0, 48),
    (PACKED_FLAG, 10),
    (0x800D5B90, 32),
    (0x800D5BD0, 68),
    (VIDEO_CALLED, 4),
    (CLOCK_RATE, 8),
    (CTX0, 192),
    (CONT_DONE, 4),
    (MODE_TABLE, 80 * 28),
    (THREAD_TAIL, 24),
    (SI_ACC_INIT, 4),
    (TIMER_HEAD_PTR, 4),
)

GUARD_SPANS = (
    (0x800D3EC8, 8), (0x800D3F00, 8),
    (0x800D5B8A, 6), (0x800D5BB0, 8),
    (0x800D5BC8, 8), (0x800D5C14, 8), (0x800D5C20, 8),
    (VIEWPORT - 8, 8), (VIEWPORT + 16, 8),
    (CONT_DONE + 4, 8), (SI_ACC_INIT + 4, 8),
    (SELECTED - 8, 8), (0x80114698, 8),
    (MAIN_Q - 8, 8), (SI_Q + 24, 8),
    (RESET_Q - 8, 8), (0x8013E4D0, 8),
    (0x8018CFF8, 8), (0x8018D068, 8),
    (EVENTS - 8, 8), (EVENTS + 128, 8),
    (PIF - 8, 8), (0x80197C54, 8),
    (SI_ACC_MSG - 8, 8), (TIMER_HEAD + 52, 8),
)

QUEUE_FMT = struct.Struct(">6I")


def _words(*values):
    return struct.pack(f">{len(values)}I", *(v & U32 for v in values))


def _pad_packet(err, buttons, sx, sy):
    return struct.pack(">BBBBHbb", 0xFF, 0x01, 0x04 | err, 0x01, buttons & 0xFFFF, sx, sy)


def _status_packet(tl, th, st, err):
    return bytes([0xFF, 0x01, 0x03 | err, 0xFF, tl, th, st, 0xFF])


def run_startup(image, helpers, ranges, label, status_replies, pad_replies, start_count, pre_status0):
    entries = EXECUTED_CODE | CPU
    vm, call, verify = machine(image, name=f"mainpad:{label}", limit=300000, wide=True)
    vm.mem_map(SI_MMIO, 0x1000)

    def put(addr, data):
        vm.mem_write(addr - RAM, bytes(data))

    def read(addr, size):
        return bytes(vm.mem_read(addr - RAM, size))

    # Verify initial linked ELF data before running.
    verify(CLOCK_RATE, struct.pack(">Q", 62500000))
    verify(NO_PORT0, bytes(4))
    verify(PAD_OK_FLAG, b"\x01")
    verify(CONT_DONE, bytes(4))
    verify(SI_ACC_INIT, bytes(4))
    verify(VIDEO_CALLED, bytes(4))
    verify(TIMER_HEAD_PTR, _words(TIMER_HEAD))
    verify(THREAD_TAIL, struct.pack(">Ii4I", 0, -1, THREAD_TAIL, THREAD_TAIL, 0, 0))

    # Clean zeroed BSS where real boot leaves RAM zeroed, and poison guards + stack + events.
    put(SELECTED, bytes(104))
    put(GLOBAL_PADS, b"\xA5" * 72)
    put(MAIN_Q, b"\xA5" * 72)
    put(RESET_Q, b"\xA5" * 296)
    put(EVENTS, b"\xA5" * 128)
    put(PIF, b"\xA5" * 132)
    put(SI_ACC_MSG, b"\xA5" * 32)
    put(TIMER_HEAD, b"\xA5" * 52)
    put(0x8018D000, b"\xA5" * 104)
    put(VIEWPORT, b"\xA5" * 16)
    put(STACK - 0x400, b"\xA5" * 0x420)
    for addr, size in GUARD_SPANS:
        put(addr, GUARD[:size])

    if pre_status0:
        put(STATUS_ARR + 2, bytes([pre_status0]))

    # Post-func_800191BC VI context state and synthetic running thread + synthetic Ogre header.
    put(CTX1, struct.pack(">HHIII", 0x20, 1, 0, PAL_MODE, 0x311E))
    put(RUNNING_THREAD, _words(0x80200000))
    synth_header = bytearray(0xD8)
    struct.pack_into(">4sHHII", synth_header, 0, b"Ogre", 0, 1, 0x2A40, 0x84350)
    struct.pack_into(">4I", synth_header, 0xC0, 0x1000, 0x2000, 0x3000, 0)
    put(HEADER, synth_header)

    hardware = Hardware()
    cp = hardware.control
    cp.update({COUNT: start_count, COMPARE: 0, STATUS: 0x0000FF01})
    state = {
        "si_dram": None, "si_cmd": None, "si_irq": False,
        "io_log": [], "c0a4_args": None, "c0a4_sp": None,
        "c0a4_ret": None, "c0a4_frame": None, "executed": set(), "stopped": False, "err": None, "fault": None,
    }

    def fail(cpu, msg):
        if state["err"] is None:
            state["err"] = msg
        cpu.emu_stop()

    def on_block(cpu, pc, size, data):
        pc32 = pc & U32
        if pc32 in entries:
            state["executed"].add(pc32)
        if pc32 in (STOP, YIELD, MAIN_STOP_PC):
            return
        if not any(a <= pc32 < b for a, b in ranges):
            state["fault"] = pc32
            cpu.emu_stop()

    def on_yield(cpu, pc, size, data):
        if cp[STATUS] & 1:
            fail(cpu, "yield called with interrupts enabled")
            return
        q_addr = cpu.reg_read(reg.UC_MIPS_REG_A0) & U32
        if state["si_irq"]:
            ev_q, ev_msg = struct.unpack(">2I", read(EVENTS + EVENT_SI * 8, 8))
            if ev_q != q_addr:
                fail(cpu, f"SI wait on {q_addr:08X} does not match EVENT_SI queue {ev_q:08X}")
                return
            state["si_irq"] = False
            for i, v in enumerate((ev_q, ev_msg, 0)):
                cpu.reg_write(reg.UC_MIPS_REG_A0 + i, o32(v))
            cpu.reg_write(reg.UC_MIPS_REG_PC, o32(SEND_MESG))
            return
        if cp[COMPARE] and cp[COUNT] < cp[COMPARE]:
            cp[COUNT] = cp[COMPARE]
            cpu.reg_write(reg.UC_MIPS_REG_PC, o32(TIMER_ISR))
            return
        fail(cpu, f"blocking wait on {q_addr:08X} without pending SI or timer IRQ")

    def on_si(cpu, access, addr, size, value, data):
        off, val = addr & 0xFFF, value & U32
        if size != 4 or off not in (0x00, 0x04, 0x10):
            fail(cpu, f"unexpected SI write +0x{off:X} width {size}")
            return
        if off == 0x00:
            state["si_dram"] = val
            return
        if val != 0x1FC007C0 or state["si_dram"] != PIF - RAM:
            fail(cpu, f"bad SI DMA off=0x{off:X} dram={state['si_dram']} val={val:X}")
            return
        if off == 0x10:
            raw = read(PIF, 64)
            cmd = raw[3]
            if cmd == 0xFF:
                if any(raw[8 * n:8 * n + 4] != b"\xff\x01\x03\xff" for n in range(4)) or raw[32] != 0xFE or raw[60:64] != _words(1):
                    fail(cpu, "bad PIF reset packet")
                    return
            elif cmd == 0x01:
                if any(raw[8 * n:8 * n + 4] != b"\xff\x01\x04\x01" for n in range(4)) or raw[32] != 0xFE or raw[60:64] != _words(1):
                    fail(cpu, "bad PIF read-data packet")
                    return
            else:
                fail(cpu, f"unexpected PIF command {cmd:02X}")
                return
            state["si_cmd"] = cmd
            state["io_log"].append(("dma_w", cmd))
            state["si_irq"] = True
        else:
            cmd = state["si_cmd"]
            if cmd == 0xFF:
                for n, row in enumerate(status_replies):
                    put(PIF + 8 * n, _status_packet(*row))
            elif cmd == 0x01:
                for n, row in enumerate(pad_replies):
                    put(PIF + 8 * n, _pad_packet(*row))
            else:
                fail(cpu, f"SI read with no prior command ({cmd})")
                return
            state["io_log"].append(("dma_r", cmd))
            state["si_irq"] = True

    def on_c0a4_enter(cpu, pc, size, data):
        a0 = cpu.reg_read(reg.UC_MIPS_REG_A0) & U32
        a1 = cpu.reg_read(reg.UC_MIPS_REG_A1) & U32
        sp_in = cpu.reg_read(reg.UC_MIPS_REG_SP) & U32
        state["c0a4_args"] = (a0, a1)
        state["c0a4_sp"] = sp_in - FRAME
        # Poison the fresh callee stack frame on entry so prior func_800197D8 calls cannot mask gap writes.
        put(state["c0a4_sp"], b"\xA5" * FRAME)

    def on_c0a4_return(cpu, pc, size, data):
        state["c0a4_ret"] = cpu.reg_read(reg.UC_MIPS_REG_V0) & U32
        # Snapshot func_8001C0A4's stack frame immediately upon return before func_8001C2F0 reuses it.
        state["c0a4_frame"] = read(state["c0a4_sp"], FRAME + 8)

    def on_main_stop(cpu, pc, size, data):
        state["stopped"] = True
        cpu.emu_stop()

    vm.hook_add(uc.UC_HOOK_BLOCK, on_block)
    hardware.intercept(vm, {o32(addr): data for addr, data in helpers.items()})
    vm.hook_add(uc.UC_HOOK_CODE, on_yield, begin=o32(YIELD), end=o32(YIELD))
    vm.hook_add(uc.UC_HOOK_CODE, on_c0a4_enter, begin=o32(PORT_CHECK), end=o32(PORT_CHECK))
    vm.hook_add(uc.UC_HOOK_CODE, on_c0a4_return, begin=o32(PORT_CHECK_RET), end=o32(PORT_CHECK_RET))
    vm.hook_add(uc.UC_HOOK_CODE, on_main_stop, begin=o32(MAIN_STOP_PC), end=o32(MAIN_STOP_PC))
    vm.hook_add(uc.UC_HOOK_MEM_WRITE, on_si, begin=SI_MMIO, end=SI_MMIO + 0x17)

    # Initialize timer services just as func_800191BC / osCreateViManager did before func_80019308.
    call(TIMER_INIT)

    vm.reg_write(reg.UC_MIPS_REG_SP, o32(STACK))
    vm.reg_write(reg.UC_MIPS_REG_RA, o32(STOP))
    vm.reg_write(reg.UC_MIPS_REG_A0, o32(0))
    try:
        vm.emu_start(o32(MAIN_THREAD), o32(STOP), timeout=2_000_000, count=300000)
    except uc.UcError as err:
        raise ValueError(f"{label} crashed at {vm.reg_read(reg.UC_MIPS_REG_PC) & U32:08X}: {err}") from err

    if state["err"] is not None:
        raise ValueError(f"{label} error: {state['err']}")
    if state["fault"] is not None:
        raise ValueError(f"{label} jumped outside call graph to {state['fault']:08X}")
    if not state["stopped"] or (vm.reg_read(reg.UC_MIPS_REG_PC) & U32) != MAIN_STOP_PC:
        raise ValueError(f"{label} did not stop at {MAIN_STOP_PC:08X} (pc={vm.reg_read(reg.UC_MIPS_REG_PC) & U32:08X})")
    if cp[STATUS] != 0x0000FF01 or state["si_irq"] or cp[COMPARE] != 0:
        raise ValueError(f"{label} leaked IRQ/status state status={cp[STATUS]:08X} si={state['si_irq']} cmp={cp[COMPARE]}")

    # Verify exact argument order passed by func_800197D8 to func_8001C0A4.
    if state["c0a4_args"] != (SI_Q, RETRACE_Q):
        raise ValueError(f"{label} bad func_8001C0A4 args {state['c0a4_args']} != ({SI_Q:08X}, {RETRACE_Q:08X})")

    # Compute exact expected connected mask, status records, D_800D5BAC, return value, slot selection.
    want_present = 0
    want_status = bytearray(16)
    if pre_status0:
        want_status[2] = pre_status0
    for i, (tl, th, st, err) in enumerate(status_replies):
        ch_err = (err & 0xC0) >> 4
        want_status[4 * i + 3] = ch_err
        if ch_err == 0:
            struct.pack_into(">HB", want_status, 4 * i, (th << 8) | tl, st)
            want_present |= 1 << i
    want_no_port0 = 0 if (want_present & 1) else 1
    want_pak_read = bool(want_status[2] & 1)
    want_ret = 2 if want_pak_read else 0
    want_selected = next((i for i in range(4) if (want_present & (1 << i)) and not (want_status[4 * i + 3] & 8)), -1)
    want_pad_ok = 0 if want_selected == -1 else 1
    want_io = [("dma_w", 0xFF), ("dma_r", 0xFF)] + ([("dma_w", 0x01), ("dma_r", 0x01)] if want_pak_read else [])
    want_cmps = [POWER_UP, 0] if start_count < POWER_UP else []

    if state["c0a4_ret"] != want_ret:
        raise ValueError(f"{label} func_8001C0A4 returned {state['c0a4_ret']}, expected {want_ret}")
    if state["io_log"] != want_io:
        raise ValueError(f"{label} SI DMA log {state['io_log']} != {want_io}")
    compares = [op[2] for op in hardware.trace if op[:2] == ("cpuWrite", COMPARE)]
    if compares != want_cmps:
        raise ValueError(f"{label} CP0 compare log {compares} != {want_cmps}")
    if start_count < POWER_UP and cp[COUNT] != POWER_UP:
        raise ValueError(f"{label} CP0 count {cp[COUNT]} != {POWER_UP}")

    # Verify all 4 queues created by func_800197D8, VI event, Reset/SI events, and controller/SI state.
    verify(MAIN_Q, QUEUE_FMT.pack(THREAD_TAIL, THREAD_TAIL, 0, 0, 50, MAIN_MSGS))
    verify(RETRACE_Q, QUEUE_FMT.pack(THREAD_TAIL, THREAD_TAIL, 0, 0, 1, RETRACE_MSG))
    verify(RESET_Q, QUEUE_FMT.pack(THREAD_TAIL, THREAD_TAIL, 0, 0, 1, RESET_MSG))
    si_first = (4 if want_pak_read else 2) % 16
    verify(SI_Q, QUEUE_FMT.pack(THREAD_TAIL, THREAD_TAIL, 0, si_first, 16, SI_MSGS))
    verify(CTX1, struct.pack(">HHIIIII", 0x28, 1, 0, PAL_MODE, 0x13016, RETRACE_Q, 3))
    verify(VIDEO_CALLED, _words(1))
    verify(VI_CLOCK, _words(0x02E6025C))
    verify(VIDEO_BUFS, _words(0x80400000 - 320 * 240 * 2, 0x80400000 - 2 * 320 * 240 * 2, 0x80400000 - 3 * 320 * 240 * 2))
    verify(VIEWPORT, struct.pack(">8H", *((640, 480, 511, 0) * 2)))

    expected_events = {EVENT_SI: (SI_Q, 1), EVENT_RESET: (RESET_Q, 1)}
    for slot in range(16):
        addr = EVENTS + 8 * slot
        if slot in expected_events:
            verify(addr, _words(*expected_events[slot]))
        else:
            verify(addr, b"\xA5" * 8)

    verify(CONT_DONE, _words(1))
    verify(LAST_CMD, bytes([0x01 if want_pak_read else 0xFF, 4]))
    verify(SI_ACC_INIT, _words(1))
    verify(SI_ACC_Q, QUEUE_FMT.pack(THREAD_TAIL, THREAD_TAIL, 1, 0, 1, SI_ACC_MSG))
    verify(EEPROM_Q, QUEUE_FMT.pack(THREAD_TAIL, THREAD_TAIL, 0, 0, 1, EEPROM_MSG))
    verify(STATUS_ARR, bytes(want_status))
    verify(PRESENT, bytes([want_present]))
    verify(NO_PORT0, _words(want_no_port0))
    verify(SELECTED, struct.pack(">i", want_selected))
    verify(PAD_OK_FLAG, struct.pack(">b", want_pad_ok))
    verify(GLOBAL_PADS, b"\xA5" * 72)  # startup never touches global pads/InputState
    verify(PROG_START, _words(0x80001E40, 0x80198010 - 0x80001E40, 0x2A40, 0x84350 - 0x2A40))
    verify(PACKED_FLAG, _words(1))
    verify(COMPRESSED_SHORT, struct.pack(">h", 1))
    verify(LEVEL_COUNT, struct.pack(">h", 3))

    # Inspect func_8001C0A4's snapshotted stack frame (message, 4 pads, and PAL 164B + 16B gaps).
    frame = state["c0a4_frame"]
    if struct.unpack_from(">2I", frame, FRAME) != (SI_Q, RETRACE_Q):
        raise ValueError(f"{label} saved a0/a1 in func_8001C0A4 frame mismatch")
    if want_pak_read:
        if struct.unpack_from(">I", frame, MSG)[0] != 1:
            raise ValueError(f"{label} received SI message at sp+0x{MSG:X} != 1")
        want_pads = bytearray(b"\xA5" * 24)
        for i, (err, buttons, sx, sy) in enumerate(pad_replies):
            ch_err = (err & 0xC0) >> 4
            want_pads[6 * i + 4] = ch_err
            if ch_err == 0:
                struct.pack_into(">Hbb", want_pads, 6 * i, buttons & 0xFFFF, sx, sy)
        got_pads = frame[PAD:PAD + 24]
        if got_pads != bytes(want_pads):
            raise ValueError(f"{label} stack pads mismatch: {got_pads.hex()} != {want_pads.hex()}")
    else:
        if frame[MSG:MSG + 4] != b"\xA5" * 4 or frame[PAD:PAD + 24] != b"\xA5" * 24:
            raise ValueError(f"{label} stack pads/msg unexpectedly written on return-0 path")

    for first, last in ((0x18, PAD), (0xD4, MSG)):
        if frame[first:last] != b"\xA5" * (last - first):
            raise ValueError(f"{label} port check touched stack gap at +0x{first:X}")
    for addr, size in GUARD_SPANS:
        verify(addr, GUARD[:size])
    return state["executed"]


SCENARIOS = (
    # Cold <500ms wait, port 0 connected with Pak, port 2 connected without Pak.
    ("s1_pak_cold",
     ((5, 0, 1, 0), (0, 0, 0, 0x80), (5, 0, 0, 0), (5, 0, 0, 0x40)),
     ((0, 0x8001, 12, -34), (0x80, 0, 0, 0), (0, 0x4020, -56, 78), (0x40, 0, 0, 0)),
     1250000, 0),
    # Warm >=500ms, ALL 4 ports connected with Pak -> all 4 stack pad slots written; gaps still untouched.
    ("s2_all4_pak",
     ((5, 0, 1, 0), (5, 0, 1, 0), (5, 0, 1, 0), (5, 0, 1, 0)),
     ((0, 0x1234, 1, -2), (0, 0x5678, 3, -4), (0, 0x9ABC, 5, -6), (0, 0xDEF0, 7, -8)),
     POWER_UP, 0),
    # Port 0 connected with STATUS_PAK_CHANGED (bit 1 only, bit 0 clear); port 3 has Pak -> returns 0, selects 0.
    ("s3_port0_nopak",
     ((5, 0, 2, 0), (0, 0, 0, 0x80), (0, 0, 0, 0x80), (5, 0, 1, 0)),
     ((0, 0, 0, 0),) * 4,
     POWER_UP, 0),
    # Port 0 absent, port 1 overrun, port 2 has Pak -> D_800D5BAC=1, returns 0, yet func_80014550 selects port 2!
    ("s4_port0_absent_port2_sel",
     ((0, 0, 0, 0x80), (5, 0, 0, 0x40), (5, 0, 1, 0), (0, 0, 0, 0x80)),
     ((0, 0, 0, 0),) * 4,
     POWER_UP, 0),
    # All 4 ports absent -> D_800D5BAC=1, returns 0, func_80014550 sets D_80114630=-1 and D_800D3EE8=0.
    ("s5_none_connected",
     ((0, 0, 0, 0x80),) * 4,
     ((0, 0, 0, 0),) * 4,
     POWER_UP, 0),
    # Differential edge case: port 0 absent with pre-set status[0].status=1 -> sets D_800D5BAC=1 AND still reads (returns 2).
    ("s6_absent_dirty_pakbit",
     ((0, 0, 0, 0x80), (5, 0, 0, 0), (0, 0, 0, 0x80), (0, 0, 0, 0x80)),
     ((0x80, 0, 0, 0), (0, 0x2010, 44, -22), (0x80, 0, 0, 0), (0x80, 0, 0, 0)),
     POWER_UP, 1),
)


def exercise(results, sections, items, memory):
    image, sizes = boot_image(results, sections, items, memory, ROUTINES, CPU)
    for addr, size in REQUIRED_TABLES:
        if not any(base <= addr and addr + size <= base + len(body) for base, body in image.items()):
            raise ValueError(f"mainpad missing verified data at {addr:08X}")

    helpers = {pc: image[pc] for pc in CPU}
    ranges = [(pc, pc + sizes[pc]) for pc in EXECUTED_CODE | CPU]
    executed = set()
    for case in SCENARIOS:
        executed.update(run_startup(image, helpers, ranges, *case))
    missing = (EXECUTED_CODE | CPU) - executed
    if missing:
        raise ValueError(f"mainpad missed routines: {sorted(hex(a) for a in missing)}")
    print(f"MIPS controller startup passed ({len(EXECUTED_CODE)} compiled routines, "
          f"{len(CPU)} PAL CPU helpers, {len(SCENARIOS)} scenarios, both stack gaps untouched)")
