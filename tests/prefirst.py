"""Exercise main-loop bootstrap from 0x80019350 through audio/view/scheduler init to 8001AB1C(0, 1).

Starts immediately after controller setup (where mainpad stops) with a compact synthetic
post-firstboot fixture, real compiled C routines, and an explicit hardware/PI-DMA boundary.
"""
import math
import struct

import unicorn as uc
from unicorn import mips_const as reg
from contexts import ACTIVE, EVENTS, SENTINEL, THREAD_RETURN, YIELD
from processor import (
    COUNT, DISABLE, GET_COUNT, Hardware, INVALIDATE, MASK_TABLE, MI, RESTORE,
    SET_MASK, STATUS, U32,
)
from buscheck import verify_audio_graph
from linked import boot_image
from os_calls import REMOVE as REMOVE_THREAD
from resources import RAM, machine, o32

MAIN, MAIN_START, LEVEL_LOAD = 0x80019308, 0x80019350, 0x8001AB1C
VIEW_INIT, SCHED_INIT, AUDIO_INIT, VI_BLACK = 0x800BAE70, 0x80013788, 0x80006038, 0x800C19B0
MAIN_T, MAIN_SP = 0x80114CC0, 0x80116E28  # 0x80116E60 - 0x38 frame of func_80019308
PI_MGR, PI_Q, PI_MSG = 0x800E91E0, 0x80116F80, 0x80116F60
DMA_Q, DMA_MSG, BOOT_HDR = 0x8013E330, 0x8013E3C0, 0x80001270
SCHED_Q, SCHED_MSG = 0x801145C0, 0x801145D8
SAVE_FILE, SAVE_OVERRIDE = 0x8018D2C8, 0x800D5B70
SLOT_STRIDE = 0x7A
AI_BASE = 0x04500000
BANK_ROM, BANK_TABLE = 0x00123400, 0x00550000

# The level and sound files also provide verified initial values.
EXECUTED = {
    MAIN, VIEW_INIT, 0x800BAE60, 0x800BB3F0, 0x800210E0,
    0x800C1F60, 0x800C1D30, 0x800CB430, 0x800CB530, 0x800C00A0, 0x800C0210,
    SCHED_INIT, 0x800BAD48, 0x800C0438, 0x800C0474, 0x800C0538, 0x800BE940, 0x800C0950,
    AUDIO_INIT, 0x80005E54, 0x80005E04, 0x80005DF4, 0x800064E0, 0x80006618, 0x80005D80,
    0x800BE9B0, 0x800C4A60, 0x800BE5D0, 0x800BE6E0, 0x800C4A90, VI_BLACK,
    0x800BE820, 0x800BE880, 0x800BE8B0, 0x800BE90C, 0x800BE970,
    0x800BF020, 0x800C55D0, 0x800C5614, 0x800C5668, 0x800C56BC, 0x800C5744, 0x800C57EC, 0x800C5890,
    0x800CCEA0, 0x800C5930, 0x800CD770, 0x800C5D50, 0x800C5DF0, 0x800C5F40,
    0x800C6A90, 0x800C6EA4, 0x800C79F0, 0x800C7B00,
    0x800BF924, 0x800C7CDC, 0x800C7E00, 0x800C7E8C, 0x800C7F00, 0x800CDAD0,
    0x800BFB64, 0x800BFA70,
}
# These units supply the stream, sound request and initial thread list data.
CARRIERS = {0x8001AC7C, 0x800072C0, REMOVE_THREAD}
ROUTINES = EXECUTED | CARRIERS

# Explicit non-matched PAL CP0/cache helpers (emulator-only, never in build_elf).
CPU_HELPERS = {GET_COUNT, DISABLE, RESTORE, INVALIDATE, SET_MASK}


