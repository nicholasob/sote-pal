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

/* guess: the complete VI state, 0x30 bytes, from func_800C12A0 and func_800CA980. */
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

extern int D_800E9168;          /* guess: nonzero selects the NTSC clock */
extern int D_800E916C;          /* video clock in Hz */
extern VideoMode D_800E9170;
extern VideoMode D_800E9210[VI_MODE_COUNT];
extern VideoMode D_800E9E40;

extern VideoContext *D_800E9164; /* guess: state for the next retrace */
extern VideoContext *D_800E9160; /* guess: state on display */

/* guess: requests come in pairs that switch a feature on or off. */
#define FEATURE_GAMMA_ON 0x01
#define FEATURE_GAMMA_OFF 0x02
#define FEATURE_GAMMA_DITHER_ON 0x04
#define FEATURE_GAMMA_DITHER_OFF 0x08
#define FEATURE_DIVOT_ON 0x10
#define FEATURE_DIVOT_OFF 0x20
#define FEATURE_DITHER_FILTER_ON 0x40
#define FEATURE_DITHER_FILTER_OFF 0x80

void func_800C19B0(unsigned char black);
void func_800C1FC0(void *buffer);
void func_800C3140(unsigned int features);
void *func_800C3520(void);
void *func_800C3560(void);

#endif
