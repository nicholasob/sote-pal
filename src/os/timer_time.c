#include "processor.h"
#include "timer.h"

/* guess: file name. PAL has padding on both sides, so this function is a unit of its own. */

/* Returns the 64-bit monotonic time in processor counter cycles. */
unsigned long long timerGetTime(void)
{
    unsigned int count;
    unsigned int elapsed;
    unsigned long long base;
    register unsigned int mask = interruptsDisable();

    count = cpuGetCount();
    elapsed = count - gTimerBaseCount;
    base = gTimerBaseTime;
    interruptsRestore(mask);
    return base + elapsed;
}
