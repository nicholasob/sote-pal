"""Run PAL instructions and the open C processor models on simulated registers.

The hardware interface has addresses only in this test. Never supply these
addresses to the byte comparison, the status writer or the ELF builder.
"""
import struct
from collections import defaultdict
from itertools import product
from pathlib import Path
from tempfile import TemporaryDirectory

import unicorn as uc
from unicorn import mips_const as reg
from resources import RAM, machine
from rom import BOOT, BUILD, ROOT

INVALIDATE, FLUSH, WRITEBACK, ICACHE = 0x800BE520, 0x800BF320, 0x800C2010, 0x800C9900
GET_COUNT, DISABLE, RESTORE = 0x800C3510, 0x800C4BE0, 0x800C4C00
SET_MASK, SET_STATUS, GET_STATUS = 0x800C85A0, 0x800C9830, 0x800C9840
SET_FPC, SET_COMPARE, GET_CAUSE = 0x800C9850, 0x800CEC50, 0x800CEC60
LOOKUP, MAP_DEBUG = 0x800C5510, 0x800C9980
CACHES = (INVALIDATE, FLUSH, WRITEBACK, ICACHE)
ROUTINES = (*CACHES, GET_COUNT, DISABLE, RESTORE, SET_MASK, SET_STATUS,
            GET_STATUS, SET_FPC, SET_COMPARE, GET_CAUSE, LOOKUP, MAP_DEBUG)
DEVICES = ("cpuRead", "cpuWrite", "cpuCache", "cpuTlbRead", "cpuTlbProbe", "cpuTlbWriteIndexed")
HOOKS = {symbol: 0x80300000 + i * 16 for i, symbol in enumerate(DEVICES)}
MASK_TABLE = 0x800EF020
MI = 0x0430000C
INDEX, LO0, LO1, MASK, COUNT, HI, COMPARE, STATUS, CAUSE, FPC = 0, 2, 3, 5, 9, 10, 11, 12, 13, 31
U32 = 0xFFFFFFFF


class Hardware:
    """Control registers, an indexed translation buffer and an ordered cache log."""

    def __init__(self):
        self.control = {}
        self.tlb = {}
        self.trace = []

    def op(self, name, *args):
        r = self.control
        self.trace.append((name, *args))
        if name == "cpuRead":
            return r[args[0]]
        if name == "cpuWrite":
            r[args[0]] = args[1]
        elif name == "cpuTlbWriteIndexed":
            self.tlb[r[INDEX]] = r[HI], r[MASK], r[LO0], r[LO1]
        elif name == "cpuTlbRead":
            r[HI], r[MASK], r[LO0], r[LO1] = self.tlb[r[INDEX]]
        elif name == "cpuTlbProbe":
            r[INDEX] = 0x80000000
            for index, (tag, mask, even, odd) in self.tlb.items():
                different = tag ^ r[HI]
                if not (different & ~(mask | 0x1FFF)) and (even & odd & 1 or not (different & 255)):
                    r[INDEX] = index
                    break
        elif name != "cpuCache":
            raise ValueError(f"unknown processor operation {name}")

    def primitive(self, vm, pc, size, name):
        arity = {"cpuRead": 1, "cpuWrite": 2, "cpuCache": 2}.get(name, 0)
        value = self.op(name, *(vm.reg_read(reg.UC_MIPS_REG_A0 + i) for i in range(arity)))
        if value is not None:
            vm.reg_write(reg.UC_MIPS_REG_V0, value)
        vm.reg_write(reg.UC_MIPS_REG_PC, vm.reg_read(reg.UC_MIPS_REG_RA))

    def instruction(self, vm, pc, size, word):
        # Decode only peripheral effects. Unicorn handles branches, arithmetic,
        # addresses and the caller's registers in the original code.
        opcode, rs = word >> 26, word >> 21 & 31
        rt, rd = word >> 16 & 31, word >> 11 & 31
        if opcode == 0x2F:  # cache
            displacement = (word & 65535) - ((word >> 15 & 1) << 16)
            address = (vm.reg_read(reg.UC_MIPS_REG_0 + rs) + displacement) & U32
            self.op("cpuCache", rt, address)
        elif opcode == 16 and rs == 16:
            self.op({1: "cpuTlbRead", 2: "cpuTlbWriteIndexed", 8: "cpuTlbProbe"}[word & 63])
        elif (opcode, rs) in ((16, 0), (17, 2)):
            vm.reg_write(reg.UC_MIPS_REG_0 + rt, self.op("cpuRead", rd))
        elif (opcode, rs) in ((16, 4), (17, 6)):
            self.op("cpuWrite", rd, vm.reg_read(reg.UC_MIPS_REG_0 + rt))
        else:
            raise ValueError(f"unknown peripheral instruction at {pc:08X}")
        vm.reg_write(reg.UC_MIPS_REG_PC, pc + 4)

    def intercept(self, vm, code, *, eret=None):
        for start, data in code.items():
            for i, (word,) in enumerate(struct.iter_unpack(">I", data)):
                opcode, rs = word >> 26, word >> 21 & 31
                if opcode in (16, 47) or (opcode == 17 and rs in (2, 6)):
                    pc = start + i * 4
                    callback = eret if eret and word == 0x42000018 else self.instruction
                    vm.hook_add(uc.UC_HOOK_CODE, callback, word, begin=pc, end=pc)


