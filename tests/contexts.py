"""Differential context switches with separate execution stacks and simulated I/O."""

from collections import defaultdict
from dataclasses import replace
from itertools import product
from pathlib import Path
from tempfile import TemporaryDirectory
import struct

import unicorn as uc
from unicorn import mips_const as reg
from os_calls import ACCESS, watch
from resources import RAM, SOURCE, STACK, machine, o32
from quotes import named
from rom import BOOT, BUILD, ROOT

EXCEPTION, POST, YIELD, INSERT, POP, DISPATCH = 0x800C4C60, 0x800C51B8, 0x800C52A0, 0x800C5330, 0x800C5378, 0x800C5388
ROUTINES = (EXCEPTION, POST, YIELD, INSERT, POP, DISPATCH)
HELPERS = ("copySaved", "copyWorking", "resumeThread", "dispatchRcp", "threadReturn")
THREAD_RETURN, DESTROY = 0x800C54C8, 0x800CCDA0
# This layout is private to the simulated C image. The exception and queue
# drafts occupy more space than their PAL entry points permit.
PLACEMENT = {pc: 0x80310000 + i * 0x2000 for i, pc in enumerate(ROUTINES)}
LINKS = {named(f"func_{pc:08X}"): addr for pc, addr in PLACEMENT.items()}
LINKS.update({name: 0x80320000 + i * 0x1000 for i, name in enumerate(HELPERS)})
PLACEMENT[THREAD_RETURN] = LINKS["threadReturn"]
LINKS.update(cpuRegisters=0x80300080, cpuExceptionReturn=0x80300090, cpuOverflow=0x803000A0)
SCRATCH = 0x80197E60
SENTINEL = 0x800E9AD0
READY, ACTIVE, FAULT = 0x800E9AD8, 0x800E9AE0, 0x800E9AE4
QUEUE, WAITING, CURRENT, NEXT, RECEIVER = 0x80200000, 0x80200100, 0x80200400, 0x80200800, 0x80200C00
EVENTS = 0x80195730
BANK = 0x80340000
CART_CALLBACK, PACKET = 0x80350000, 0x800CCA88
MASK_TABLE, PRIORITY = 0x800EF020, 0x800EEF00
MI_MASK, DEBUG_IO = 0x0430000C, 0x80000000
U32 = 0xFFFFFFFF
INTEGER = [reg.UC_MIPS_REG_0 + n for n in (*range(1, 26), *range(28, 32))]
INTEGER += [reg.UC_MIPS_REG_LO, reg.UC_MIPS_REG_HI]
FLOAT = [reg.UC_MIPS_REG_F0 + n for n in range(0, 32, 2)]
MEMORY = set(ACCESS.values())
PAIRS = {"lw": "ld", "sw": "sd"}


def compile_image(items, model_check, memory, overrides):
    """Compile the C call chain in a temporary address space without assigning status."""
    groups = defaultdict(list)
    pal = {}
    for pc in ROUTINES:
        item = items[f"func_{pc:08X}"]
        pal[pc] = memory[pc - BOOT:pc - BOOT + item.size]
        groups[item.file].append(replace(item, address=PLACEMENT[pc], size=0))
    source = groups[items["func_800C4C60"].file]
    for name in HELPERS:
        source.append(replace(source[0], id=name, symbol=name, address=LINKS[name]))
    draft = {}
    for path, group in groups.items():
        for r in model_check(group, overrides.get(path, ROOT / path), LINKS):
            if r.error or not r.actual or len(r.actual) > 0x1000:
                raise ValueError(f"cannot place {r.item.id} in the context test: {r.error or 'check its size'}")
            draft[r.item.address] = r.actual
    return pal, draft


def states():
    yield THREAD_RETURN, 0, 0, 0
    for fp in (0, 1):
        yield DISPATCH, 0, fp, 0
        for queue, priority in product((0, READY, WAITING), (2, 5, 8)):
            yield YIELD, queue, fp, priority
        for cause, priority in product((0, 0x100, 0x200, 0x300, 0x8000, 0x800, 0x1000, 0x9F00,
                                        0x24, 0x1000002C, 0x2000002C, 0x10), (2, 5, 8)):
            yield EXCEPTION, cause, fp, priority
    # The eret of a resume clears EXL and the callers of the switch turn IE off. PAL saves EXL as set.
    for status, mask in ((0x2000FF00, 0x3F), (0xFF00, 0), (0x2000AA00, 0x12)):
        yield YIELD, WAITING, status >> 29, 5, 0, 0, mask, status
    # A debug write can notify the event queue before advancing its counter.
    for mode, value in product(("normal", "no packet"), (0x7FFFFFFE, 0x7FFFFFFF, 0x80000000, U32)):
        yield EXCEPTION, 0x2000, 0, 5, 0, 0, 0x2D, 0x2000FF03, mode, value
    for pending, sp in product(range(64), (0, 0x100, 0x200)):
        yield EXCEPTION, 0x8F00, 1, 5, pending, sp, pending
    for cause, status in product((0x8F00, 0x1000, 0x1F00, 0x2000, 0x4000, 0x6000, 0xFF00,
                                  0x4024, 0x1000002C, 0x3000002C, 0x14),
                                 (0xFF03, 0x9303, 0x0003, 0x2000FF03)):
        for mode in ("full", "unregistered", "reset", "no callback", "no packet", "normal"):
            yield EXCEPTION, cause, 1, 2, 0x3F, 0x300, 0x15, status, mode


