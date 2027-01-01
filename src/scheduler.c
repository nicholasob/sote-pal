#include "frame_time.h"
#include "render.h"
#include "scheduler.h"
#include "sound_driver.h"
#include "os/device.h"
#include "os/processor.h"

/*
 * Shares the graphics hardware between pictures and sound. Sound goes first: a running graphics task yields to it
 * and goes on afterwards.
 */

typedef unsigned long long OSTime;

/* Messages posted to gSchedulerQueue by the registered SP and DP events. */
#define MESG_SP_DONE 1
#define MESG_DP_DONE 2
#define MESG_4 4            /* handled like MESG_SP_DONE, no sender found */

#define SCHEDULER_QUEUE_SIZE 20

/* Microseconds between audio frames (~48.8 ms), and the retry wait when the FIFO is full (~24.4 ms). */
#define FRAME_TIME 0xBEB6
#define RETRY_TIME 0x5F5B

int gGraphicsDone = 1;              /* the graphics task has finished */
int gGraphicsRunning = 0;           /* a graphics task is currently running on the SP */
int gYieldRequested = 0;            /* a yield of the graphics task was requested */
int gGraphicsYielded = 0;           /* the graphics task yielded and must be resumed after audio */
int gAudioOwnsSignalProcessor = 0;  /* an audio task owns the signal processor */
int gAudioDone = 0;                 /* the audio task has finished */
int gYieldAnswered = 0;             /* the graphics yield request was answered */
int gSignalProcessorClaimed = 1;    /* blocks another claim until signalProcessorRelease */
int gDisplayProcessorClaimed = 1;   /* blocks another claim until displayProcessorRelease */
int D_800D3EA4 = 0;                 /* cleared at the end of schedulerRunAudio, no reads found */
int D_800D3EA8 = 0;                 /* cleared in displayProcessorClaim; never read in PAL */
OSTime gSchedulerTime = 0;          /* time now in microseconds */
OSTime gSchedulerPreviousTime = 0;  /* time at the previous call */
OSTime gAudioNextTime = 0;          /* audio deadline in microseconds */
OSMesgQueue gSchedulerQueue;        /* event queue receiving signal and display processor completion messages */
OSMesg gSchedulerMessages[SCHEDULER_QUEUE_SIZE]; /* backing message slots for the scheduler event queue */

/* guess: a trace hook, left empty. The callers pass a place number and zero. */
void tracePlace(int place, int value)
{
}

/* Wait until the signal processor is free and claim it. */
void signalProcessorClaim(void)
{
    tracePlace(61, 0);
    while (gSignalProcessorClaimed != 0) {
        schedulerPoll();
        audioRunWhenDue();
    }
    tracePlace(62, 0);
    gSignalProcessorClaimed = 1;
}

void signalProcessorRelease(void)
{
    gSignalProcessorClaimed = 0;
}

/* Wait until the display processor is free and claim it. */
void displayProcessorClaim(void)
{
    tracePlace(63, 0);
    while (gDisplayProcessorClaimed != 0) {
        schedulerPoll();
        audioRunWhenDue();
    }
    D_800D3EA8 = 0;
    tracePlace(64, 0);
    gDisplayProcessorClaimed = 1;
}

void displayProcessorRelease(void)
{
    gDisplayProcessorClaimed = 0;
}

/* Reads the clock and makes the next piece of sound once its time has come, one per call. */
void audioRunWhenDue(void)
{
    gSchedulerPreviousTime = gSchedulerTime;
    gSchedulerTime = CYCLES_TO_USEC(counterRead());
    if (gSchedulerTime < gSchedulerPreviousTime) {
        gSchedulerTime = gSchedulerPreviousTime;
    }
    if (gAudioNextTime == 0) {
        gAudioNextTime = gSchedulerTime + FRAME_TIME;
    }
    if (gAudioNextTime < gSchedulerTime) {
        if (audioGetStatus() & AUDIO_STATUS_FULL) {
            gAudioNextTime += RETRY_TIME;
        } else {
            audioRunFrame();
            gAudioNextTime += FRAME_TIME;
        }
    }
}

