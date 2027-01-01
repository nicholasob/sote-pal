/* guess: file name. PAL has padding between this function and thread.c. */
#include "processor.h"
#include "thread.h"

/* Makes a thread ready to run. A ready thread with a higher priority than the running one takes over. */
void threadStart(OSThread *thread)
{
    register unsigned int mask = interruptsDisable();

    switch (thread->state) {
    case THREAD_WAITING:
        thread->state = THREAD_RUNNABLE;
        threadQueueInsert(&gRunQueue, thread);
        break;
    case THREAD_STOPPED:
        if (thread->queue == 0 || thread->queue == &gRunQueue) {
            thread->state = THREAD_RUNNABLE;
            threadQueueInsert(&gRunQueue, thread);
        } else {
            /* The first waiter on the old queue may be a different thread. */
            thread->state = THREAD_WAITING;
            threadQueueInsert(thread->queue, thread);
            threadQueueInsert(&gRunQueue, threadQueuePop(thread->queue));
        }
        break;
    }

    if (gRunningThread == 0) {
        threadDispatch();
    } else if (gRunningThread->priority < gRunQueue->priority) {
        gRunningThread->state = THREAD_RUNNABLE;
        threadSwitch(&gRunQueue);
    }
    interruptsRestore(mask);
}
