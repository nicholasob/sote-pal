#include "thread.h"

/* guess: the file name. func_800BE6E0 lies in a different part of the library. */

int func_800C4A90(OSMesgQueue *mq, OSMesg msg, int flags)
{
    register unsigned int mask = func_800C4BE0();
    register int index;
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

    index = (mq->first + mq->validCount) % mq->msgCount;
    mq->msg[index] = msg;
    mq->validCount++;

    if (mq->mtqueue->next != 0) {
        thread = func_800C5378(&mq->mtqueue);
        func_800C1500(thread);
    }
    func_800C4C00(mask);
    return 0;
}