# The two debug paths before the table use the first Cause read. An IP5 or
# IP6 edge after it reaches the table's fault handler instead.
DEBUG_READ, DEBUG_WRITE = 0x800C4E34, 0x800C4E64


def irq_case(initial, enabled=255, late=None):
    status = 0x20000003 | (enabled << 8)
    return (EXCEPTION, initial << 8, 1, 2, 0x3F, 0x300, 0x15, status,
            "normal", 42, None if late is None else late << 8)


def irq_order(targets, case):
    first, status, late = case[1], case[7], case[-1]
    if first & status & 0x4000:
        return [DEBUG_READ]
    if first & status & 0x2000:
        return [DEBUG_WRITE]
    pending = status & (first if late is None else late) & 0xFF00
    order = []
    for bit in reversed(range(8)):
        if pending & (0x100 << bit):
            order.append(targets[bit + 1])
            if bit in (5, 6):
                return order  # fault
            if bit == 4:
                break  # pre-NMI defers lower-priority sources
    return order + [targets[0]]


def examples_with_routes(targets, cases):
    for case in states() if cases is None else cases:
        yield case, None
    if cases is None:
        for mask in range(256):
            for case in (irq_case(mask), irq_case(0, late=mask), irq_case(255, enabled=mask)):
                yield case, irq_order(targets, case)


def record_words(log):
    """Compare thread accesses in order relative to control and device operations.

    PAL loads or stores a register in one instruction. IDO may use two words in
    either order, so only join adjacent matching halves of a single register.
    The separate C register bank is outside the thread records.
    """
    used = []
    phase = 0
    for name, place, *_ in log:
        if name not in MEMORY:
            phase += 1
            continue
        address = place + SOURCE
        if not CURRENT <= address < RECEIVER + 0x1B0:
            continue
        other = (phase, name, address ^ 4)
        offset = (address - CURRENT) % (NEXT - CURRENT)
        saved = 0x20 <= offset < 0x118 or 0x130 <= offset < 0x1B0
        if saved and name in PAIRS and used and used[-1] == other:
            used[-1] = (phase, PAIRS[name], address & ~7)
        else:
            used.append((phase, {"ldc1": "ld", "sdc1": "sd"}.get(name, name), address))
    return used


