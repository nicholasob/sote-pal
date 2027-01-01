"""Exercise func_8001AB1C empty-slot completion and populated-slot load setup to 0x8001A9AC.

Covers level=0/first=1, empty vs populated BootHeader directory slots, D_800D5B88 override,
all enumerated (16) vs default (12) line heights, func_800065E8 volume clearing, two-phase
VI field updates (func_8001C2C8 -> PAL restore), and func_8001AA0C through an explicit stop
at the first external load call func_8001A9AC (zero mocks, no extracted ROM assets).
"""
import struct

import unicorn as uc
from unicorn import mips_const as reg
from processor import DISABLE, FLUSH, Hardware, RESTORE, STATUS, U32, WRITEBACK
from linked import boot_image
from resources import RAM, STACK, STOP, machine, o32

LOAD_LEVEL, LOAD_SLOT, STREAM_LOAD = 0x8001AB1C, 0x8001AA0C, 0x8001A9AC
VI_BLACK, VI_SWAP, VI_PREP = 0x800C19B0, 0x800C1FC0, 0x8001C2C8
CLEAR_VOL, SET_LINE = 0x800065E8, 0x8000D820
QUEUE_DATA = 0x80019998  # .data carrier for D_800D5B80/84/88 (src/resource_load.c)

EXECUTED = {LOAD_LEVEL, LOAD_SLOT, VI_BLACK, VI_SWAP, VI_PREP, CLEAR_VOL, SET_LINE}
ROUTINES = EXECUTED | {QUEUE_DATA}
CPU_HELPERS = {DISABLE, RESTORE, WRITEBACK, FLUSH}

BOOT_HDR = 0x80001270           # BootHeader: address[32] at +0x40, sizeAndType[32] at +0xC0
LINE_SIZE = 0x800D3E6C          # short D_800D3E6C (initial 16, src/glyph.c .data)
FIRST_SWAP = 0x800D5B84         # short D_800D5B84 (initial 1, src/resource_load.c .data)
LEVEL_OVER = 0x800D5B88         # short D_800D5B88 (initial -1, src/resource_load.c .data)
WAIT_PICS = 0x800DE124          # unsigned char D_800DE124
VI_NEXT_PTR = 0x800E9164        # VideoContext *D_800E9164
VI_NEXT_CTX = 0x800E9100        # synthetic VideoContext
VI_MODE = 0x800E9170            # VideoMode D_800E9170 (fields at +0x2C, +0x40)
ACTIVE_CH = 0x801124A8          # SoundChannel D_801124A8[8]
REQ_CH = 0x801125A8             # SoundChannel D_801125A8[8]
CUR_LEVEL = 0x8013E4E6          # short D_8013E4E6
SWAP_BUF = 0x8013E514           # void *D_8013E514
PIC_LAST = 0x8018D010           # D_8018D008[PICTURE_COUNT - 1]
LEVEL_DEST = 0x80198010         # Level *loaded

ENUM_16 = frozenset({0, 1, 7, 9, 11, 13, 16, 18, 19, 23, 24, 28, 31})


