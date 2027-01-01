#include "processor.h"
#include "thread.h"

/* guess: the file name. messageReceive lies in a different part of the library. */

/* Appends a message to mq, optionally waiting for space and waking a waiting receiver. */
int messageSend(OSMesgQueue *mq, OSMesg msg, int flags)
{
    register unsigned int mask = interruptsDisable();
    register int index;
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

    index = (mq->first + mq->validCount) % mq->msgCount;
    mq->msg[index] = msg;
    mq->validCount++;

    if (mq->mtqueue->next != 0) {
        thread = threadQueuePop(&mq->mtqueue);
        threadStart(thread);
    }
    interruptsRestore(mask);
    return 0;
}
