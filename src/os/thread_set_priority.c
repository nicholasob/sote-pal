/* guess: file name. This function lies behind pi_manager.c, with padding in front. */
#include "processor.h"
#include "thread.h"

/* Changes a thread priority, reorders its queue and yields if a higher-priority thread is ready. */
void threadSetPriority(OSThread *thread, int priority)
{
    register unsigned int mask = interruptsDisable();

    if (thread == 0) {
        thread = gRunningThread;
    }
    if (thread->priority != priority) {
        thread->priority = priority;
        if (thread != gRunningThread && thread->state != THREAD_STOPPED) {
            threadQueueRemove(thread->queue, thread);
            threadQueueInsert(thread->queue, thread);
        }
        if (gRunningThread->priority < gRunQueue->priority) {
            gRunningThread->state = THREAD_RUNNABLE;
            threadSwitch(&gRunQueue);
        }
    }
    interruptsRestore(mask);
}