def exercise(results, sections, items, memory):
    code, sizes = boot_image(results, sections, items, memory, ROUTINES, CPU_HELPERS)
    vm, _, verify = machine(code, name="levelfirst", limit=100000, timeout_us=1_000_000, wide=True)
    hw = Hardware()
    hw.control[STATUS] = 0xFF01
    hw.intercept(vm, {o32(pc): code[pc] for pc in CPU_HELPERS})

    executed = set()
    stopped_at = [None]

    def on_block(cpu, pc, size, _):
        pc &= U32
        if pc == STREAM_LOAD:
            stopped_at[0] = pc
            cpu.emu_stop()
            return
        if pc in EXECUTED:
            executed.add(pc)
        if pc != STOP and not any(a <= pc and pc + size <= a + n for a, n in sizes.items()):
            raise ValueError(f"levelfirst escaped to unlinked code at {pc:08X}")

    vm.hook_add(uc.UC_HOOK_BLOCK, on_block)

    def put(addr, fmt, *vals):
        vm.mem_write(addr - RAM, struct.pack(">" + fmt, *vals))

    def get(addr, fmt):
        st = struct.Struct(">" + fmt)
        return st.unpack(bytes(vm.mem_read(addr - RAM, st.size)))

    # Verify linked .data defaults before mutating scenario inputs.
    verify(LINE_SIZE, struct.pack(">h", 16))
    verify(FIRST_SWAP, struct.pack(">h", 1))
    verify(LEVEL_OVER, struct.pack(">h", -1))

    def invoke(label, level, first, *, cur_level=2, override=-1, first_swap=1,
               slot_addr=0, slot_size=0, slot_type=0, prev_size=0x40,
               vi_state=0x01, pic_buf=0x80380000, expect_stop=False):
        hw.trace.clear()
        stopped_at[0] = None
        put(VI_NEXT_PTR, "I", VI_NEXT_CTX)
        put(VI_NEXT_CTX, "H2xI", vi_state, 0x80300000)
        vm.mem_write(VI_MODE - RAM, b"\x5A" * 0x50)
        vm.mem_write(BOOT_HDR - RAM, bytes(0x140))
        put(BOOT_HDR + 0x40 + 4 * level, "I", slot_addr)
        put(BOOT_HDR + 0xC0 + 4 * level, "I", ((slot_type & 0xFF) << 24) | (slot_size & 0xFFFFFF))
        if 0 <= cur_level < 32 and cur_level != level:
            put(BOOT_HDR + 0xC0 + 4 * cur_level, "I", (1 << 24) | (prev_size & 0xFFFFFF))
        put(CUR_LEVEL, "h", cur_level)
        put(FIRST_SWAP, "h", first_swap)
        put(LEVEL_OVER, "h", override)
        put(WAIT_PICS, "B", 0xA5)
        put(SWAP_BUF, "I", 0x11223344)
        put(PIC_LAST, "I", pic_buf)
        put(LINE_SIZE, "h", 99)

        # Seed all 8 active and 8 requested channels with distinct patterns + nonzero volume.
        for base, tag in ((ACTIVE_CH, 0x10), (REQ_CH, 0x20)):
            for i in range(8):
                put(base + i * 0x20, "iiiiifih2x", tag + i, 100 + i, i & 1, 50 + i, 4, 1.25, 25000 + i, 64)
        active_snap = bytes(vm.mem_read(ACTIVE_CH - RAM, 0x100))

        before = vm.mem_read(0, 0x400000)
        vm.reg_write(reg.UC_MIPS_REG_SP, o32(STACK))
        vm.reg_write(reg.UC_MIPS_REG_RA, o32(STOP))
        vm.reg_write(reg.UC_MIPS_REG_A0, level & U32)
        vm.reg_write(reg.UC_MIPS_REG_A1, first & U32)
        vm.emu_start(o32(LOAD_LEVEL), o32(STOP), timeout=1_000_000, count=100000)

        pc_end = vm.reg_read(reg.UC_MIPS_REG_PC) & U32
        want_pc = STREAM_LOAD if expect_stop else STOP
        if pc_end != want_pc or (not expect_stop and (vm.reg_read(reg.UC_MIPS_REG_SP) & U32) != STACK):
            raise ValueError(f"{label}: ended at {pc_end:08X} (want {want_pc:08X})")

        # func_800065E8 clears ONLY the volume of the eight requested channels; the active ones are untouched.
        verify(ACTIVE_CH, active_snap)
        for i in range(8):
            verify(REQ_CH + i * 0x20, struct.pack(">iiiiifih2x", 0x20 + i, 100 + i, i & 1, 50 + i, 4, 1.25, 0, 64))

        writable = [
            (VI_NEXT_CTX, 8), (VI_MODE + 0x2C, 8), (VI_MODE + 0x40, 8),
            (REQ_CH, 0x100), (STACK - 0x200, 0x210),
        ]
        if expect_stop:
            writable.extend(((FIRST_SWAP, 2), (WAIT_PICS, 1), (CUR_LEVEL, 2), (SWAP_BUF, 4)))
        else:
            writable.extend(((CUR_LEVEL, 2), (LINE_SIZE, 2)))
        after = vm.mem_read(0, len(before))
        for addr, length in writable:
            off = addr - RAM
            after[off:off + length] = before[off:off + length]
        if after != before:
            pos = next(i for i, (a, b) in enumerate(zip(before, after)) if a != b)
            raise ValueError(f"{label}: unexpected RAM write at {RAM + pos:08X}")

        return (
            vm.reg_read(reg.UC_MIPS_REG_A0) & U32,
            vm.reg_read(reg.UC_MIPS_REG_A1) & U32,
            vm.reg_read(reg.UC_MIPS_REG_A2) & U32,
            vm.reg_read(reg.UC_MIPS_REG_A3) & U32,
        )

    # 1. Missing-directory cases: level=0 with first=1 and first=0 preserve D_8013E4E6,
    #    apply PAL VI fields (0x35C, 0x2F0260), osViBlack(1), and clear requested volumes.
    for first_flag in (1, 0):
        invoke(f"empty_l0_f{first_flag}", 0, first_flag, cur_level=2, override=-1, vi_state=0x01)
        verify(CUR_LEVEL, struct.pack(">h", 2))
        verify(LINE_SIZE, struct.pack(">h", 12))
        verify(VI_NEXT_CTX, struct.pack(">H2xI", 0x21, 0x80300000))
        verify(VI_MODE + 0x2C, struct.pack(">2I", 0x35C, 0x2F0260))
        verify(VI_MODE + 0x40, struct.pack(">2I", 0x35C, 0x2F0260))
        verify(WAIT_PICS, b"\xA5")

    # 2. Level override (D_800D5B88 != -1) + exhaustive line-size switch across -1..32.
    for lvl in (-1, *range(33)):
        use_override = (lvl != -1)
        invoke(f"line_{lvl}", 0, 1, cur_level=(2 if use_override else -1),
               override=(lvl if use_override else -1))
        verify(CUR_LEVEL, struct.pack(">h", lvl))
        verify(LINE_SIZE, struct.pack(">h", 16 if lvl in ENUM_16 else 12))

    # 3. Populated slot 0 (level=0, first=1, D_800D5B84=1): runs func_8001AA0C through
    #    D_800DE124=2, osWritebackDCache on PREVIOUS level 3's size (0x40), D_8013E4E6=0,
    #    and stops explicitly at func_8001A9AC while VI fields still hold func_8001C2C8 values!
    args = invoke("pop_l0_f1_swap1", 0, 1, cur_level=3, first_swap=1,
                  slot_addr=0x00220000, slot_size=0x1234, slot_type=2, prev_size=0x40, expect_stop=True)
    if args != (0x00220000, LEVEL_DEST, 0x1234, 2):
        raise ValueError(f"pop_l0_f1_swap1 args {tuple(hex(x) for x in args)}")
    verify(WAIT_PICS, b"\x02")
    verify(SWAP_BUF, struct.pack(">I", 0x11223344))
    verify(CUR_LEVEL, struct.pack(">h", 0))
    verify(VI_NEXT_CTX, struct.pack(">H2xI", 0x21, 0x80300000))
    verify(VI_MODE + 0x2C, struct.pack(">2I", 0x400, 0x5F0239))
    verify(VI_MODE + 0x40, struct.pack(">2I", 0x400, 0x5F0239))
    wb_lines = [t[2] for t in hw.trace if t[0] == "cpuCache" and t[1] == 25]
    if wb_lines != [LEVEL_DEST + i for i in range(0, 0x40, 16)]:
        raise ValueError(f"pop_l0_f1_swap1 writeback lines {[hex(x) for x in wb_lines]}")

    # 4. Populated slot 2 (D_800D5B84=0, prev_size=0x3000 >= 8192): exercises D_8013E514 +
    #    osViSwapBuffer (state |= 0x10), sets D_800D5B84=1, leaves D_800DE124 untouched,
    #    and delegates writeback >= 8192 to whole-dcache FLUSH (op 1, 512 lines).
    args = invoke("pop_l2_f0_swap0", 2, 0, cur_level=1, first_swap=0,
                  slot_addr=0x00334400, slot_size=0x5678, slot_type=1, prev_size=0x3000,
                  pic_buf=0x80380000, expect_stop=True)
    if args != (0x00334400, LEVEL_DEST, 0x5678, 1):
        raise ValueError(f"pop_l2_f0_swap0 args {tuple(hex(x) for x in args)}")
    verify(FIRST_SWAP, struct.pack(">h", 1))
    verify(WAIT_PICS, b"\xA5")
    verify(SWAP_BUF, struct.pack(">I", 0x80380000))
    verify(CUR_LEVEL, struct.pack(">h", 2))
    verify(VI_NEXT_CTX, struct.pack(">H2xI", 0x31, 0x80380000))
    flush_lines = [t[2] for t in hw.trace if t[0] == "cpuCache" and t[1] == 1]
    if len(flush_lines) != 512:
        raise ValueError(f"pop_l2_f0_swap0 expected 512 FLUSH lines, got {len(flush_lines)}")

    if executed != EXECUTED:
        raise ValueError(f"levelfirst missed routines: {sorted(hex(a) for a in EXECUTED - executed)}")
    print(f"MIPS level switch passed ({len(EXECUTED)} compiled entries, line heights for -1..32, "
          "populated slot through first read request)")