class Context:
    def __init__(self, bodies, memory, pal, mask_table):
        from processor import HOOKS, MAP_DEBUG
        self.pal = pal
        self.vm, _, _ = machine(bodies, wide=True, wide_fp=True)
        vm = self.vm
        for base in (0x04040000, 0x04300000, 0x04400000, 0x04500000, 0x04600000, 0x04800000, DEBUG_IO):
            vm.mmio_map(base, 4096, self.io_read, base, self.io_write, base)
        # Run the same PAL setup in both machines to install the debug TLB
        # entry. The separate processor tests check this operation against C.
        vm.mem_write(MAP_DEBUG - RAM, memory[MAP_DEBUG - BOOT:MAP_DEBUG - BOOT + 88])
        stop = o32(0x80001000)
        vm.reg_write(reg.UC_MIPS_REG_RA, stop)
        vm.emu_start(o32(MAP_DEBUG), stop, count=100)
        if vm.reg_read(reg.UC_MIPS_REG_PC) != stop:
            raise ValueError("debug TLB setup did not return")
        if pal:
            vm.mem_write(PRIORITY - RAM, memory[PRIORITY - BOOT:PRIORITY - BOOT + 68])
            self.hook(0x800C4E94, self.debug_add, None)
            vm.hook_add(uc.UC_HOOK_INTR, self.trap)
        vm.mem_write(MASK_TABLE - RAM, mask_table)
        for pc, name in ((CART_CALLBACK, "cart"), (PACKET, "packet"), (DESTROY, "destroy"),
                         (POST if pal else PLACEMENT[POST], "post")):
            self.hook(pc, self.external, name)
        if pal:
            for start, body in bodies.items():
                for i, (word,) in enumerate(struct.iter_unpack(">I", body)):
                    opcode, rs = word >> 26, word >> 21 & 31
                    if opcode == 16 or (opcode == 17 and rs in (2, 6)):
                        self.hook(start + i * 4, self.control, word)
        else:
            for name in ("cpuRead", "cpuWrite"):
                self.hook(HOOKS[name], self.external, name)
            for name in ("cpuRegisters", "cpuExceptionReturn", "cpuOverflow"):
                self.hook(LINKS[name], self.external, name)
        self.orders = [[]]
        for pc in (YIELD, DISPATCH) if pal else (PLACEMENT[YIELD], PLACEMENT[DISPATCH], *map(LINKS.get, HELPERS[:3])):
            watch(vm, o32(pc), bodies[pc], self.orders)

    def hook(self, pc, fn, detail):
        self.vm.hook_add(uc.UC_HOOK_CODE, fn, detail, begin=o32(pc), end=o32(pc))

    def debug_add(self, vm, pc, size, _):
        self.counter = vm.reg_read(reg.UC_MIPS_REG_T1) & U32

    def trap(self, vm, number, _):
        # Unicorn reports integer overflow on the PAL addi as exception 21.
        if number != 21 or self.counter != 0x7FFFFFFF:
            raise ValueError(f"unexpected CPU exception {number}")
        self.overflow = True
        vm.emu_stop()

    def io_read(self, vm, offset, size, base):
        self.log.append(("load", base + offset, size))
        return self.devices[base + offset]

    def io_write(self, vm, offset, size, value, base):
        self.log.append(("store", base + offset, size, value))

    def control(self, vm, pc, size, word):
        if word >> 21 & 31 == 16 and word & 63 == 24:  # eret
            self.returned = True
            vm.emu_stop()
            return
        rt, rd = reg.UC_MIPS_REG_0 + (word >> 16 & 31), word >> 11 & 31
        if word >> 21 & 4:
            self.write(rd, vm.reg_read(rt))
        else:
            vm.reg_write(rt, o32(self.read(rd)))
        vm.reg_write(reg.UC_MIPS_REG_PC, pc + 4)

    def read(self, index):
        self.log.append(("read", index))
        value = self.cp[index]
        if index == 13 and self.next_cause is not None:
            self.cp[index], self.next_cause = self.next_cause, None
        return value

    def write(self, index, value):
        self.log.append(("write", index, value & U32))
        self.cp[index] = value & U32

    def external(self, vm, pc, size, name):
        a0 = vm.reg_read(reg.UC_MIPS_REG_A0) & U32
        if name == "cart" and self.scratch_callback:
            vm.reg_write(reg.UC_MIPS_REG_T0, 0x12345778)
        if name == "destroy":
            self.destroyed = a0
            vm.emu_stop()
            return
        if name == "post":
            self.log.append((name, a0))
            return
        if name == "cpuRead":
            vm.reg_write(reg.UC_MIPS_REG_V0, o32(self.read(a0)))
        elif name == "cpuWrite":
            self.write(a0, vm.reg_read(reg.UC_MIPS_REG_A1))
        elif name == "cpuRegisters":
            vm.reg_write(reg.UC_MIPS_REG_V0, o32(BANK))
        elif name == "cpuOverflow":
            self.overflow = True
            vm.emu_stop()
            return
        elif name == "cpuExceptionReturn":
            self.returned = True
            vm.emu_stop()
            return
        else:
            self.log.append((name, a0 if name == "packet" else 0))
        vm.reg_write(reg.UC_MIPS_REG_PC, vm.reg_read(reg.UC_MIPS_REG_RA))

    def words(self, addr, *values):
        self.vm.mem_write(addr - RAM, struct.pack(f">{len(values)}I", *values))

    def thread(self, address, priority, fp, link):
        self.vm.mem_write(address - RAM, bytes([address >> 8 & 255]) * 0x1B0)
        self.words(address, link, priority, READY, 0, 2 << 16, 1, fp)
        self.words(address + 0x118, 0x2000FF03, 0x80001E40, 0, 0, 0x17, 0x1000800)
        for i in range(16):
            self.vm.mem_write(address - RAM + 0x130 + 8 * i, struct.pack(">d", 3.25 + i))

    def run(self, entry, arg, fp, priority, pending=0, sp=0, mask=0x2D, status=0x2000FF03,
            mode="normal", counter=42, next_cause=None):
        self.next_cause = next_cause
        self.scratch_callback = mode == "cart overwrites t0"
        vm = self.vm
        self.cp = {8: 0x80123456, 11: 0xFFEEDDCC, 12: status, 13: arg, 14: 0x80001100, 31: 0x1000000}
        self.counter = None
        self.overflow = False
        self.returned = False
        self.destroyed = None
        self.log = self.orders[0] = []
        self.words(SENTINEL, 0, U32, NEXT, SENTINEL, CURRENT, 0)
        self.words(0x800E90F8, int(mode == "reset"))
        self.words(0x800E9AF4, 0 if mode == "no callback" else CART_CALLBACK)
        self.words(0x800E9B04, 0, 0)
        self.words(0x800E9EC0, int(mode != "no packet"), counter)
        self.words(WAITING, SENTINEL)
        self.thread(CURRENT, priority, fp, 0)
        self.thread(NEXT, 5, 1 - fp, SENTINEL)
        self.thread(RECEIVER, 7, 0, SENTINEL)
        self.words(RECEIVER + 8, QUEUE)
        self.words(QUEUE, RECEIVER if pending else SENTINEL, SENTINEL, 32 if mode == "full" else 0, 30, 32, QUEUE + 32)
        vm.mem_write(QUEUE - RAM + 32, b"\xA5" * 128)
        for i in range(16):
            self.words(EVENTS + 8 * i, 0 if mode == "unregistered" else QUEUE, 0xB000 + i)
        vm.mem_write(SCRATCH - RAM, bytes(0x1B0))
        self.devices = {0x04040010: sp, MI_MASK - 4: pending, MI_MASK: mask, DEBUG_IO: 0x85012345}
        for i, number in enumerate(INTEGER):
            vm.reg_write(number, 0xABCDEF0099000000 + i)
        for i, number in enumerate(FLOAT):
            vm.reg_write(number, 0x4010000010000000 + i)
        vm.reg_write(reg.UC_MIPS_REG_SP, o32(STACK - 0x4000))
        vm.reg_write(reg.UC_MIPS_REG_RA, o32(0x80001E4C))
        if entry == YIELD:
            vm.reg_write(reg.UC_MIPS_REG_A0, o32(arg))
        if not self.pal:
            for start, registers in ((0x20, INTEGER), (0x130, FLOAT)):
                values = b"".join(struct.pack(">Q", vm.reg_read(r)) for r in registers)
                vm.mem_write(BANK - RAM + start, values)
            vm.reg_write(reg.UC_MIPS_REG_SP, o32(STACK))
        start = entry if self.pal else PLACEMENT[entry]
        try:
            vm.emu_start(o32(start), 0, count=50000)
        except uc.UcError as e:
            raise ValueError(f"{start:08X} failed at {vm.reg_read(reg.UC_MIPS_REG_PC):016X}: {e}") from e
        if entry == THREAD_RETURN and self.destroyed is not None:
            return {"destroy thread": self.destroyed}
        if (not self.returned and not self.overflow) or entry == THREAD_RETURN:
            raise ValueError(f"context switch did not reach exception return from {start:08X}")
        result = {"overflow": self.overflow, "events and registers": [e for e in self.log if e[0] not in MEMORY],
                  "control": self.cp}
        for address, count in ((SENTINEL, 0x3C), (0x800E90F8, 4), (0x800E9EC0, 8),
                               (QUEUE, 0x110), (CURRENT, 0x1B0), (NEXT, 0x1B0), (RECEIVER, 0x1B0),
                               (SCRATCH, 0x1B0), (EVENTS, 128)):
            result[f"{address:08X}"] = bytes(vm.mem_read(address - RAM, count))
        if self.overflow:
            # Stop before the nested exception. No thread has resumed.
            return result
        for start, registers in ((0x20, INTEGER), (0x130, FLOAT)):
            if self.pal:
                raw = b"".join(struct.pack(">Q", vm.reg_read(r)) for r in registers)
            else:
                raw = bytes(vm.mem_read(BANK - RAM + start, len(registers) * 8))
            result[f"resumed registers {start:X}"] = raw
        if entry in (YIELD, DISPATCH):
            result["thread records"] = record_words(self.log)
        return result


