#include "thread.h"

/* guess: file name. PAL has padding between this function and func_800CB100. In front there is none, so it
 * could also end time.c, but it shares nothing with the timers. */
int func_800CB0E0(OSThread *thread)
{
    if (thread == 0) {
        thread = D_800E9AE0;
    }
    return thread->priority;
}
