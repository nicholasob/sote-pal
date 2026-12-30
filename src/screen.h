#ifndef SOTE_SCREEN_H
#define SOTE_SCREEN_H

#define MEMORY_END 0x80400000   /* pictures end at the top of the first 4 MiB */
#define PICTURE_COUNT 3
#define SCREEN_MODE_COUNT 4

/* guess: fields of the 10-byte screen mode table in screen_size.c. */
typedef struct ScreenMode {
    short width;
    short height;
    short depth;                /* 0x04, bits of a pixel */
    short dither;               /* selects Bayer dither and the VI dither filter */
    short unk8;
} ScreenMode;

extern short D_800D5BD0;
extern ScreenMode D_800D5BD4[SCREEN_MODE_COUNT];
extern int D_800D5BFC;
extern short D_800D5C00[4];     /* two sizes selected by the debug menu */
extern int D_800D5C08;          /* the most pixels that fit */
extern int D_800D5C0C;          /* wanted width */
extern int D_800D5C10;          /* wanted height */

extern void *D_8018D000;        /* depth image */
extern unsigned char *D_8018D008[PICTURE_COUNT];

int func_8001C140(void);
int func_8001C244(int width, int height);
void func_8001C2B4(int *record, const char *text);
void func_8001C2C0(int *record);
void func_8001C2C8(void);
void func_8001C2F0(void);

#endif