/* Handle every message that is waiting. */
void schedulerPoll(void)
{
    OSMesg msg;
    int result;

    result = messageReceive(&gSchedulerQueue, &msg, QUEUE_NO_WAIT);
    if (result == -1) {
        return;
    }
    do {
        switch ((int)msg) {
        case MESG_SP_DONE:
        case MESG_4:
            tracePlace(5, 0);
            if (gAudioOwnsSignalProcessor != 0) {
                gAudioDone = 1;
                tracePlace(100, 0);
            } else if (gYieldRequested != 0) {
                gYieldRequested = 0;
                if (coprocessorTaskDidYield(gGraphicsTask) == TASK_YIELDED) {
                    gGraphicsYielded = 1;
                    gGraphicsRunning = 0;
                    tracePlace(200, 0);
                } else {
                    tracePlace(300, 0);
                }
                gYieldAnswered = 1;
            } else if (gGraphicsRunning != 0) {
                gGraphicsDone = 1;
                gGraphicsRunning = 0;
                signalProcessorRelease();
                tracePlace(400, 0);
            } else {
                tracePlace(500, 0);
            }
            break;
        case MESG_DP_DONE:
            displayProcessorRelease();
            tracePlace(2000, 0);
            break;
        }
        result = messageReceive(&gSchedulerQueue, &msg, QUEUE_NO_WAIT);
        if (result == -1) {
            return;
        }
    } while (1);
}

/* Initializes the scheduler clock, event queue and signal and display completion events. */
void schedulerInit(void)
{
    gSchedulerTime = CYCLES_TO_USEC(counterRead());
    messageQueueInit(&gSchedulerQueue, gSchedulerMessages, SCHEDULER_QUEUE_SIZE);
    eventSetMessage(EVENT_SP_TASK, &gSchedulerQueue, (OSMesg)MESG_SP_DONE);
    eventSetMessage(EVENT_DP, &gSchedulerQueue, (OSMesg)MESG_DP_DONE);
}

/* Start the graphics task, or resume it. */
void schedulerStartGraphics(void)
{
    while (gAudioOwnsSignalProcessor != 0) {
        audioRunWhenDue();
        schedulerPoll();
    }
    gGraphicsDone = 0;
    gGraphicsRunning = 1;
    cacheWriteBackAllData();
    coprocessorTaskLoad(gGraphicsTask);
    coprocessorTaskStart(gGraphicsTask);
    tracePlace(1, 0);
}

/* Run an audio task to its end. */
void schedulerRunAudio(SpTask *task)
{
    coprocessorTaskLoad(task);
    coprocessorTaskStart(task);
    tracePlace(35, 0);
    while (gAudioDone == 0) {
        schedulerPoll();
    }
    D_800D3EA4 = 0;
}

/* Make the graphics task yield before an audio task. */
void schedulerBeginAudio(void)
{
    tracePlace(32, 0);
    gAudioDone = 0;
    if (gGraphicsRunning != 0) {
        tracePlace(33, 0);
        coprocessorTaskYield();
        gYieldRequested = 1;
        gYieldAnswered = 0;
        while (gYieldAnswered == 0) {
            schedulerPoll();
        }
        gYieldAnswered = 0;
        tracePlace(34, 0);
    }
    gAudioOwnsSignalProcessor = 1;
}

/* Resume a yielded task or release the SP if graphics finished while the yield was pending. */
void schedulerEndAudio(void)
{
    gAudioOwnsSignalProcessor = 0;
    if (gGraphicsYielded != 0) {
        gGraphicsYielded = 0;
        tracePlace(4441, 0);
        schedulerStartGraphics();
    } else {
        tracePlace(4442, 0);
        if (gGraphicsDone == 0) {
            tracePlace(4443, 0);
            gGraphicsDone = 1;
            gGraphicsRunning = 0;
            signalProcessorRelease();
        }
    }
}
