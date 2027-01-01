#include "controller.h"
#include "device.h"
#include "memory.h"
#include "processor.h"
#include "thread.h"
#include "timer.h"

#define PIF_CONTROL_ADDR 0x1FC007FC             /* physical address of the PIF control word */
#define PIF_BOOT_TERMINATE 8                    /* bit 3 tells PIF boot completed */

#define VECTOR_TLB_REFILL 0x80000000
#define VECTOR_XTLB_REFILL 0x80000080
#define VECTOR_CACHE_ERROR 0x80000100
#define VECTOR_GENERAL 0x80000180
#define VECTOR_FLUSH_SIZE 0x190                 /* covers all four 16-byte exception vectors */

#define CART_HEADER_CLOCK_OFFSET 4              /* word of the ROM header: if not 0, the clock for gCounterRate */
#define CART_CLOCK_RESERVED_MASK 0xF
#define WARM_RESET_BUFFER_SIZE 0x40

typedef struct {
    unsigned int inst1;
    unsigned int inst2;
    unsigned int inst3;
    unsigned int inst4;
} ExceptionVector;

extern int gWarmReset;                          /* guess: nonzero after a warm reset, zero on a cold boot */
extern unsigned char gWarmResetBuffer[WARM_RESET_BUFFER_SIZE]; /* guess: 64 bytes that outlast a warm reset */
unsigned long long gCounterRate = 62500000ULL;  /* processor cycle counter rate in Hz */
int gResetRequested = 0;        /* reset already requested */
int D_80195720;                 /* set to 1 by systemInit and never read */

/* Initializes processor state, exception vectors, caches, debug TLB entry and clock rate. */
void systemInit(void)
{
    unsigned int pifdata;
    unsigned int clock = 0;

    D_80195720 = 1;
    cpuSetStatus(cpuGetStatus() | CPU_STATUS_FPU_ENABLE);
    cpuSetFloatControl(FPU_DEFAULT_CONTROL);

    while (serialReadWordRaw(PIF_CONTROL_ADDR, &pifdata)) {
        ;
    }
    while (serialWriteWordRaw(PIF_CONTROL_ADDR, pifdata | PIF_BOOT_TERMINATE)) {
        ;
    }

    *(ExceptionVector *)VECTOR_TLB_REFILL = *(ExceptionVector *)exceptionHandler;
    *(ExceptionVector *)VECTOR_XTLB_REFILL = *(ExceptionVector *)exceptionHandler;
    *(ExceptionVector *)VECTOR_CACHE_ERROR = *(ExceptionVector *)exceptionHandler;
    *(ExceptionVector *)VECTOR_GENERAL = *(ExceptionVector *)exceptionHandler;

    cacheWriteBackData((void *)VECTOR_TLB_REFILL, VECTOR_FLUSH_SIZE);
    cacheInvalidateInstructions((void *)VECTOR_TLB_REFILL, VECTOR_FLUSH_SIZE);
    tlbMapDebugPage();

    cartReadWordRaw(CART_HEADER_CLOCK_OFFSET, &clock);
    clock &= ~CART_CLOCK_RESERVED_MASK;
    if (clock != 0) {
        gCounterRate = clock;
    }
    /* CP0 Count ticks at 3/4 of the base/cartridge clock (46.875 MHz at 62.5 MHz). */
    gCounterRate = (gCounterRate * 3) / 4;

    if (gWarmReset == 0) {
        memoryZero(gWarmResetBuffer, WARM_RESET_BUFFER_SIZE);
    }
}
