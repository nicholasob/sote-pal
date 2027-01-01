#ifndef SOTE_MAIN_INIT_H
#define SOTE_MAIN_INIT_H

#include "os/queue.h"

/* Values of gMainLoopState (shared by main_init.c and resource_load.c). */
#define MAIN_LOOP_RUNS 0
#define MAIN_LOOP_ENDS 1            /* fade the sound out and halt. Never happens: on a reset mainStopOnReset waits */
#define MAIN_LOOP_LOADS 2           /* level load requested via gRequestedLevel */

/* PAL video timing applied at startup and after each level load. */
#define PAL_Y_SCALE 0x35C           /* vertical scale, about 0.84 in 2.10 fixed point */
#define PAL_V_START 0x2F0260        /* active vertical start/end half-lines (47..608) */

extern OSMesgQueue gCartridgeQueue; /* a finished cartridge transfer */
extern OSMesgQueue gRetraceQueue;   /* retrace */
extern OSMesgQueue gResetQueue;     /* reset button */
extern short gTexturesPacked;       /* nonzero when the texture archive is compressed */
extern int gCartridgePacked;        /* nonzero on packed multi-level cartridges */
extern unsigned char gMainLoopState;/* MAIN_LOOP_* */
extern short gRequestedLevel;       /* directory index of the pending level load, or -1 */
extern short gForcedDifficulty;
extern short gHoldMainThread;   /* startup hold flag */
extern short D_800D5B6C;

/* main_init.c */
void mainStart(void);
void mainIdleRun(void *arg);
void audioKeepRunning(void);
void mainRun(void *arg);

/* Cartridge I/O and main queues in resource_load.c */
void cartridgeRead(unsigned int devAddr, void *dramAddr, unsigned int size);
void cartridgeReadWords(unsigned int devAddr, void *out, int size);

void resourceInit(void);
int mainStopOnReset(void);

#endif
