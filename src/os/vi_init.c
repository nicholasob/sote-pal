#include "memory.h"
#include "vi_modes.h"

#define VI_BLANK_LINE 10

#define VI_CLOCK_NTSC 48681812
#define VI_CLOCK_PAL 49656530

/* double-buffered video contexts: one displayed and one staged for the next retrace */
VideoContext gVideoContexts[2] = { { 0 }, { 0 } };
/* video context currently being scanned out to the display */
VideoContext *gVideoCurrentContext = &gVideoContexts[0];
/* video context staged to take effect on the next vertical retrace */
VideoContext *gVideoNextContext = &gVideoContexts[1];
int gVideoIsNtsc = 1;           /* 1 for NTSC, 0 for PAL. main_init.c sets 0 before the video manager starts. */
int gVideoClock = VI_CLOCK_NTSC;    /* video clock rate in Hz, also used to compute audio DAC dividers */
/* default low-resolution PAL video mode selected when gVideoIsNtsc is zero */
VideoMode gVideoPalMode = VI_LOW(VI_PAL_DEFAULT, 0x311E);

/* Resets video contexts, selects PAL or NTSC timing and initializes video hardware. */
void videoInit(void)
{
    memoryZero(gVideoContexts, sizeof(gVideoContexts));
    gVideoCurrentContext = &gVideoContexts[0];
    gVideoNextContext = &gVideoContexts[1];
    gVideoNextContext->retraceCount = 1;
    gVideoCurrentContext->retraceCount = 1;
    if (gVideoIsNtsc) {
        gVideoNextContext->mode = &gVideoNtscMode;
        gVideoClock = VI_CLOCK_NTSC;
    } else {
        gVideoNextContext->mode = &gVideoPalMode;
        gVideoClock = VI_CLOCK_PAL;
    }
    gVideoNextContext->state = STATE_BLACK;
    gVideoNextContext->control = gVideoNextContext->mode->control;
    while (VI_CURRENT_REG > VI_BLANK_LINE) {
    }
    VI_CONTROL_REG = 0;
    videoSwapContext();
}
