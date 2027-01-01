#include "queue.h"

/* Initializes a message queue with its backing buffer and capacity. */
void messageQueueInit(OSMesgQueue *mq, OSMesg *msg, int msgCount)
{
    mq->mtqueue = (OSThread *)&gThreadQueueSentinel;
    mq->fullqueue = (OSThread *)&gThreadQueueSentinel;
    mq->validCount = 0;
    mq->first = 0;
    mq->msgCount = msgCount;
    mq->msg = msg;
}
