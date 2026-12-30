"""Run the C hardware models with the same callers as the PAL OS routines.

These test addresses exist only in the emulator. A call to an open symbol
enters a separately compiled C function. No original instructions or assembly
stubs are needed in this image. The test switches the stack and captures the
current register bank before C can clobber the interrupted thread's registers.
"""
from collections import defaultdict
import struct

from unicorn import mips_const as reg
import contexts
import processor
from processor import U32
from resources import RAM, o32
from rom import ROOT

BANKS = ((0x20, contexts.INTEGER), (0x130, contexts.FLOAT))
SCHEDULER_STACK = 0x80341000
MODEL_BASE = 0x80350000
MODEL_STRIDE = 0x1000


class Models:
    def __init__(self, items, model_check, memory, overrides, routines):
        """Use the context tests' relocation map, plus one page per other model."""
        _, self.bodies = contexts.compile_image(items, model_check, memory, overrides)
        self.targets = {pc: contexts.PLACEMENT[pc] for pc in contexts.ROUTINES}
        groups = defaultdict(list)
        for pc in sorted(routines - self.targets.keys()):
            item = items[f"func_{pc:08X}"]
            groups[item.file].append(item)
        results = [r for file, group in groups.items()
                   for r in model_check(group, overrides.get(file, ROOT / file))]
        self.mask_table = processor.mask_commands(results)
        for i, result in enumerate(results):
            if result.error or not 0 < len(result.actual) <= MODEL_STRIDE:
                raise ValueError(f"cannot place model {result.item.id}: {result.error or 'size'}")
            pc = MODEL_BASE + i * MODEL_STRIDE
            self.targets[result.item.address] = pc
            self.bodies[pc] = result.actual
        if self.targets.keys() != routines:
            raise ValueError("incomplete set of startup models")
        self.hooks = {pc: name for name, pc in processor.HOOKS.items()}
        for name in ("cpuRegisters", "cpuExceptionReturn", "cpuOverflow"):
            self.hooks[contexts.LINKS[name]] = name

    def image(self, linked, sizes):
        # The initializer copies a 16-byte vector. Check its destinations as
        # usual. The simulated exception entry transfers to the complete C
        # handler in its own frame, without executing the four copied words.
        code = dict(linked)
        for address, body in self.bodies.items():
            if not (0x80300000 <= address and address + len(body) <= 0x80380000):
                raise ValueError("model outside reserved emulator space")
            if any(pc < address + len(body) and address < pc + len(data) for pc, data in code.items()):
                raise ValueError(f"overlapping startup model at {address:08X}")
            code[address] = body
        for address in self.targets.keys() | self.hooks.keys():
            if any(pc < address + 16 and address < pc + len(data) for pc, data in code.items()):
                raise ValueError(f"startup model shadows linked code at {address:08X}")
        code[contexts.EXCEPTION] = code[self.targets[contexts.EXCEPTION]][:16]
        return code, sizes | {pc: len(body) for pc, body in self.bodies.items()}

    def enter(self, cpu, pc, ops, eret):
        if pc in self.targets:
            if pc in (contexts.EXCEPTION, contexts.YIELD, contexts.DISPATCH):
                for start, registers in BANKS:
                    data = struct.pack(f">{len(registers)}Q", *(cpu.reg_read(r) for r in registers))
                    cpu.mem_write(contexts.BANK - RAM + start, data)
                cpu.reg_write(reg.UC_MIPS_REG_SP, o32(SCHEDULER_STACK))
            cpu.reg_write(reg.UC_MIPS_REG_PC, o32(self.targets[pc]))
            return True

        name = self.hooks.get(pc)
        if name is None:
            return False
        if name == "cpuOverflow":
            raise ValueError("unexpected arithmetic overflow during startup")
        if name == "cpuExceptionReturn":
            for start, registers in BANKS:
                data = cpu.mem_read(contexts.BANK - RAM + start, len(registers) * 8)
                for number, (value,) in zip(registers, struct.iter_unpack(">Q", data)):
                    cpu.reg_write(number, value)
            eret(cpu, pc, 0, None)
            return True
        if name == "cpuRegisters":
            value = contexts.BANK
        else:
            width = {"cpuRead": 1, "cpuWrite": 2, "cpuCache": 2}.get(name, 0)
            value = ops.op(name, *(cpu.reg_read(reg.UC_MIPS_REG_A0 + i) & U32 for i in range(width)))
        if value is not None:
            cpu.reg_write(reg.UC_MIPS_REG_V0, o32(value))
        cpu.reg_write(reg.UC_MIPS_REG_PC, cpu.reg_read(reg.UC_MIPS_REG_RA))
        return True
