#ifndef SOTE_RENDER_H
#define SOTE_RENDER_H

#include "gfx.h"
#include "math/fixed.h"
#include "screen.h"
#include "scheduler.h"

/* guess: Fast3D command opcodes and helpers not yet in gfx.h */
#define G_MTX 0x01
#define G_MOVEMEM 0x03
#define G_DL 0x06
#define G_PERSPNORM 0xB4
#define G_MOVEWORD 0xBC
#define G_RDPFULLSYNC 0xE9
#define G_SETSCISSOR 0xED
#define G_FILLRECT 0xF6
#define G_SETFILLCOLOR 0xF7
#define G_SETFOGCOLOR 0xF8
#define G_SETZIMG 0xFE
#define G_SETCIMG 0xFF

#define G_MTX_PROJECTION 0x01
#define G_MTX_LOAD 0x02

#define G_MV_VIEWPORT 0x80
#define G_MV_L0 0x86
#define G_MV_L1 0x88

#define G_MW_NUMLIGHT 0x02
#define G_MW_SEGMENT 0x06
#define G_MW_FOG 0x08

#define CYCLE_FILL 3
#define COLOR_DITHER 6, 2
#define COLOR_DITHER_BAYER 2
#define COLOR_DITHER_DISABLE 3

#define FULL_SYNC(list) COMMAND(list, FIELD(G_RDPFULLSYNC, 24, 8), 0)
#define CALL_LIST(list, dl) COMMAND(list, FIELD(G_DL, 24, 8), (unsigned int)(dl))
#define LOAD_MATRIX(list, mtx, flags) \
    COMMAND(list, FIELD(G_MTX, 24, 8) | FIELD(flags, 16, 8) | 0x40, (unsigned int)(mtx))
#define MOVE_MEM(list, size, index, addr) \
    COMMAND(list, FIELD(G_MOVEMEM, 24, 8) | FIELD(index, 16, 8) | (size), (unsigned int)(addr))
#define MOVE_WORD(list, index, offset, value) \
    COMMAND(list, FIELD(G_MOVEWORD, 24, 8) | FIELD(offset, 8, 16) | (index), (value))
#define SET_PERSP_NORM(list, scale) COMMAND(list, FIELD(G_PERSPNORM, 24, 8), (scale))
#define SET_FOG_COLOR(list, r, g, b, a) \
    COMMAND(list, FIELD(G_SETFOGCOLOR, 24, 8), \
            FIELD(r, 24, 8) | FIELD(g, 16, 8) | FIELD(b, 8, 8) | FIELD(a, 0, 8))
#define SET_FILL_COLOR(list, color) COMMAND(list, FIELD(G_SETFILLCOLOR, 24, 8), (color))
#define SET_DEPTH_IMAGE(list, img) COMMAND(list, FIELD(G_SETZIMG, 24, 8), (img))
#define SET_COLOR_IMAGE(list, format, size, width, img) \
    COMMAND(list, FIELD(G_SETCIMG, 24, 8) | FIELD(format, 21, 3) | FIELD(size, 19, 2) | \
            FIELD((width) - 1, 0, 12), (img))
#define FILL_RECTANGLE(list, right, bottom) \
    COMMAND(list, FIELD(G_FILLRECT, 24, 8) | FIELD(right, 14, 10) | FIELD(bottom, 2, 10), 0)
#define SET_SCISSOR(list, right, bottom) \
    COMMAND(list, FIELD(G_SETSCISSOR, 24, 8), FIELD(right, 12, 12) | FIELD(bottom, 0, 12))
#define PACK_RGBA5551(r, g, b, a) \
    ((((r) << 8) & 0xF800) | (((g) << 3) & 0x7C0) | (((b) >> 2) & 0x3E) | ((a) & 1))

/* guess: N64 Fast3D lighting structures and dynamic frame buffer layout */
typedef struct AmbientLight {
    unsigned char col[3];
    char pad1;
    unsigned char colc[3];
    char pad2;
} AmbientLight;

typedef struct DirLight {
    unsigned char col[3];
    char pad1;
    unsigned char colc[3];
    char pad2;
    signed char dir[3];
    char pad3[5];              /* G_MV_L0 transfers all 16 bytes at 0x800BB988. */
} DirLight;

typedef struct Lights1 {
    AmbientLight a;
    DirLight l[1];
} Lights1;

/* The renderer uses the first three shorts. The debug menu reads and
 * writes the same twelve bytes as three floats. */
typedef union LightDirection {
    short axis[2][3];
    float vector[3];
} LightDirection;

typedef struct Dynamic {
    FixedMat4 projection;       /* 0x000 */
    FixedMat4 view;             /* 0x040 */
    FixedMat4 identity;         /* 0x080 */
    FixedMat4 viewProjection;   /* 0x0C0 */
    char unk100[0x40];          /* guess: additional matrix/state */
    unsigned short perspNorm;   /* 0x140, guess: perspective normalization */
    char pad142[6];
    Gfx glist[10000];           /* 0x148, total Dynamic size 0x139C8 */
} Dynamic;

/* guess: shared graphics/render globals */
extern int D_800D3E9C;
extern int D_800D3EA0;
extern unsigned char D_800D5B50;
extern unsigned char D_800D5B54;
extern Dynamic *D_800D5B8C;
extern unsigned char D_800DE124;
extern Lights1 D_800E8F10;
extern int D_800E8F28;
extern short D_800E8F2C[4];
extern short D_800E8F34[3];
extern LightDirection D_800E8F44;
extern short D_800E8F50[4];
extern short D_800E8F58;
extern short D_800E8F5C;
extern Dynamic D_80116FA0[2];
extern unsigned char D_8013E4E8;
extern unsigned char D_8013E4E9;
extern void *D_8013E514;
extern unsigned int D_8018D0A0;
extern int D_8018D0A4;
extern Gfx *D_801945F8;
extern short D_80194600[3];
extern int D_80194608;
extern int D_8019460C;

short *func_80019680(int handle);
short *func_800196A4(int handle);
void func_800BB5F8(void);
void func_800BB648(void);
void func_800BB670(short flag);
void func_800BB704(int count);
void func_800BB720(void);
void func_800BB848(void);

void func_800BBB48(float minRange, float maxRange);
int func_800BBB5C(float distSq, float factor);
void func_800BBBA8(int near, int far, int r, int g, int b);
void func_800BBBE4(int numLights, float *ambient, float *diffuse, float *dir);
void func_800BBD20(int r, int g, int b);
void func_800BBD4C(void);
void func_800BBDD0(void);

void func_800BBDD8(void);
void func_800BBF28(int skipClear);
void func_800BC260(short taskFlag, int wait);
void func_800BC3D0(void);
void func_800BC4B0(void);

#endif
