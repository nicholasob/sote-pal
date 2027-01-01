#include "device.h"
#include "processor.h"
#include "thread.h"
#include "timer.h"
#include "video.h"

#define VIDEO_STACK_SIZE 0x1000
#define VIDEO_EVENT_QUEUE_SIZE 5

DeviceManager gVideoManager = {0, 0, 0, 0, 0, 0};   /* state of the video and timer manager thread */
OSThread gVideoThread;
unsigned char gVideoStack[VIDEO_STACK_SIZE];
/* message queue receiving vertical retrace and timer counter interrupts */
OSMesgQueue gVideoEventQueue;
OSMesg gVideoEventMessages[VIDEO_EVENT_QUEUE_SIZE];
/* static retrace message posted on each vertical retrace interrupt */
OSIoMesg gVideoRetraceEvent;
/* static counter message posted on each processor timer compare interrupt */
OSIoMesg gVideoCounterEvent;
unsigned short gVideoRetraceCountdown;  /* remaining vertical retraces until the registered retrace message is sent */

void videoManagerRun(void *arg);

/* Initializes timers, video hardware and events, and starts the video manager thread. */
void videoManagerStart(int priority)
{
    unsigned int mask;
    int savedPriority;
    int currentPriority;

    if (gVideoManager.active) {
        return;
    }

    timerInit();
    messageQueueInit(&gVideoEventQueue, gVideoEventMessages, VIDEO_EVENT_QUEUE_SIZE);
    gVideoRetraceEvent.type = VI_RETRACE;
    gVideoRetraceEvent.priority = REQUEST_PRIORITY_NORMAL;
    gVideoRetraceEvent.returnQueue = 0;
    gVideoCounterEvent.type = COUNTER_EVENT;
    gVideoCounterEvent.priority = REQUEST_PRIORITY_NORMAL;
    gVideoCounterEvent.returnQueue = 0;
    eventSetMessage(EVENT_VI, &gVideoEventQueue, &gVideoRetraceEvent);
    eventSetMessage(EVENT_COUNTER, &gVideoEventQueue, &gVideoCounterEvent);

    savedPriority = -1;
    currentPriority = threadGetPriority(0);
    if (currentPriority < priority) {
        savedPriority = currentPriority;
        threadSetPriority(0, priority);
    }

    mask = interruptsDisable();
    gVideoManager.active = 1;
    gVideoManager.thread = &gVideoThread;
    gVideoManager.commandQueue = &gVideoEventQueue;
    gVideoManager.eventQueue = &gVideoEventQueue;
    gVideoManager.accessQueue = 0;
    gVideoManager.startDma = 0;
    threadCreate(&gVideoThread, 0, videoManagerRun, &gVideoManager,
                 gVideoStack + sizeof(gVideoStack), priority);
    videoInit();
    threadStart(&gVideoThread);
    interruptsRestore(mask);

    if (savedPriority != -1) {
        threadSetPriority(0, savedPriority);
    }
}

/* Video manager thread loop handling vertical retrace swaps, time updates and timers. */
void videoManagerRun(void *arg)
{
    VideoContext *context;
    DeviceManager *manager;
    OSMesg msg = 0;
    /* The original tests this flag but only ever stores zero to it. */
    int resetTime = 0;
    unsigned int count;

    context = videoGetCurrentContext();
    gVideoRetraceCountdown = context->retraceCount;
    if (gVideoRetraceCountdown == 0) {
        gVideoRetraceCountdown = 1;
    }
    manager = arg;

    for (;;) {
        messageReceive(manager->eventQueue, &msg, QUEUE_WAIT);
        switch (((OSIoMesg *)msg)->type) {
        case VI_RETRACE:
            videoSwapContext();
            if (--gVideoRetraceCountdown == 0) {
                context = videoGetCurrentContext();
                if (context->queue != 0) {
                    messageSend(context->queue, context->message, QUEUE_NO_WAIT);
                }
                gVideoRetraceCountdown = context->retraceCount;
            }
            gRetraceCount++;
            if (resetTime) {
                count = cpuGetCount();
                gTimerBaseTime = count;
                resetTime = 0;
            }
            count = gTimerBaseCount;
            gTimerBaseCount = cpuGetCount();
            count = gTimerBaseCount - count;
            gTimerBaseTime = count + gTimerBaseTime;
            break;
        case COUNTER_EVENT:
            timerUpdate();
            break;
        }
    }
}