def exercise(pal, draft, memory, mask_table, cases=None):
    ref = Context(pal, memory, True, memory[MASK_TABLE - BOOT:MASK_TABLE - BOOT + 128])
    ours = Context(draft, memory, False, mask_table)
    targets = struct.unpack_from(">9I", memory, PRIORITY - BOOT + 32)
    route = []
    for pc in set(targets) | {DEBUG_READ, DEBUG_WRITE}:
        ref.hook(pc, lambda vm, addr, size, label: route.append(label), pc)
    count = 0
    for case, expected in examples_with_routes(targets, cases):
        route.clear()
        a, b = ref.run(*case), ours.run(*case)
        if expected is not None and route != expected:
            raise ValueError(f"interrupt order for {case}: {list(map(hex, route))} != {list(map(hex, expected))}")
        for field in a:
            if a[field] != b[field]:
                if isinstance(a[field], bytes):
                    delta = next(k for k in range(len(a[field])) if a[field][k] != b[field][k])
                    detail = f"offset {delta:X}, PAL {a[field][delta]:02X}, compiled {b[field][delta]:02X}"
                elif field == "thread records":
                    i = next((i for i, pair in enumerate(zip(a[field], b[field])) if pair[0] != pair[1]),
                             min(len(a[field]), len(b[field])))
                    detail = f"access {i}, PAL {a[field][i:i+1]}, compiled {b[field][i:i+1]}"
                else:
                    detail = f"PAL {a[field]}, compiled {b[field]}"
                raise ValueError(f"switch {case} differs in {field} at {detail}")
        count += 1
    if cases is None:
        # PAL holds Cause in caller-saved t0 over jalr at 800C4F3C. The C
        # model expects a preserving callback. Probe this limit separately
        # and check the values passed to mtc0, without assuming that all
        # bits of the register would be writable on hardware.
        for cause, writes in ((0x900, [0x12345678]), (0xB00, [0x12345578, 0x12345478])):
            observed = ref.run(EXCEPTION, cause, 1, 2, mode="cart overwrites t0")
            actual = [op[2] for op in observed["events and registers"] if op[:2] == ("write", 13)]
            if actual != writes:
                raise ValueError(f"unexpected Cause after cartridge callback: {actual}")
    print(f"PAL and compiled thread handling agree on {count} examples including context switches and events")


