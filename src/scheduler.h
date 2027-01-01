#ifndef SOTE_SCHEDULER_H
#define SOTE_SCHEDULER_H

#include "os/task.h"

extern SpTask *gGraphicsTask;
/* Scheduler timestamps and deadlines are in microseconds. */
extern unsigned long long gSchedulerTime;
extern unsigned long long gSchedulerPreviousTime;
extern unsigned long long gAudioNextTime;

void tracePlace(int place, int value);
void signalProcessorClaim(void);
void signalProcessorRelease(void);
void displayProcessorClaim(void);
void displayProcessorRelease(void);
void audioRunWhenDue(void);
void schedulerPoll(void);
void schedulerInit(void);
void schedulerStartGraphics(void);
void schedulerRunAudio(SpTask *task);
void schedulerBeginAudio(void);
void schedulerEndAudio(void);

#endif
