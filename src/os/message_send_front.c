#include "processor.h"
#include "thread.h"

/* Put a message at the front of the queue. */
int messageSendFront(OSMesgQueue *mq, OSMesg msg, int flags)
{
    register unsigned int mask = interruptsDisable();
    register OSThread *thread;

    while (mq->validCount >= mq->msgCount) {
        if (flags == QUEUE_WAIT) {
            gRunningThread->state = THREAD_WAITING;
            threadSwitch(&mq->fullqueue);
        } else {
            interruptsRestore(mask);
            return -1;
        }
    }

    mq->first = (mq->first + mq->msgCount - 1) % mq->msgCount;
    mq->msg[mq->first] = msg;
    mq->validCount++;

    if (mq->mtqueue->next != 0) {
        thread = threadQueuePop(&mq->mtqueue);
        threadStart(thread);
    }
    interruptsRestore(mask);
    return 0;
}
