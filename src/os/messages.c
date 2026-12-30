#include "thread.h"

int func_800BE6E0(OSMesgQueue *mq, OSMesg *msg, int flags)
{
    register unsigned int mask = func_800C4BE0();
    register OSThread *thread;

    while (mq->validCount == 0) {
        if (flags == 0) {
            func_800C4C00(mask);
            return -1;
        }
        D_800E9AE0->state = THREAD_WAITING;
        func_800C52A0(&mq->mtqueue);
    }

    if (msg != 0) {
        *msg = mq->msg[mq->first];
    }
    mq->first = (mq->first + 1) % mq->msgCount;
    mq->validCount--;

    if (mq->fullqueue->next != 0) {
        thread = func_800C5378(&mq->fullqueue);
        func_800C1500(thread);
    }
    func_800C4C00(mask);
    return 0;
}
