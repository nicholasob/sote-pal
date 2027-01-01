"""Exercise level fetch, PI DMA, decode, and handoff from func_8001AA0C/8001A9AC to 8001A768.

Tests synthetic raw (type=0), flag-LZSS (level=0, type=1), and adaptive-Huffman
(level!=0, type=1) level images through real compiled stream/PI/decoder code, checking
osWritebackDCache, osInvalDCache before DMA, buffer alignment, decoded Level bytes, and
exact (loaded, (loaded->end - loaded->start) + (int)loaded) arguments at func_8001A768.
"""
import struct

import unicorn as uc
from unicorn import mips_const as reg
from contexts import ACTIVE, SENTINEL, YIELD
from processor import (
    COUNT, DISABLE, FLUSH, GET_COUNT, Hardware, INVALIDATE, RESTORE, STATUS,
    U32, WRITEBACK,
)
from linked import boot_image
from resources import GUARD, RAM, STACK, STOP, machine, o32, packed_flags
from lzh import Tree, distance_prefixes

LOAD_SLOT, STREAM_LOAD, RELOC_ENTRY = 0x8001AA0C, 0x8001A9AC, 0x8001A768
OPEN_STREAM, FILL_STREAM, DMA_READ = 0x8001AE78, 0x8001AD48, 0x800196B8
READ_STREAM, UNPACK_FLAGS = 0x8001B2E8, 0x8001B1B4
INIT_HUFF, UPD_HUFF, DECODE_MAIN = 0x80000630, 0x80000C24, 0x80000DA0
GET_TICKS, LL_LSHIFT = 0x800BAD48, 0x800C0474
PI_START_DMA, SEND_MESG, RECV_MESG, PI_GET_Q = 0x800BE5D0, 0x800C4A90, 0x800BE6E0, 0x800C4A60
VI_SWAP = 0x800C1FC0
QUEUE_DATA = 0x80019998  # .data carrier for D_800D5B84 (src/resource_load.c)

EXECUTED = {
    LOAD_SLOT, STREAM_LOAD, OPEN_STREAM, FILL_STREAM, DMA_READ, READ_STREAM, UNPACK_FLAGS,
    INIT_HUFF, UPD_HUFF, DECODE_MAIN, GET_TICKS, LL_LSHIFT,
    PI_START_DMA, SEND_MESG, RECV_MESG, PI_GET_Q, VI_SWAP,
}
ROUTINES = EXECUTED | {QUEUE_DATA}
CPU_HELPERS = {DISABLE, RESTORE, GET_COUNT, INVALIDATE, WRITEBACK, FLUSH}

BOOT_HDR = 0x80001270           # BootHeader: address[32] at +0x40, sizeAndType[32] at +0xC0
FIRST_SWAP = 0x800D5B84         # short D_800D5B84 (initial 1)
WAIT_PICS = 0x800DE124          # unsigned char D_800DE124
VI_NEXT_PTR = 0x800E9164        # VideoContext *D_800E9164
VI_NEXT_CTX = 0x800E9100
PI_MGR, PI_Q, PI_MSG = 0x800E91E0, 0x80116F80, 0x80116F60
MAIN_T = 0x80114CC0
DMA_Q, DMA_MSG = 0x8013E330, 0x8013E3C0
CUR_LEVEL, SWAP_BUF = 0x8013E4E6, 0x8013E514
STREAM_STATE = 0x8018BD58       # position to next address (9 words)
PIC_LAST = 0x8018D010           # D_8018D008[PICTURE_COUNT - 1]
PIC_END = 0x80380000            # synthetic high staging ceiling
LEVEL_DEST = 0x80198010         # Level *loaded


def _synth_level(tag, start, end):
    """Build a recognizable synthetic Level header (0x48 B) + repeating pattern up to (end - start)."""
    span = end - start
    assert span >= 0x68 and (span - 0x48) % 16 == 0
    hdr = bytearray(0x48)
    struct.pack_into(">III", hdr, 0x00, tag, start, end)
    for off in range(0x0C, 0x48, 4):
        struct.pack_into(">I", hdr, off, 0x534F5400 | off)
    seed = bytes((0xA0 + i) ^ (tag & 0xFF) for i in range(16))
    reps = (span - 0x48) // 16
    raw = bytes(hdr) + seed * reps
    assert len(raw) == span
    return raw, bytes(hdr), seed, reps


def _encode_flags(hdr, seed, reps):
    tokens = list(hdr) + list(seed) + [(len(hdr) + 1, 16)] * (reps - 1)
    return packed_flags(tokens)


