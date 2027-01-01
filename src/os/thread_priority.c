#include "thread.h"

/* guess: file name. PAL has padding between this function and videoGetCurrentContext. In front there is none, so it
 * could also end timer.c, but it shares nothing with the timers. */
/* Returns the priority of thread, or of the running thread when thread is null. */
int threadGetPriority(OSThread *thread)
{
    if (thread == 0) {
        thread = gRunningThread;
    }
    return thread->priority;
}
