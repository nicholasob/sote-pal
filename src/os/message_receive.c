#include "processor.h"
#include "thread.h"

/* Receives the next message from mq, optionally waiting until one arrives. */
int messageReceive(OSMesgQueue *mq, OSMesg *msg, int flags)
{
    register unsigned int mask = interruptsDisable();
    register OSThread *thread;

    while (mq->validCount == 0) {
        if (flags == QUEUE_NO_WAIT) {
            interruptsRestore(mask);
            return -1;
        }
        gRunningThread->state = THREAD_WAITING;
        threadSwitch(&mq->mtqueue);
    }

    if (msg != 0) {
        *msg = mq->msg[mq->first];
    }
    mq->first = (mq->first + 1) % mq->msgCount;
    mq->validCount--;

    if (mq->fullqueue->next != 0) {
        thread = threadQueuePop(&mq->fullqueue);
        threadStart(thread);
    }
    interruptsRestore(mask);
    return 0;
}