def _encode_huffman(hdr, seed, reps):
    tokens = list(hdr) + list(seed) + [(15, 16)] * (reps - 1)
    tree = Tree()
    prefixes = list(distance_prefixes())
    bits = []
    for tok in tokens:
        if isinstance(tok, int):
            bits.append(tree.encode(tok))
        else:
            dist, length = tok
            bits += [tree.encode(253 + length), prefixes[dist >> 6], f"{dist & 63:06b}"]
    stream = "".join(bits)
    stream += "0" * (-len(stream) % 8)
    out_len = len(hdr) + len(seed) * reps
    return struct.pack(">I", out_len) + int(stream, 2).to_bytes(len(stream) // 8, "big") + bytes(2)


def exercise(results, sections, items, memory):
    code, sizes = boot_image(results, sections, items, memory, ROUTINES, CPU_HELPERS)
    # Verify linked adaptive-Huffman distance table (src/boot_main.c .data).
    if not any(b <= 0x80001BD0 and 0x80001BD0 + 564 <= b + len(d) for b, d in code.items()):
        raise ValueError("levelsupply missing verified Huffman storage at 80001BD0")

    vm, _, verify = machine(code, name="levelsupply", limit=1_500_000, timeout_us=3_000_000, wide=True)
    hw = Hardware()
    hw.control.update({STATUS: 0xFF01, COUNT: 0x10000})
    hw.intercept(vm, {o32(pc): code[pc] for pc in CPU_HELPERS})

    def put(addr, fmt, *vals):
        vm.mem_write(addr - RAM, struct.pack(">" + fmt, *vals))

    def get(addr, fmt):
        st = struct.Struct(">" + fmt)
        return st.unpack(bytes(vm.mem_read(addr - RAM, st.size)))

    verify(FIRST_SWAP, struct.pack(">h", 1))
    rom_map = {}
    dmas = []
    executed = set()

    # Single-thread PI DMA completion on YIELD (0x800C52A0) when blocking on DMA_Q.
    def on_yield(cpu, pc, size, _):
        qptr = cpu.reg_read(reg.UC_MIPS_REG_A0) & U32
        if qptr != DMA_Q:
            raise ValueError(f"levelsupply unexpected YIELD queue {qptr:08X}")
        _, _, valid, first, count, msg_arr = get(PI_Q, "6I")
        if valid != 1:
            raise ValueError(f"levelsupply YIELD with PI_Q validCount={valid}")
        req_addr, = get(msg_arr + first * 4, "I")
        put(PI_Q + 8, "2I", 0, (first + 1) % count)
        rtype, prio, _, retq, dram, dev, length = get(req_addr, "HBB4I")
        if (rtype, prio, retq) != (11, 0, DMA_Q) or dev not in rom_map or length != len(rom_map[dev]):
            raise ValueError(f"levelsupply bad PI DMA {(rtype, prio, hex(retq), hex(dev), length)}")
        # Cache coherence: osInvalDCache (ops 17/21) must precede DMA transfer into dram..dram+length.
        invals = {t[2] for t in hw.trace if t[0] == "cpuCache" and t[1] in (17, 21)}
        want_lines = {a for a in range(dram & ~15, (dram + length - 1 | 15) + 1, 16)}
        if not want_lines.issubset(invals):
            raise ValueError(f"levelsupply missing osInvalDCache before DMA at {dram:08X}+{length}")
        vm.mem_write(dram - RAM, rom_map[dev])
        dmas.append((dev, dram, length))
        put(DMA_MSG, "I", req_addr)
        put(DMA_Q, "4I", SENTINEL, SENTINEL, 1, 0)
        put(MAIN_T + 0x10, "H", 4)
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))

    vm.hook_add(uc.UC_HOOK_CODE, on_yield, begin=o32(YIELD), end=o32(YIELD))

    def on_block(cpu, pc, size, _):
        pc &= U32
        if pc == RELOC_ENTRY:
            cpu.emu_stop()
            return
        if pc in EXECUTED:
            executed.add(pc)
        if pc not in (STOP, YIELD) and not any(a <= pc and pc + size <= a + n for a, n in sizes.items()):
            raise ValueError(f"levelsupply escaped to unlinked code at {pc:08X}")

    vm.hook_add(uc.UC_HOOK_BLOCK, on_block)

    def run_slot(label, index, rom_addr, payload, expected, *, stype, first_swap=1, prev_lvl=3, prev_size=0x40):
        hw.trace.clear()
        dmas.clear()
        rom_map.clear()
        rom_map[rom_addr] = payload

        put(VI_NEXT_PTR, "I", VI_NEXT_CTX)
        put(VI_NEXT_CTX, "H2xI", 0x20, 0x80300000)
        put(PI_MGR, "6I", 1, 0x80196A00, PI_Q, 0x80197BB0, 0x80197D08, 0x800CB1D0)
        put(PI_Q, "6I", SENTINEL, SENTINEL, 0, 0, 8, PI_MSG)
        put(DMA_Q, "6I", SENTINEL, SENTINEL, 0, 0, 50, DMA_MSG)
        put(ACTIVE, "I", MAIN_T)
        put(MAIN_T, "5I", SENTINEL, 10, 0, SENTINEL, 4 << 16)
        vm.mem_write(BOOT_HDR - RAM, bytes(0x140))
        put(BOOT_HDR + 0x40 + 4 * index, "I", rom_addr)
        put(BOOT_HDR + 0xC0 + 4 * index, "I", ((stype & 0xFF) << 24) | (len(payload) & 0xFFFFFF))
        put(BOOT_HDR + 0xC0 + 4 * prev_lvl, "I", (1 << 24) | (prev_size & 0xFFFFFF))
        put(CUR_LEVEL, "h", prev_lvl)
        put(FIRST_SWAP, "h", first_swap)
        put(WAIT_PICS, "B", 0xA5)
        put(SWAP_BUF, "I", 0x11223344)
        put(PIC_LAST, "I", PIC_END)

        # Guarded destination at LEVEL_DEST and poisoned staging region below PIC_END.
        vm.mem_write(LEVEL_DEST - len(GUARD) - RAM, GUARD + b"\xEE" * len(expected) + GUARD)
        vm.mem_write(PIC_END - 0x3000 - RAM, b"\xCE" * 0x3000)

        before = vm.mem_read(0, 0x400000)
        vm.reg_write(reg.UC_MIPS_REG_SP, o32(STACK))
        vm.reg_write(reg.UC_MIPS_REG_RA, o32(STOP))
        vm.reg_write(reg.UC_MIPS_REG_A0, index & U32)
        vm.reg_write(reg.UC_MIPS_REG_A1, 1)
        try:
            vm.emu_start(o32(LOAD_SLOT), o32(STOP), timeout=3_000_000, count=1_500_000)
        except uc.UcError as err:
            raise ValueError(f"{label}: emulation fault {err}") from err

        pc_end = vm.reg_read(reg.UC_MIPS_REG_PC) & U32
        a0 = vm.reg_read(reg.UC_MIPS_REG_A0) & U32
        a1 = vm.reg_read(reg.UC_MIPS_REG_A1) & U32
        _, start, end = struct.unpack_from(">III", expected, 0)
        want_next = (LEVEL_DEST + (end - start)) & U32
        if (pc_end, a0, a1) != (RELOC_ENTRY, LEVEL_DEST, want_next):
            raise ValueError(f"{label}: stop at {pc_end:08X} args ({a0:08X}, {a1:08X}), want ({LEVEL_DEST:08X}, {want_next:08X})")

        # Verify exact decoded output, guards, cache writeback, DMA target alignment, and stream state.
        verify(LEVEL_DEST - len(GUARD), GUARD + expected + GUARD)
        verify(CUR_LEVEL, struct.pack(">h", index))
        verify(FIRST_SWAP, struct.pack(">h", 1))
        wb_lines = [t[2] for t in hw.trace if t[0] == "cpuCache" and t[1] == 25]
        if wb_lines != [LEVEL_DEST + i for i in range(0, prev_size, 16)]:
            raise ValueError(f"{label}: writeback mismatch {len(wb_lines)} lines")

        want_buf = LEVEL_DEST if stype == 0 else ((PIC_END - len(payload)) & ~15)
        if dmas != [(rom_addr, want_buf, len(payload))]:
            got = [(hex(a), hex(b), n) for a, b, n in dmas]
            raise ValueError(f"{label}: DMA {got} != {[(hex(rom_addr), hex(want_buf), len(payload))]}")
        verify(STREAM_STATE, struct.pack(">iiIIiiIII", 0, stype, want_buf, want_buf + len(payload),
                                         len(payload), 0, rom_addr, len(payload), rom_addr + len(payload)))
        if stype == 0:
            verify(PIC_END - 0x3000, b"\xCE" * 0x3000)

        writable = [
            (FIRST_SWAP, 2), (WAIT_PICS, 1), (CUR_LEVEL, 2), (SWAP_BUF, 4), (VI_NEXT_CTX, 8),
            (0x800E7FA8, 8), (MAIN_T + 0x10, 2), (PI_MSG, 0x38), (DMA_Q, 0x18), (DMA_MSG, 4),
            (STREAM_STATE, 36), (LEVEL_DEST, len(expected)), (STACK - 0x400, 0x410),
        ]
        if stype != 0:
            writable.append((PIC_END - 0x3000, 0x3000))
            if index != 0:
                writable.extend(((0x80001BC8, 8), (0x80001BD4, 5), (0x80001BE4, 32)))
        after = vm.mem_read(0, len(before))
        for addr, length in writable:
            off = addr - RAM
            after[off:off + length] = before[off:off + length]
        if after != before:
            pos = next(i for i, (a, b) in enumerate(zip(before, after)) if a != b)
            raise ValueError(f"{label}: unexpected RAM write at {RAM + pos:08X}")

    # 1. Synthetic RAW level (index=0, type=0): direct DMA to LEVEL_DEST, high staging untouched.
    raw0, hdr0, seed0, reps0 = _synth_level(0x4C564C30, 0x00012340, 0x00012498)
    run_slot("raw_level0", 0, 0x00210000, raw0, raw0, stype=0, first_swap=1)
    verify(WAIT_PICS, b"\x02")

    # 2. Synthetic FLAG-LZSS level 0 (index=0, type=1): non-16-aligned packed payload exercises & ~15
    #    alignment below PIC_END and dispatches through func_8001B1B4 to LEVEL_DEST.
    flags_blob = _encode_flags(hdr0, seed0, reps0)
    if len(flags_blob) % 16 == 0:
        flags_blob += b"\x00"  # keep non-16-aligned to test the rounding of the buffer's start, & ~15
    run_slot("flags_level0", 0, 0x00220000, flags_blob, raw0, stype=1, first_swap=1)

    # 3. Synthetic ADAPTIVE-HUFFMAN level 2 (index=2, type=1, D_800D5B84=0): triggers osViSwapBuffer,
    #    dispatches through decodeHuffmanLzss (with workspace below the buffer), and checks distinct span.
    raw2, hdr2, seed2, reps2 = _synth_level(0x4C564C32, 0x00080000, 0x00080168)
    huff_blob = _encode_huffman(hdr2, seed2, reps2)
    run_slot("huff_level2", 2, 0x00230000, huff_blob, raw2, stype=1, first_swap=0)
    verify(SWAP_BUF, struct.pack(">I", PIC_END))
    verify(VI_NEXT_CTX, struct.pack(">H2xI", 0x30, PIC_END))

    # 4. Direct func_8001A9AC entry check (raw transfer to custom dest outside LEVEL_DEST).
    raw_dir = raw0[:0x80]
    rom_map.clear()
    rom_map[0x00240000] = raw_dir
    dmas.clear()
    hw.trace.clear()
    custom_dst = 0x80260000
    vm.mem_write(custom_dst - len(GUARD) - RAM, GUARD + b"\xEE" * len(raw_dir) + GUARD)
    vm.reg_write(reg.UC_MIPS_REG_SP, o32(STACK))
    vm.reg_write(reg.UC_MIPS_REG_RA, o32(STOP))
    for i, v in enumerate((0x00240000, custom_dst, len(raw_dir), 0)):
        vm.reg_write(reg.UC_MIPS_REG_A0 + i, o32(v))
    try:
        vm.emu_start(o32(STREAM_LOAD), o32(STOP), timeout=1_000_000, count=200000)
    except uc.UcError as err:
        raise ValueError(f"direct func_8001A9AC emulation fault {err}") from err
    if (vm.reg_read(reg.UC_MIPS_REG_PC) & U32) != STOP or dmas != [(0x00240000, custom_dst, len(raw_dir))]:
        raise ValueError("direct func_8001A9AC raw transfer failed")
    verify(custom_dst - len(GUARD), GUARD + raw_dir + GUARD)

    if executed != EXECUTED:
        raise ValueError(f"levelsupply missed routines: {sorted(hex(a) for a in EXECUTED - executed)}")
    print(f"MIPS levelsupply passed ({len(EXECUTED)} executed + 1 carrier C routines, raw/flags/Huffman to 8001A768)")
