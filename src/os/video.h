#ifndef SOTE_OS_VIDEO_H
#define SOTE_OS_VIDEO_H

#include "queue.h"

/* guess: register values of a video mode, with one set per field. */
typedef struct {
    unsigned int origin;
    unsigned int yScale;
    unsigned int vStart;
    unsigned int vBurst;
    unsigned int interruptLine;
} VideoField;

typedef struct {
    unsigned char type;
    unsigned int control;
    unsigned int width;
    unsigned int burst;
    unsigned int vSync;
    unsigned int hSync;
    unsigned int leap;
    unsigned int hStart;
    unsigned int xScale;
    unsigned int currentLine;
    VideoField fields[2];
} VideoMode;

typedef struct {
    float factor;
    unsigned short offset;
    unsigned int scale;
} VideoScale;

/* guess: the complete VI state, 0x30 bytes, from videoInit and videoSwapContext. */
typedef struct {
    unsigned short state;
    unsigned short retraceCount;
    void *buffer;
    VideoMode *mode;
    unsigned int control;
    OSMesgQueue *queue;
    OSMesg message;
    VideoScale x;
    VideoScale y;
} VideoContext;

enum { VI_PAL_FIRST = 14, VI_MODE_COUNT = 28, VI_NTSC_DEFAULT = 2, VI_PAL_DEFAULT = VI_PAL_FIRST + 2 };

/* Bits of VideoContext.state. */
#define STATE_X_SCALE 0x02
#define STATE_Y_SCALE 0x04
#define STATE_CONTROL_CHANGED 0x08
#define STATE_SWAP_BUFFER 0x10          /* new framebuffer staged by videoSetNextBuffer */
#define STATE_BLACK 0x20                /* blank display by zeroing hStart */
#define STATE_REPEAT_LINE 0x40
#define STATE_REPEAT_LINE_OFFSET 0x80

extern int gVideoIsNtsc;        /* nonzero selects NTSC, zero selects PAL */
extern int gVideoClock;         /* video clock in Hz */
extern VideoMode gVideoPalMode;
extern VideoMode gVideoModes[VI_MODE_COUNT];
extern VideoMode gVideoNtscMode;

extern VideoContext *gVideoNextContext; /* video context staged for the next retrace */
extern VideoContext *gVideoCurrentContext; /* video context currently on display */

/* Requests for videoSetFeatures come in pairs that switch a feature on or off. */
#define FEATURE_GAMMA_ON 0x01
#define FEATURE_GAMMA_OFF 0x02
#define FEATURE_GAMMA_DITHER_ON 0x04
#define FEATURE_GAMMA_DITHER_OFF 0x08
#define FEATURE_DIVOT_ON 0x10
#define FEATURE_DIVOT_OFF 0x20
#define FEATURE_DITHER_FILTER_ON 0x40
#define FEATURE_DITHER_FILTER_OFF 0x80

void videoInit(void);
void videoManagerStart(int priority);
void videoSetBlack(unsigned char black);
void videoSetNextBuffer(void *buffer);
void videoSetEvent(OSMesgQueue *queue, OSMesg message, int retraceCount);
void videoSetFeatures(unsigned int features);
void *videoGetNextBuffer(void);
void *videoGetCurrentBuffer(void);
VideoContext *videoGetCurrentContext(void);

extern void videoSwapContext(void);

#endif
