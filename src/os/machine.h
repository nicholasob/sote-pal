#ifndef SOTE_OS_MACHINE_H
#define SOTE_OS_MACHINE_H

/*
 * Processor operations used by the C models of hand-written routines.
 * These are emulator interfaces, with no addresses in the PAL program.
 * The exact build uses MIPS assembly for routines that need these operations.
 */
enum ControlRegister {
    C0_INDEX = 0,
    C0_ENTRYLO0 = 2,
    C0_ENTRYLO1 = 3,
    C0_PAGEMASK = 5,
    C0_BADVADDR = 8,
    C0_COUNT = 9,
    C0_ENTRYHI = 10,
    C0_COMPARE = 11,
    C0_STATUS = 12,
    C0_CAUSE = 13,
    C0_EPC = 14,
    FPU_CONTROL = 31
};

enum CacheOperation {
    I_INDEX_INVALIDATE = 0,
    D_INDEX_WRITEBACK_INVALIDATE = 1,
    I_INVALIDATE = 0x10,
    D_INVALIDATE = 0x11,
    D_WRITEBACK_INVALIDATE = 0x15,
    D_WRITEBACK = 0x19
};

unsigned int cpuRead(enum ControlRegister reg);
void cpuWrite(enum ControlRegister reg, unsigned int value);
void cpuCache(enum CacheOperation op, unsigned int address);
void cpuTlbProbe(void);
void cpuTlbRead(void);
void cpuTlbWriteIndexed(void);

/* The model exposes the interrupted registers in the layout used by
 * the thread record. The scheduler itself has a separate C call stack. */
struct OSThread_s *cpuRegisters(void);
void cpuExceptionReturn(void);
void cpuOverflow(void);

#define MI_INTR_MASK_REG (*(volatile unsigned int *)0xA430000C)

/* 64 clear/set command words for MI_INTR_MASK_REG (defined in processor.c). */
extern const unsigned short gInterruptMaskCommands[64];

#endif
