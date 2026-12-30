#ifndef SOTE_OS_QUEUE_H
#define SOTE_OS_QUEUE_H

/* guess: OS message and thread types reconstructed from the queue users. */
typedef struct OSThread_s OSThread;
typedef void *OSMesg;

typedef struct {
    OSThread *mtqueue;
    OSThread *fullqueue;
    int validCount;
    int first;
    int msgCount;
    OSMesg *msg;
} OSMesgQueue;

typedef struct {
    OSMesgQueue *queue;
    OSMesg message;
} EventState;

extern EventState D_80195730[16];

/* guess: the shared end marker stores only the first two thread fields.
 * Empty queues and both initial thread lists point here. */
typedef struct {
    OSThread *next;
    int priority;
} ThreadTail;

extern ThreadTail D_800E9AD0;

void func_800BE940(OSMesgQueue *mq, OSMesg *msg, int msgCount);
int func_800C4A90(OSMesgQueue *mq, OSMesg msg, int flags);
int func_800BE6E0(OSMesgQueue *mq, OSMesg *msg, int flags);
void func_800C0950(int event, OSMesgQueue *queue, OSMesg msg);
void func_800C51B8(unsigned int offset);

#endif
