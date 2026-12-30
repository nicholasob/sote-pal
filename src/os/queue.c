#include "queue.h"

void func_800BE940(OSMesgQueue *mq, OSMesg *msg, int msgCount)
{
    mq->mtqueue = (OSThread *)&D_800E9AD0;
    mq->fullqueue = (OSThread *)&D_800E9AD0;
    mq->validCount = 0;
    mq->first = 0;
    mq->msgCount = msgCount;
    mq->msg = msg;
}