def runner(entry, bodies, table, original):
    code = {entry: bodies[entry]}
    if entry in (WRITEBACK, INVALIDATE):
        code[FLUSH] = bodies[FLUSH]
    hw = Hardware()
    vm, call, _ = machine(code, name="processor", limit=40000, timeout_us=0)
    vm.mem_map(MI & ~4095, 4096)
    vm.mem_write(MASK_TABLE - RAM, table)
    if original:
        hw.intercept(vm, code)
    else:
        for name, pc in HOOKS.items():
            vm.hook_add(uc.UC_HOOK_CODE, hw.primitive, name, begin=pc, end=pc)

    def simulate(args, status=0, pages=None):
        hw.trace.clear()
        hw.control = {COUNT: 0x81234567, COMPARE: 0x77777777, STATUS: status, CAUSE: 0x80000300,
                      FPC: 0x1000800, HI: 0x0040000A}
        hw.tlb = dict(pages or {})
        vm.mem_write(MI, struct.pack(">I", 0x35))
        value = call(entry, *args)
        if entry in (*CACHES, RESTORE, SET_STATUS, SET_COMPARE, MAP_DEBUG):
            value = None
        return value, hw.control, hw.tlb, struct.unpack(">I", vm.mem_read(MI, 4))[0], hw.trace

    return simulate


def examples(entry):
    if entry == FLUSH or entry in (GET_COUNT, GET_CAUSE, MAP_DEBUG):
        yield (), 0, {}
    elif entry in CACHES:
        step, capacity = (32, 16384) if entry == ICACHE else (16, 8192)
        for skew, length in product((0, 1, step - 1), (-1, 0, 1, step - 1, step, step + 1, step * 3, 169)):
            yield (0x80104000 + skew, length), 0, {}
        for length in (capacity - 1, capacity, capacity + 1):
            yield (0x80104011, length), 0, {}
        yield (0xFFFFFFF8, 24), 0, {}
    elif entry == SET_MASK:
        for index in range(64):
            yield ((index << 16) | 0xAA00 | (index & 1),), 0x20005501 ^ (index >> 1 & 1), {}
    elif entry == LOOKUP:
        for page_size, odd, valid, asid in product((4096, 16384, 65536), (0, 1), (0, 1), (10, 11)):
            address = 0x10000000 + page_size * odd + 0x2F0
            low = [0x10000 | 2, 0x18000 | 2]
            if not valid:
                low[odd] &= ~2
            pages = {7: (0x10000000 | asid, page_size * 2 - 8192, *low)}
            yield (address,), 0, pages
        yield (0x1234,), 0, {}
        yield (0xC0000008,), 0, {31: (0xC0000000, 0, 0x02000017, 1)}
    else:
        for status in (0, 1, 0x2000FF03, 0xFF00):
            if entry in (GET_STATUS, DISABLE):
                yield (), status, {}
            else:
                for value in (0, 1, 0x80110008):
                    yield (value,), status, {}


