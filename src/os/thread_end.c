#include "processor.h"
#include "thread.h"

/* guess: unit boundary at the end of the debug I/O code. */
/* Remove a thread. Zero stands for the running one. */
void threadEnd(OSThread *thread)
{
    register unsigned int mask = interruptsDisable();
    register OSThread *previous;
    register OSThread *current;

    if (thread == 0) {
        thread = gRunningThread;
    } else if (thread->state != THREAD_STOPPED) {
        threadQueueRemove(thread->queue, thread);
    }

    if (gActiveThreads == thread) {
        gActiveThreads = gActiveThreads->activeNext;
    } else {
        previous = gActiveThreads;
        current = previous->activeNext;
        while (current != 0) {
            if (current == thread) {
                previous->activeNext = thread->activeNext;
                break;
            }
            previous = current;
            current = previous->activeNext;
        }
    }

    if (thread == gRunningThread) {
        threadDispatch();
    }
    interruptsRestore(mask);
}
