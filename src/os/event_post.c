#include "thread.h"

/* guess: PAL kept this code inside the exception handler's object.
 * The C model is separate here so registration can link at its PAL address.
 * Called inside the exception handler. The argument is a byte offset
 * into the event table. Full queues drop the event without waiting.
 * The counts are read once and the new count comes from the first read. */
void func_800C51B8(unsigned int offset)
{
    register EventState *entry = (EventState *)((char *)D_80195730 + offset);
    register OSMesgQueue *mq = entry->queue;
    register int validCount;
    register int msgCount;
    register int index;
    register OSThread **waiting;
    register OSThread *thread;

    if (mq == 0) {
        return;
    }

    validCount = mq->validCount;
    msgCount = mq->msgCount;
    if (validCount < msgCount) {
        index = (mq->first + validCount) % msgCount;
        mq->msg[index] = entry->message;
        mq->validCount = validCount + 1;

        /* PAL reads this list after it stores the count. IDO moves the load
         * ahead of the store if both go through mq. */
        waiting = &mq->mtqueue;
        if ((*waiting)->next) {
            thread = func_800C5378(waiting);
            func_800C5330(&D_800E9AD8, thread);
        }
    }
}