def _synth_bank():
    """96-byte synthetic ALBankFile (0x4231) with 1 bank, 1 instrument, 1 RAW sound/wavetable."""
    out = bytearray(0x60)
    struct.pack_into(">HHI", out, 0x00, 0x4231, 1, 0x08)                    # ALBankFile -> ALBank
    struct.pack_into(">hBBiII", out, 0x08, 1, 0, 0, 22050, 0, 0x18)         # ALBank -> ALInstrument
    struct.pack_into(">BBBB8sHhI", out, 0x18, 127, 64, 5, 0, bytes(8), 200, 1, 0x2C)  # ALInstrument
    struct.pack_into(">IIIBBBB", out, 0x2C, 0x3C, 0x4C, 0x50, 64, 100, 0, 0)          # ALSound
    struct.pack_into(">iiiBB2x", out, 0x3C, 0, 1000, 1000, 127, 100)        # ALEnvelope
    struct.pack_into(">I", out, 0x4C, 0)                                    # keyMap
    struct.pack_into(">IiBB2xI", out, 0x50, 0x100, 0x200, 1, 0, 0)          # ALWaveTable (RAW)
    return bytes(out)


def exercise(results, sections, items, memory, mask_table):
    code, sizes = boot_image(results, sections, items, memory, ROUTINES, CPU_HELPERS)
    if code.get(MASK_TABLE) != mask_table:
        raise ValueError("audio setup lost the compiled MI mask table")

    # Scenarios: (label, override_val, save_slot, count_ticks, cpu_rate, vi_clock)
    cases = (
        ("game_pal", 0, 1, 187500, 46875000, 0x02E6025C),
        ("default_pal", 0, 1, 187500, 46875000, 49656530),
        ("override_slot2", 4, 2, 937500, 46875000, 49656530),
        ("override_slot0_trunc", 0x0103, 0, 46875, 46875000, 49656530),
        ("alt_clock_ntsc", 0, 3, 187500, 46875000, 48681812),
    )
    for args in cases:
        _run_case(code, sizes, *args)
    print(f"MIPS prefirst passed ({len(EXECUTED)} executed + {len(CARRIERS)} carrier C routines, {len(cases)} scenarios to 8001AB1C(0,1))")


