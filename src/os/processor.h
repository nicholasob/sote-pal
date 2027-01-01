#ifndef SOTE_OS_PROCESSOR_H
#define SOTE_OS_PROCESSOR_H

/* Bits of the CP0 Status register. */
#define CPU_STATUS_INTR_ENABLE 0x00000001
#define CPU_STATUS_EXCEPTION_LEVEL 0x00000002
#define CPU_STATUS_FPU_ENABLE 0x20000000
#define CPU_STATUS_INITIAL 0x0000FF03       /* all CPU interrupt lines, EXL and IE enabled */

/* Combined CPU + RCP interrupt mask layout used by threadCreate and interruptsSetMask. */
#define CPU_INTR_MASK_ALL 0x003FFF01        /* all CPU lines, IE and all 6 RCP interrupt sources */
#define CPU_INTR_MASK_NONE 0x00000001       /* no line and no source. Only IE stays */
#define CPU_INTR_RCP_MASK 0x003F0000        /* bits 16..21 hold the 6 RCP interrupt enables */
#define CPU_INTR_RCP_SHIFT 16
#define CPU_INTR_RCP_BITS 0x3F

/* Bits of the floating-point control/status register (FPCSR). */
#define FPU_ENABLE_INVALID 0x00000800
#define FPU_FLUSH_SUBNORMAL 0x01000000
#define FPU_DEFAULT_CONTROL (FPU_FLUSH_SUBNORMAL | FPU_ENABLE_INVALID)

/* Interrupt and clock registers. */
unsigned int cpuGetCount(void);
unsigned int interruptsDisable(void);
void interruptsRestore(unsigned int mask);
int interruptsSetMask(int mask);
void cpuSetStatus(unsigned int status);
unsigned int cpuGetStatus(void);
unsigned int cpuSetFloatControl(unsigned int control);
void cpuSetCompare(unsigned int compare);
unsigned int cpuGetCause(void);

/* Translation buffer. */
unsigned int tlbTranslate(void *address);
void tlbMapDebugPage(void);

/* Data and instruction caches. */
void cacheInvalidateData(void *address, int size);
void cacheWriteBackAllData(void);
void cacheWriteBackData(void *address, int size);
void cacheInvalidateInstructions(void *address, int size);

#endif
