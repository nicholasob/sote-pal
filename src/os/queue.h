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

extern EventState gEvents[16];

/* flags of messageSend, messageSendFront and messageReceive: whether to wait for room, or for a message. */
#define QUEUE_NO_WAIT 0
#define QUEUE_WAIT 1

/* System event indices registered in gEvents and posted by exceptionHandler. */
#define EVENT_SOFT0 0
#define EVENT_SOFT1 1
#define EVENT_CART 2
#define EVENT_COUNTER 3
#define EVENT_SP_TASK 4
#define EVENT_SI 5
#define EVENT_AI 6
#define EVENT_VI 7
#define EVENT_PI 8
#define EVENT_DP 9
#define EVENT_BREAKPOINT 10
#define EVENT_SP_OTHER 11
#define EVENT_FAULT 12
#define EVENT_RESET 14
#define EVENT_DEBUG_WRITE 15

/* guess: the shared end marker stores only the first two thread fields.
 * Empty queues and both initial thread lists point here. */
typedef struct {
    OSThread *next;
    int priority;
} ThreadTail;

extern ThreadTail gThreadQueueSentinel;

void messageQueueInit(OSMesgQueue *mq, OSMesg *msg, int msgCount);
int messageSend(OSMesgQueue *mq, OSMesg msg, int flags);
int messageSendFront(OSMesgQueue *mq, OSMesg msg, int flags);
int messageReceive(OSMesgQueue *mq, OSMesg *msg, int flags);
void eventSetMessage(int event, OSMesgQueue *queue, OSMesg msg);
void eventPost(unsigned int offset);

#endif