def audio_rate(label, vi_clock, ai_writes):
    dac_rate = int(vi_clock / 22050.0 + 0.5)
    bit_rate = min(dac_rate // 66, 16)
    out_rate = vi_clock // dac_rate
    if ai_writes != [(AI_BASE + 0x10, 4, dac_rate - 1), (AI_BASE + 0x14, 4, bit_rate - 1), (AI_BASE + 0x08, 4, 1)]:
        raise ValueError(f"{label}: AI writes {ai_writes}")
    return out_rate


def _run_case(code, sizes, label, override_val, save_slot, count_ticks, cpu_rate, vi_clock):
    vm, _, verify = machine(code, name=f"prefirst:{label}", limit=3_000_000, timeout_us=3_000_000, wide=True)
    hw = Hardware()
    hw.control.update({STATUS: 0xFF01, COUNT: count_ticks})
    mi_mask = [0x3F]
    ai_writes, dmas, top_calls, executed = [], [], [], set()
    bank_bytes = _synth_bank()

    def read_mmio(cpu, off, size, base):
        addr = base + off
        if addr == MI:
            return mi_mask[0]
        raise ValueError(f"{label}: unexpected MMIO read at {addr:08X}")

    def write_mmio(cpu, off, size, val, base):
        addr = base + off
        val &= U32
        if addr == MI:
            for bit in range(6):
                if val & (1 << (2 * bit)):
                    mi_mask[0] &= ~(1 << bit)
                elif val & (1 << (2 * bit + 1)):
                    mi_mask[0] |= 1 << bit
        elif base == AI_BASE:
            ai_writes.append((addr, size, val))
        else:
            raise ValueError(f"{label}: unexpected MMIO write at {addr:08X}")

    vm.mmio_map(MI & ~4095, 4096, read_mmio, MI & ~4095, write_mmio, MI & ~4095)
    vm.mmio_map(AI_BASE, 4096, read_mmio, AI_BASE, write_mmio, AI_BASE)

    def put(addr, fmt, *vals):
        vm.mem_write(addr - RAM, struct.pack(">" + fmt, *vals))

    def get(addr, fmt):
        st = struct.Struct(">" + fmt)
        return st.unpack(bytes(vm.mem_read(addr - RAM, st.size)))

    # Verify authentic linked .data defaults before applying scenario overrides.
    verify(SAVE_OVERRIDE, struct.pack(">h", 0))
    verify(0x800D11B8, struct.pack(">I", 0x800F0060))
    verify(0x800D12B8, struct.pack(">2f", 10.0, 100.0))
    verify(0x800D3E80, struct.pack(">I", 1))
    verify(0x800D3E9C, struct.pack(">2I", 1, 1))
    verify(0x800D3EB0, struct.pack(">Q", 0))
    if override_val:
        put(SAVE_OVERRIDE, "h", override_val)

    # Compact synthetic post-firstboot / post-mainpad state.
    put(0x800E90F0, "Q", cpu_rate)
    put(0x800E9160, "4I", 0x800E9130, 0x800E9100, 0, vi_clock)
    put(0x800E9100, "H", 0)
    put(PI_MGR, "6I", 1, 0x80196A00, PI_Q, 0x80197BB0, 0x80197D08, 0x800CB1D0)
    put(PI_Q, "6I", SENTINEL, SENTINEL, 0, 0, 8, PI_MSG)
    put(DMA_Q, "6I", SENTINEL, SENTINEL, 0, 0, 50, DMA_MSG)
    put(ACTIVE, "I", MAIN_T)
    put(MAIN_T, "5I", SENTINEL, 10, 0, SENTINEL, 4 << 16)
    put(BOOT_HDR + 0x10, "3I", BANK_ROM, BANK_ROM + len(bank_bytes), BANK_TABLE)

    # Pre-seed boot events (VI 3/7, PI 8, SI 5, PRENMI 14) to verify preservation.
    vm.mem_write(EVENTS - RAM, b"\xA5" * 128)
    boot_events = {3: (0x801969A0, 0x801969E8), 7: (0x801969A0, 0x801969D0),
                   8: (0x80197BB0, 0x22222222), 5: (0x8013E360, 1), 14: (0x8013E3A8, 1)}
    for ev, pair in boot_events.items():
        put(EVENTS + ev * 8, "2I", *pair)

    # Poison save buffer (slot at +5) and channel volume fields (untouched by func_80006618).
    save_init = bytearray(b"\xA5" * 512)
    save_init[5] = save_slot
    vm.mem_write(SAVE_FILE - RAM, bytes(save_init))
    for base in (0x801124A8, 0x801125A8):
        for i in range(8):
            put(base + i * 0x20 + 0x18, "I", 0x12345678)
    put(0x8013E4E8, "BB", 0x55, 0x66)
    put(0x8018D0A0, "I", 0xDEADBEEF)
    put(0x801945F4, "f", 12.5)
    put(0x80194610, "I", 0)

    # Wire CP0/cache opcodes inside the 5 PAL processor helpers via Hardware.
    hw.intercept(vm, {o32(pc): code[pc] for pc in CPU_HELPERS})

    # Single-thread PI DMA completion on YIELD (0x800C52A0) when blocking on DMA_Q.
    def on_yield(cpu, pc, size, _):
        qptr = cpu.reg_read(reg.UC_MIPS_REG_A0) & U32
        if qptr != DMA_Q:
            raise ValueError(f"{label}: unexpected YIELD queue {qptr:08X}")
        _, _, valid, first, count, msg_arr = get(PI_Q, "6I")
        if valid != 1:
            raise ValueError(f"{label}: YIELD on DMA_Q with PI_Q validCount={valid}")
        req_addr, = get(msg_arr + first * 4, "I")
        put(PI_Q + 8, "2I", 0, (first + 1) % count)
        rtype, prio, _, retq, dram, dev, length = get(req_addr, "HBB4I")
        if (rtype, prio, retq, dev, length) != (11, 0, DMA_Q, BANK_ROM, len(bank_bytes)):
            raise ValueError(f"{label}: bad OSIoMesg {(rtype, prio, hex(retq), hex(dev), length)}")
        # Order-sensitive cache coherence: osInvalDCache must precede DMA transfer.
        invals = {t[2] for t in hw.trace if t[0] == "cpuCache" and t[1] == 17}
        want_lines = {a for a in range(dram & ~15, (dram + length - 1 | 15) + 1, 16)}
        if not want_lines.issubset(invals):
            raise ValueError(f"{label}: missing osInvalDCache before PI DMA at {dram:08X}..{dram+length:08X}")
        vm.mem_write(dram - RAM, bank_bytes)
        dmas.append((dev, dram, length))
        # Post completion message to DMA_Q and resume osRecvMesg cleanly.
        put(DMA_MSG, "I", req_addr)
        put(DMA_Q, "4I", SENTINEL, SENTINEL, 1, 0)
        put(MAIN_T + 0x10, "H", 4)
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))

    vm.hook_add(uc.UC_HOOK_CODE, on_yield, begin=o32(YIELD), end=o32(YIELD))

    # Range check, call-order observer, and clean stop at LEVEL_LOAD (0x8001AB1C).
    top_targets = {VIEW_INIT, SCHED_INIT, AUDIO_INIT, VI_BLACK, LEVEL_LOAD}

    def on_block(cpu, pc, size, _):
        pc &= U32
        if pc == LEVEL_LOAD:
            top_calls.append(pc)
            cpu.emu_stop()
            return
        if pc in top_targets:
            top_calls.append(pc)
        if pc == MAIN_START:
            executed.add(MAIN)
        if pc in EXECUTED:
            executed.add(pc)
        if pc != YIELD and not any(a <= pc and pc + size <= a + n for a, n in sizes.items()):
            raise ValueError(f"{label}: escaped to unlinked code at {pc:08X}")

    vm.hook_add(uc.UC_HOOK_BLOCK, on_block)

    vm.reg_write(reg.UC_MIPS_REG_SP, o32(MAIN_SP))
    vm.reg_write(reg.UC_MIPS_REG_S1, 1)
    vm.reg_write(reg.UC_MIPS_REG_RA, o32(THREAD_RETURN))
    before = vm.mem_read(0, 0x400000)
    vm.emu_start(o32(MAIN_START), o32(THREAD_RETURN), timeout=3_000_000, count=3_000_000)

    pc_end = vm.reg_read(reg.UC_MIPS_REG_PC) & U32
    a0 = vm.reg_read(reg.UC_MIPS_REG_A0) & U32
    a1 = vm.reg_read(reg.UC_MIPS_REG_A1) & U32
    ra_end = vm.reg_read(reg.UC_MIPS_REG_RA) & U32
    sp_end = vm.reg_read(reg.UC_MIPS_REG_SP) & U32
    if (pc_end, a0, a1, ra_end, sp_end) != (LEVEL_LOAD, 0, 1, 0x800193B8, MAIN_SP):
        raise ValueError(f"{label}: stop state {(hex(pc_end), a0, a1, hex(ra_end), hex(sp_end))}")
    if top_calls != [VIEW_INIT, SCHED_INIT, AUDIO_INIT, VI_BLACK, LEVEL_LOAD]:
        raise ValueError(f"{label}: call order {[hex(x) for x in top_calls]}")

    # 1. Save override check (exact slot stride 0x7A, byte at +7, all other 511 bytes untouched).
    want_save = bytearray(save_init)
    if override_val:
        want_save[7 + save_slot * SLOT_STRIDE] = override_val & 0xFF
    verify(SAVE_FILE, bytes(want_save))

    # 2. View setup check (func_800BAE70).
    verify(0x8013E4E8, b"\x00\x00")
    verify(0x8018D0A0, struct.pack(">I", 0))
    verify(0x801945F4, struct.pack(">f", 0.0))
    verify(0x80194610, struct.pack(">I", 0x800E9038))
    wscale, fov, aspect, near, far = get(0x801944E0 + 0x100, "H2x4f")
    if wscale != int(131072 / 5001) or not (math.isclose(fov, 67.5) and math.isclose(aspect, 4.0 / 3.0, rel_tol=1e-6)
                           and near == 1.0 and far == 5000.0):
        raise ValueError(f"{label}: bad View {(wscale, fov, aspect, near, far)}")

    # Each projection element has made a round trip through signed 16.16.
    cot = 1.0 / math.tan(math.radians(fov) / 2)
    expected = (cot / aspect, 0, 0, 0, 0, cot, 0, 0, 0, 0, (near + far) / (near - far), -1,
                0, 0, 2 * near * far / (near - far), 0)
    projection = get(0x801944E0 + 0xC0, "16f")
    if any(not math.isclose(value, target, abs_tol=1 / 65536) for value, target in zip(projection, expected)):
        raise ValueError(f"{label}: bad projection {projection}")

    # 3. Scheduler check (func_80013788): timestamp conversion, queue init, and event preservation.
    want_us = (count_ticks * 1_000_000) // cpu_rate
    verify(0x800D3EB0, struct.pack(">Q", want_us))
    verify(SCHED_Q, struct.pack(">6I", SENTINEL, SENTINEL, 0, 0, 20, SCHED_MSG))
    want_events = bytearray(b"\xA5" * 128)
    for ev, pair in {**boot_events, 4: (SCHED_Q, 1), 9: (SCHED_Q, 2)}.items():
        struct.pack_into(">2I", want_events, ev * 8, *pair)
    verify(EVENTS, bytes(want_events))

    # 4. Sound driver check (func_80006038): AI MMIO, 64B heap align, synth, PI DMA, bank patch, channels.
    out_rate = audio_rate(label, vi_clock, ai_writes)
    verify(0x80112290, struct.pack(">I", 0x800F0B40))
    heap_base, heap_cur, heap_len = get(0x80112298, "3I")
    if heap_base != 0x800F0B40 or heap_len != 0x21728 or not (0 < heap_cur - heap_base <= heap_len):
        raise ValueError(f"{label}: bad audio heap {(hex(heap_base), hex(heap_cur), hex(heap_len))}")
    verify(0x800D11DC, struct.pack(">I", 0xD0))             # bootCodeSize of the audio task (D_800CEF30 - D_800CEE60)
    verify(0x800F00E8, struct.pack(">I", 0x800F0060))       # drvr.head == the sound player
    verify(0x800F0124, struct.pack(">I", 16))               # drvr.numPVoices
    verify(0x800F012C, struct.pack(">I", out_rate))         # drvr.outputRate
    verify(0x800F0138, struct.pack(">2I", 0, 0x800F0140))   # sample lists: used=0, free=first buffer
    verify_audio_graph(vm, verify, out_rate, len(bank_bytes))
    if len(dmas) != 1:
        raise ValueError(f"{label}: expected 1 PI DMA, got {dmas}")
    bank_ptr, = get(0x800F00C8, "I")
    verify(0x800F00C4, struct.pack(">I", bank_ptr + 0x08))  # sound bank == bankArray[0] of its file
    verify(bank_ptr + 0x50, struct.pack(">IiBB", BANK_TABLE + 0x100, 0x200, 1, 1))
    for base in (0x801124A8, 0x801125A8):
        for i in range(8):
            verify(base + i * 0x20, struct.pack(">iiiiifih", -1, -1, 0, -1, 0, 1.0, 0x12345678, 64))

    # 5. VI black flag check (func_800C19B0(1)) and full 4 MB RAM write guard.
    verify(0x800E9100, struct.pack(">H", 0x20))
    writable = (
        (0x0D11DC, 4),          # bootCodeSize of the audio task (D_800D11D0 + 0x0C)
        (0x0D3EB0, 8),          # D_800D3EB0 scheduler timestamp
        (0x0E7FA8, 8),          # D_800E7FA8 ticks high/low
        (0x0E90D0, 4),          # alGlobals pointer
        (0x0E9100, 2),          # __osViNext->state
        (0x0F0060, 0x22248),    # sound player to audio heap (0x800F0060..0x801122A7)
        (0x1124A8, 0x200),      # active + requested channels
        (0x1145C0, 24),         # scheduler queue D_801145C0
        (0x114CD0, 2),          # MAIN_T.state
        (0x116E28 - 0x400, 0x410),  # main thread callee stack + O32 arg homes
        (0x116F60, 0x38),       # PI_MSG + PI_Q
        (0x13E330, 0x18),       # DMA_Q
        (0x13E3C0, 4),          # DMA_MSG[0]
        (0x13E4E8, 2),          # D_8013E4E8..E9
        (0x18D0A0, 4),          # D_8018D0A0 counter
        (0x18D2C8, 512),        # D_8018D2C8 save file (already byte-checked above)
        (0x1944E0, 0x134),      # D_801944E0 View + D_801945F4 + D_80194610
        (0x195730, 128),        # EVENTS (already byte-checked above)
    )
    after = vm.mem_read(0, len(before))
    for off, length in writable:
        after[off:off + length] = before[off:off + length]
    if after != before:
        pos = next(i for i, (a, b) in enumerate(zip(before, after)) if a != b)
        raise ValueError(f"{label}: unexpected RAM write at {RAM + pos:08X}")
    if executed != EXECUTED:
        raise ValueError(f"{label}: missed routines {sorted(hex(a) for a in EXECUTED - executed)}")
