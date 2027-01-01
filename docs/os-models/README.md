# PAL operating system routines

The verifier keeps two descriptions of these routines. IDO assembles the MIPS sources for the exact comparison. The C models let us test the same operations in a simulation, including cases where C needs a register bank, a cache operation or a different stack frame.

Run `python tools/check.py --assembly` to check every entry. Use `--show 800C3510` to inspect one, and `--c-only --show 800C3510` to see how its model differs. `--cpu` and `--os` compare behavior using synthetic cases. The tests exclude real device timing and arbitrary interrupt interleavings. Hardware interfaces in `src/os/machine.h` have test addresses only.

| Routine | Bytes | MIPS source | C model | Model test |
|---|---:|---|---|---|
| [800BE520](#func_800be520) | 172 | [dcache_invalidate.s](../../src/os/asm/dcache_invalidate.s) | [cache.c](../../src/os/cache.c) | `--cpu` |
| [800BF320](#func_800bf320) | 40 | [dcache_all.s](../../src/os/asm/dcache_all.s) | [cache.c](../../src/os/cache.c) | `--cpu` |
| [800C2010](#func_800c2010) | 116 | [dcache_writeback.s](../../src/os/asm/dcache_writeback.s) | [cache.c](../../src/os/cache.c) | `--cpu` |
| [800C3510](#func_800c3510) | 12 | [count.s](../../src/os/asm/count.s) | [processor.c](../../src/os/processor.c) | `--cpu` |
| [800C4BE0](#func_800c4be0) | 32 | [interrupt.s](../../src/os/asm/interrupt.s) | [processor.c](../../src/os/processor.c) | `--cpu` |
| [800C4C00](#func_800c4c00) | 28 | [interrupt.s](../../src/os/asm/interrupt.s) | [processor.c](../../src/os/processor.c) | `--cpu` |
| [800C4C60](func_800C4C60.md) | 1368 | [exception.s](../../src/os/asm/exception.s) | [exception.c](../../src/os/exception.c) | `--cpu` |
| [800C51B8](func_800C51B8.md) | 232 | [exception.s](../../src/os/asm/exception.s) | [event_post.c](../../src/os/event_post.c) | `--os` |
| [800C52A0](func_800C52A0.md) | 144 | [exception.s](../../src/os/asm/exception.s) | [exception.c](../../src/os/exception.c) | `--cpu` |
| [800C5330](func_800C5330.md) | 72 | [exception.s](../../src/os/asm/exception.s) | [thread_queue_insert.c](../../src/os/thread_queue_insert.c) | `--os` |
| [800C5378](func_800C5378.md) | 16 | [exception.s](../../src/os/asm/exception.s) | [thread_queue_insert.c](../../src/os/thread_queue_insert.c) | `--os` |
| [800C5388](func_800C5388.md) | 328 | [exception.s](../../src/os/asm/exception.s) | [exception.c](../../src/os/exception.c) | `--cpu` |
| [800C5510](#func_800c5510) | 184 | [tlb_probe.s](../../src/os/asm/tlb_probe.s) | [tlb.c](../../src/os/tlb.c) | `--cpu` |
| [800C85A0](#func_800c85a0) | 96 | [mask.s](../../src/os/asm/mask.s) | [processor.c](../../src/os/processor.c) | `--cpu` |
| [800C9830](#func_800c9830) | 16 | [status.s](../../src/os/asm/status.s) | [processor.c](../../src/os/processor.c) | `--cpu` |
| [800C9840](#func_800c9840) | 12 | [status.s](../../src/os/asm/status.s) | [processor.c](../../src/os/processor.c) | `--cpu` |
| [800C9850](#func_800c9850) | 16 | [fpcsr.s](../../src/os/asm/fpcsr.s) | [processor.c](../../src/os/processor.c) | `--cpu` |
| [800C9900](#func_800c9900) | 116 | [icache_invalidate.s](../../src/os/asm/icache_invalidate.s) | [cache.c](../../src/os/cache.c) | `--cpu` |
| [800C9980](#func_800c9980) | 88 | [tlb_debug.s](../../src/os/asm/tlb_debug.s) | [tlb.c](../../src/os/tlb.c) | `--cpu` |
| [800C9A80](func_800C9A80.md) | 156 | [bzero.s](../../src/os/asm/bzero.s) | [memory.c](../../src/os/memory.c) | `--os` |
| [800C9B30](func_800C9B30.md) | 772 | [bcopy.s](../../src/os/asm/bcopy.s) | [memory.c](../../src/os/memory.c) | `--os` |
| [800CEC50](#func_800cec50) | 12 | [compare.s](../../src/os/asm/compare.s) | [processor.c](../../src/os/processor.c) | `--cpu` |
| [800CEC60](#func_800cec60) | 12 | [cause.s](../../src/os/asm/cause.s) | [processor.c](../../src/os/processor.c) | `--cpu` |

The 23 rows span 4,040 indexed bytes. Each is counted once. The existing boundaries are useful for comparing builds. Some branch destinations cross them, especially the coprocessor handler inside the posting routine.

## Processor, cache and TLB observations

### func_800BE520

PAL uses cache operations 0x15 at 0x800BE55C and 0x800BE580 for the partial first and last 16-byte lines. Operation 0x11 at 0x800BE590 covers the fully overwritten lines. For ranges of at least 8 KiB, operation 1 at 0x800BE5B4 sweeps all indices.

### func_800BF320

The loop at 0x800BF330 applies cache operation 1 at 16-byte intervals from 0x80000000 through 0x80001FF0. The C uses the same sweep for large data ranges in the two other data cache routines.

### func_800C2010

The data writeback uses cache operation 0x19 at 0x800C2048. Each line is 16 bytes. At 8 KiB or more the sweep at 0x800C206C uses operation 1 by index.

### func_800C3510

The instruction at 0x800C3510 reads CP0 Count directly into the return register. The C returns the simulated counter. Callers include the timer update in `src/os/timer.c`.

### func_800C4BE0

The load from CP0 Status at 0x800C4BE0 and the write at 0x800C4BEC clear bit 0 and preserve the other bits. The return is the previous value of bit 0.

### func_800C4C00

At 0x800C4C04 PAL combines the argument with CP0 Status using OR. The write at 0x800C4C08 can set bits but cannot clear them. Passing zero leaves the current status intact.

### func_800C5510

The lookup saves EntryHi, keeps its low ASID byte and probes the paired-page address at 0x800C5534. PageMask determines the page size and selects the low register at 0x800C557C or 0x800C5588. Both invalid and missing mappings return all ones. The path at 0x800C55BC restores EntryHi.

### func_800C85A0

The halfword load at 0x800C85CC selects one of 64 MI mask commands at 0x800EF020. The status operation at 0x800C85E4 clears bits 8 to 15 and retains bit 0 before ORing the new mask. The previous MI mask and status bits form the return value.

### func_800C9830

PAL writes the argument to CP0 Status at 0x800C9830. The initialization routine calls this after reading Status. The two delay instructions concern the hardware pipeline.

### func_800C9840

The instruction at 0x800C9840 reads CP0 Status directly into the return register. See the associated setter at 0x800C9830.

### func_800C9850

The pair at 0x800C9850 and 0x800C9854 returns the old floating-point control and status register and installs the supplied value. The caller in `src/os/system_init.c` ignores the return.

### func_800C9900

The instruction cache uses 32-byte lines. The loop at 0x800C9938 uses operation 0x10. The full 16 KiB sweep at 0x800C995C uses operation 0 by index.

### func_800C9980

PAL selects index 31 and writes a TLB pair at 0x800C99B8. The even page maps 0xC0000000 to 0x80000000. The odd page is invalid. The write at 0x800C99CC restores the caller's EntryHi.

### func_800CEC50

At 0x800CEC50 PAL writes the argument to CP0 Compare. The C issues that write to the model. The test checks the register command, excluding when a timer interrupt will be raised.

### func_800CEC60

At 0x800CEC60 PAL reads CP0 Cause into the return register. The model accepts a synthetic Cause, independent of the timing of interrupts.

## Other Nintendo 64 projects

[Libreultra](https://github.com/n64decomp/libreultra) is a matching decompilation of the platform library. [Mario Kart 64's linker script](https://github.com/n64decomp/mk64/blob/master/mk64.ld#L109-L173) places the cache, timer, memory and exception routines in assembly objects. [Ocarina of Time's build rules](https://github.com/zeldaret/oot/blob/main/Makefile#L677-L692) select MIPS III for the exception handler. These are useful comparisons for project structure. The supplied PAL image determines the addresses, instructions and tables checked here.
