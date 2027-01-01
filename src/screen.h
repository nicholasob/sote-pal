#ifndef SOTE_SCREEN_H
#define SOTE_SCREEN_H

#define MEMORY_END 0x80400000   /* pictures end at the top of the first 4 MiB */
#define PICTURE_COUNT 3
#define SCREEN_MODE_COUNT 4

/* Entry in gScreenModes (10 bytes). */
typedef struct ScreenMode {
    short width;
    short height;
    short depth;                /* 0x04, bits of a pixel */
    short dither;               /* selects noise dither and the VI dither filter */
    short unk8;
} ScreenMode;

extern short gScreenMode;
extern ScreenMode gScreenModes[SCREEN_MODE_COUNT];
extern int gAntialiasing;
extern short gScreenSizePresets[4]; /* two sizes selected by the debug menu */
extern int gMostPixels;             /* the most pixels that fit */
extern int gScreenRequestedWidth;
extern int gScreenRequestedHeight;

extern void *gDepthImage;
extern unsigned char *gFrameBuffers[PICTURE_COUNT];

int screenClearWhileBlack(void);
int screenRequestSize(int width, int height);
void screenLogState(int *record, const char *text);
void screenCaptureState(int *record);
void screenResetVideoTiming(void);
void screenApplySize(void);

#endif
