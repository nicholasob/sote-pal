#ifndef SOTE_OS_TIMER_H
#define SOTE_OS_TIMER_H

#include "queue.h"

/* guess: timer layout. The list is circular and its values are relative to
 * the preceding entry. */
typedef struct OSTimer_s {
    struct OSTimer_s *next;
    struct OSTimer_s *prev;
    unsigned long long interval;
    unsigned long long value;
    OSMesgQueue *queue;
    OSMesg message;
} OSTimer;

extern unsigned long long gCounterRate; /* counter rate in Hz */
#define USEC_TO_CYCLES(usec) ((unsigned long long)(usec) * gCounterRate / 1000000ULL)

extern OSTimer *gTimerList; /* head of the circular active timer list */
int timerStart(OSTimer *timer, unsigned long long value, unsigned long long interval,
               OSMesgQueue *queue, OSMesg message);
void timerInit(void);
void timerUpdate(void);
void timerArm(unsigned long long delay);
unsigned long long timerInsert(OSTimer *timer);
unsigned long long timerGetTime(void);
void systemInit(void);

extern unsigned long long gTimerBaseTime;
extern unsigned int gTimerBaseCount;
extern int gResetRequested;            /* reset already requested */
extern unsigned int gRetraceCount;

#endif
