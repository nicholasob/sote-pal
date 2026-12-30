#include "thread.h"

/* Put a message at the front of the queue. */
int func_800C4910(OSMesgQueue *mq, OSMesg msg, int flags)
{
    register unsigned int mask = func_800C4BE0();
    register OSThread *thread;

    while (mq->validCount >= mq->msgCount) {
        if (flags == 1) {
            D_800E9AE0->state = THREAD_WAITING;
            func_800C52A0(&mq->fullqueue);
        } else {
            func_800C4C00(mask);
            return -1;
        }
    }

    mq->first = (mq->first + mq->msgCount - 1) % mq->msgCount;
    mq->msg[mq->first] = msg;
    mq->validCount++;

    if (mq->mtqueue->next != 0) {
        thread = func_800C5378(&mq->mtqueue);
        func_800C1500(thread);
    }
    func_800C4C00(mask);
    return 0;
}
