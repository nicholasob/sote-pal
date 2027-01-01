#ifndef SOTE_FRAME_TIME_H
#define SOTE_FRAME_TIME_H

#include "os/timer.h"

/* Frame times are in seconds. gTimeCounter holds raw ticks. */
extern unsigned long long gTimeCounter; /* counter at the last reading */
/* Some callers cap their own step. See menu.c for fades and bossTurnToTarget for aiming. */
extern double gFrameSeconds;            /* seconds since the last picture, or the fixed step */
extern double gTime;                    /* time of this frame */
extern double gPreviousTime;            /* the next frame is measured from here: gTime, with a fixed step that before */
extern int gFrameNumber;                /* frames since frameTimeStart */
extern double gLastTimeRead;            /* result of the last timeRead */

/* fixed duration of a frame, or not positive for the measured one (-1 at the start) */
extern double gFixedFrameTime;
extern int gResetFrameTime;             /* set to start the clock again with the next frame */
extern unsigned char gRandomSeeded;     /* the random numbers have a seed */

/* counterRead extends the 32-bit hardware count in software. */
extern unsigned int gCounterHigh;       /* upper half of the counter */
extern unsigned int gCounterLastLow;    /* lower half at the last reading */

#define CYCLES_TO_USEC(cycles) ((unsigned long long)(cycles) * 1000000 / gCounterRate)

double timeRead(void);
void frameTimeStart(void);
void frameTimeFix(double duration);
void frameTimeMeasure(void);
void debugPrintTag(int unused);

void debugTrap(void);
unsigned long long counterRead(void);
void counterResetHigh(void);
float signedPower(float x, int power, float scale, float limit);

#endif