def controls(items, model_check, memory, mask_table):
    pal, draft = compile_image(items, model_check, memory, {})
    exercise(pal, draft, memory, mask_table)
    examples = (
        ("thread->priority < D_800E9AD8->priority", "thread->priority <= D_800E9AD8->priority", "events and registers"),
        ("i = 10; i < 16", "i = 9; i < 16", "80200400"),
        ("COPROC_STATUS_REG = COPROC_CLEAR_INTR;", "COPROC_STATUS_REG = 4;", "events and registers"),
        ("DEBUG_READ_INTR_REG = 0;", "DEBUG_WRITE_INTR_REG = 0;", "events and registers"),
        ("thread->status = status | CPU_STATUS_EXCEPTION_LEVEL;", "thread->status = status;", "80200400"),
        ("D_800E9EC4 == 0x7FFFFFFFU", "D_800E9EC4 == 0x80000000U", "overflow"),
        ("if (pending & CPU_INTR_SOFT0)", "if (cause & CPU_INTR_SOFT0)", "events and registers",
         irq_case(255, enabled=2)),
        ("if (pending & (CPU_INTR_DEBUG_READ | CPU_INTR_DEBUG_WRITE))", "if (pending & CPU_INTR_DEBUG_READ)",
         "events and registers", irq_case(0, late=0xA0)),
        ("(pending & CPU_INTR_DEBUG_READ)) {",
         "(pending & CPU_INTR_DEBUG_READ) && !(pending & CPU_INTR_DEBUG_WRITE)) {",
         "events and registers", irq_case(0x60)),
        # Each of these changes leaves the final bytes intact.
        ("(unsigned int)regs->ra", "(unsigned int)thread->ra", "thread records"),
        ("    regs->lo = thread->lo;\n    regs->at = thread->at;",
         "    regs->at = thread->at;\n    regs->lo = thread->lo;", "thread records"),
        ("    regs->ra = thread->ra;\n    cpuWrite(C0_EPC, thread->pc);",
         "    cpuWrite(C0_EPC, thread->pc);\n    regs->ra = thread->ra;", "thread records"),
    )
    path = items["func_800C4C60"].file
    src = (ROOT / path).read_text()
    with TemporaryDirectory(dir=BUILD) as folder:
        override = Path(folder, Path(path).name)
        for before, after, reason, *cases in examples:
            before, after = named(before), named(after)
            if src.count(before) != 1:
                raise ValueError(f"update the switch control for {before}")
            override.write_text(src.replace(before, after), newline="\n")
            pal, draft = compile_image(items, model_check, memory, {path: override})
            try:
                exercise(pal, draft, memory, mask_table, cases or states())
            except ValueError as exc:
                if f"differs in {reason} at " in str(exc):
                    continue
                raise
            raise ValueError(f"thread example missed a planted mistake in {before}")
    return len(examples)
