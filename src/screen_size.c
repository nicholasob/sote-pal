#include "render.h"
#include "screen.h"
#include "viewport.h"
#include "os/video.h"

/*
 * The size of the picture on the screen.
 *
 * guess: the size and VI functions share one file.
 */

#define BLACK 0x00010001            /* two opaque black RGBA5551 pixels */
#define PAL_Y_SCALE_DEFAULT 0x400   /* 1.0 in 2.10 fixed point (unstretched PAL vertical scale) */
#define PAL_VSTART_DEFAULT 0x5F0239 /* vStart of both fields in the default low PAL mode */
#define SCREEN_CLOCK_OVERRIDE 0x2E6025C /* 48628316 Hz, distinct from the PAL clock in videoInit */

/* Each pair starts at the same resolution. screenApplySize changes the selected entry.
 * screenRequestSize refuses more pixels than gMostPixels, also the 640 by 300 that sequence.c asks for. */
short gScreenMode = 0;
ScreenMode gScreenModes[SCREEN_MODE_COUNT] = {
    { 320, 240, 16, 1, 1 },
    { 320, 240, 16, 1, 1 },
    { 640, 480, 16, 1, 4 },
    { 640, 480, 16, 1, 4 },
};
int gAntialiasing = 1;          /* nonzero enables antialiasing in material render modes */
/* two preset width and height pairs selectable in the debug resolution menu */
short gScreenSizePresets[4] = { 320, 240, 320, 240 };
int gMostPixels = 320 * 240;
int gScreenRequestedWidth = 320;    /* screen width requested by screenRequestSize */
int gScreenRequestedHeight = 240;   /* screen height requested by screenRequestSize */
/* guess: a second pair of dimensions precedes the call flag of
 * screenApplySize. No use distinguishes the two words from a pair. */
int D_800D5C14 = 320;
int D_800D5C18 = 240;

/*
 * Clears the pictures while the screen is black. Returns 1 after a change of the size, which never happens:
 * the first test also takes the 2 for which the second one waits.
 */
int screenClearWhileBlack(void)
{
    unsigned int address;

    if (gScreenBlackFrames > 0) {
        for (address = MEMORY_END
                 - (gScreenModes[gScreenMode].depth >> 3)
                   * gScreenRequestedWidth * PICTURE_COUNT * gScreenRequestedHeight;
             address < MEMORY_END; address += 4) {
            *(unsigned int *)address = BLACK;
        }
        return 0;
    } else if (gScreenBlackFrames == 2) {
        if (gScreenRequestedWidth != gScreenModes[gScreenMode].width
            || gScreenRequestedHeight != gScreenModes[gScreenMode].height) {
            screenApplySize();
            return 1;
        }
    }
    return 0;
}

/* Asks for another size. Returns 1 if it is a new one that fits. */
int screenRequestSize(int width, int height)
{
    if (width * height > gMostPixels) {
        return 0;
    }
    if (width != gScreenRequestedWidth || height != gScreenRequestedHeight) {
        gScreenRequestedWidth = width;
        gScreenRequestedHeight = height;
        gScreenBlackFrames = 3;
        return 1;
    }
    return 0;
}

/* guess: a message for the developers, left empty here. */
void screenLogState(int *record, const char *text)
{
}

/* Puts the chosen size of the picture into effect. */

void *gDepthImage;
unsigned char *gFrameBuffers[PICTURE_COUNT];
VideoMode gScreenDefaultVideoMode;  /* copy of the default PAL mode from the first screenApplySize. Nothing reads it */

/* Empty stub called before and after system initialization and again after video setup. */
void screenCaptureState(int *record)
{
}

/* Restore the vertical settings in both fields of the PAL mode structure. */
void screenResetVideoTiming(void)
{
    gVideoPalMode.fields[0].yScale = PAL_Y_SCALE_DEFAULT;
    gVideoPalMode.fields[1].yScale = PAL_Y_SCALE_DEFAULT;
    gVideoPalMode.fields[0].vStart = PAL_VSTART_DEFAULT;
    gVideoPalMode.fields[1].vStart = PAL_VSTART_DEFAULT;
}

/* Passes the wanted size on, and finds the places of the three pictures. */
void screenApplySize(void)
{
    int width, height;
    int lineWidth, lines;
    int i;
    static int called = 0;

    gScreenModes[gScreenMode].width = gScreenRequestedWidth;
    gScreenModes[gScreenMode].height = gScreenRequestedHeight;
    width = gScreenModes[gScreenMode].width;
    height = gScreenModes[gScreenMode].height;
    if (called == 0) {
        gScreenDefaultVideoMode = gVideoModes[VI_PAL_DEFAULT];
        gVideoClock = SCREEN_CLOCK_OVERRIDE;
        called = 1;
    }
    gViewport.scale[0] = gViewport.translate[0] = width * 2;
    gViewport.scale[1] = gViewport.translate[1] = height * 2;
    gViewport.translate[2] = 0x1FF;
    gViewport.scale[2] = gViewport.translate[2];
    gViewport.translate[3] = 0;
    gViewport.scale[3] = gViewport.translate[3];
    videoSetFeatures(FEATURE_DIVOT_ON);
    if (gScreenModes[gScreenMode].dither) {
        videoSetFeatures(FEATURE_DITHER_FILTER_ON);
    } else {
        videoSetFeatures(FEATURE_DITHER_FILTER_OFF);
    }
    videoSetFeatures(FEATURE_GAMMA_OFF);
    for (i = 0; i < PICTURE_COUNT; i++) {
        lineWidth = gScreenModes[gScreenMode].width;
        lines = gScreenModes[gScreenMode].height;
        gFrameBuffers[i] = (unsigned char *)(MEMORY_END - (gScreenModes[gScreenMode].depth >> 3)
                                         * (i + 1) * lineWidth * lines);
    }
}