def mask_commands(results):
    """Extract the table IDO emitted for the C interrupt mask routine."""
    tables = [data for r in results if r.item.address == SET_MASK and not r.error
              for address, data in r.initialized if address == MASK_TABLE]
    if len(tables) != 1 or len(tables[0]) != 128:
        raise ValueError("missing compiled table of 64 MI interrupt commands")
    for i, (word,) in enumerate(struct.iter_unpack(">H", tables[0])):
        # In each pair a 1 clears the interrupt and a 2 enables it.
        if word != sum((1 + (i >> j & 1)) << (2 * j) for j in range(6)):
            raise ValueError(f"unexpected MI interrupt commands for mask {i}")
    return tables[0]


def exercise(results, memory):
    compiled = {}
    original = {}
    for r in results:
        pc = r.item.address
        if not r.actual or r.error:
            raise ValueError(f"cannot run {r.item.id}: {r.error or 'missing code'}")
        compiled[pc] = r.actual
        original[pc] = memory[pc - BOOT:pc - BOOT + r.item.size]
    reference = memory[MASK_TABLE - BOOT:MASK_TABLE - BOOT + 128]
    table = mask_commands(results)
    count = 0
    for pc in ROUTINES:
        pal = runner(pc, original, reference, True)
        draft = runner(pc, compiled, table, False)
        for args, status, pages in examples(pc):
            a = pal(args, status, pages)
            b = draft(args, status, pages)
            if a != b:
                fields = ("result", "control registers", "TLB", "MI mask", "operation order")
                diff = next(k for k in range(len(a)) if a[k] != b[k])
                raise ValueError(f"processor {pc:08X}{args} differs in {fields[diff]}: "
                                 f"{str(a[diff])[:150]} vs {str(b[diff])[:150]}")
            count += 1
    print(f"PAL and {len(ROUTINES)} C processor models agree on {count} examples, "
          "including ordered cache operations, interrupt masks and TLB lookups")
    return table


def controls(items, model_check, memory):
    groups = defaultdict(list)
    for pc in ROUTINES:
        item = items[f"func_{pc:08X}"]
        groups[item.file].append(item)
    results = [r for path, group in groups.items() for r in model_check(group, ROOT / path)]
    table = exercise(results, memory)
    cases = (
        (INVALIDATE, "D_WRITEBACK_INVALIDATE, line", "D_INVALIDATE, line", "operation order"),
        (SET_MASK, "status &= ~INTERRUPT_LINES;", "status &= ~(INTERRUPT_LINES | INTERRUPT_ENABLE);",
         "control registers"),
        (LOOKUP, "C0_ENTRYLO1 : C0_ENTRYLO0", "C0_ENTRYLO0 : C0_ENTRYLO1", "result"),
    )
    with TemporaryDirectory(dir=BUILD) as folder:
        for pc, before, after, reason in cases:
            item = items[f"func_{pc:08X}"]
            src = (ROOT / item.file).read_text()
            if src.count(before) != 1:
                raise ValueError(f"update the processor control for {item.id}")
            draft = Path(folder, Path(item.file).name)
            draft.write_text(src.replace(before, after), newline="\n")
            changed, = model_check([item], draft)
            try:
                exercise([changed if r.item == item else r for r in results], memory)
            except ValueError as exc:
                if f"{pc:08X}" in str(exc) and f"differs in {reason}" in str(exc):
                    continue
                raise
            raise ValueError(f"processor example missed a planted mistake in {item.id}")
        item = items[f"func_{SET_MASK:08X}"]
        draft = Path(folder, Path(item.file).name)
        src = (ROOT / item.file).read_text()
        if src.count("MI_SET_DP 0x0800") != 1:
            raise ValueError("update the MI table control")
        draft.write_text(src.replace("MI_SET_DP 0x0800", "MI_SET_DP 0x0400"), newline="\n")
        damaged, = model_check([item], draft)
        if "literal differs at 800EF060" not in damaged.error:
            raise ValueError(f"missed the wrong DP command for mask 32: {damaged.error}")
    return len(cases) + 1, table
