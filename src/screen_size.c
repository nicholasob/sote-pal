#include "screen.h"
#include "os/video.h"
#include "viewport.h"

/* guess: the size and VI functions share one file. */
#define BLACK 0x00010001        /* two pixels */

/* guess: the four modes are two pairs of equal resolutions. */
short D_800D5BD0 = 0;
ScreenMode D_800D5BD4[SCREEN_MODE_COUNT] = {
    { 320, 240, 16, 1, 1 },
    { 320, 240, 16, 1, 1 },
    { 640, 480, 16, 1, 4 },
    { 640, 480, 16, 1, 4 },
};
int D_800D5BFC = 1;
short D_800D5C00[4] = { 320, 240, 320, 240 };
int D_800D5C08 = 320 * 240;
int D_800D5C0C = 320;
int D_800D5C10 = 240;
/* guess: a second pair of dimensions precedes the call flag of
 * func_8001C2F0. No use distinguishes the two words from a pair. */
int D_800D5C14 = 320;
int D_800D5C18 = 240;

extern unsigned char D_800DE124; /* guess: pictures to wait for after a change */

/* Clears the pictures after a change. Returns 1 if the size was passed on. */
int func_8001C140(void)
{
    unsigned int address;

    if (D_800DE124 > 0) {
        for (address = MEMORY_END
                 - (D_800D5BD4[D_800D5BD0].depth >> 3) * D_800D5C0C * PICTURE_COUNT * D_800D5C10;
             address < MEMORY_END; address += 4) {
            *(unsigned int *)address = BLACK;
        }
        return 0;
    } else if (D_800DE124 == 2) {
        if (D_800D5C0C != D_800D5BD4[D_800D5BD0].width || D_800D5C10 != D_800D5BD4[D_800D5BD0].height) {
            func_8001C2F0();
            return 1;
        }
    }
    return 0;
}

/* Asks for another size. Returns 1 if it is a new one that fits. */
int func_8001C244(int width, int height)
{
    if (width * height > D_800D5C08) {
        return 0;
    }
    if (width != D_800D5C0C || height != D_800D5C10) {
        D_800D5C0C = width;
        D_800D5C10 = height;
        D_800DE124 = 3;
        return 1;
    }
    return 0;
}

/* guess: a message for the developers, left empty here. */
void func_8001C2B4(int *record, const char *text)
{
}

/*
 * Chooses the size of the picture and passes it to the video interface.
 * guess: all names here.
 */

void *D_8018D000;
unsigned char *D_8018D008[PICTURE_COUNT];
VideoMode D_8018D018;

void func_8001C2C0(int *record)
{
}

void func_8001C2C8(void)
{
    D_800E9170.fields[0].yScale = 0x400;
    D_800E9170.fields[1].yScale = 0x400;
    D_800E9170.fields[0].vStart = 0x5F0239;
    D_800E9170.fields[1].vStart = 0x5F0239;
}

/* Passes the wanted size on, and finds the places of the three pictures. */
void func_8001C2F0(void)
{
    int width, height;
    int lineWidth, lines;
    int i;
    static int called = 0;

    D_800D5BD4[D_800D5BD0].width = D_800D5C0C;
    D_800D5BD4[D_800D5BD0].height = D_800D5C10;
    width = D_800D5BD4[D_800D5BD0].width;
    height = D_800D5BD4[D_800D5BD0].height;
    if (called == 0) {
        D_8018D018 = D_800E9210[VI_PAL_DEFAULT];
        D_800E916C = 0x2E6025C;
        called = 1;
    }
    D_800E8F60.scale[0] = D_800E8F60.translate[0] = width * 2;
    D_800E8F60.scale[1] = D_800E8F60.translate[1] = height * 2;
    D_800E8F60.translate[2] = 0x1FF;
    D_800E8F60.scale[2] = D_800E8F60.translate[2];
    D_800E8F60.translate[3] = 0;
    D_800E8F60.scale[3] = D_800E8F60.translate[3];
    func_800C3140(FEATURE_DIVOT_ON);
    if (D_800D5BD4[D_800D5BD0].dither) {
        func_800C3140(FEATURE_DITHER_FILTER_ON);
    } else {
        func_800C3140(FEATURE_DITHER_FILTER_OFF);
    }
    func_800C3140(FEATURE_GAMMA_OFF);
    for (i = 0; i < PICTURE_COUNT; i++) {
        lineWidth = D_800D5BD4[D_800D5BD0].width;
        lines = D_800D5BD4[D_800D5BD0].height;
        D_8018D008[i] = (unsigned char *)(MEMORY_END - (D_800D5BD4[D_800D5BD0].depth >> 3)
                                         * (i + 1) * lineWidth * lines);
    }
}
