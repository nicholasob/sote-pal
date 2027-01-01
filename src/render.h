#ifndef SOTE_RENDER_H
#define SOTE_RENDER_H

#include "gfx.h"
#include "math/fixed.h"

/* Additional command opcodes and fields used by the frame renderer. */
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
#define LIGHT_COUNT_ONE 0x80000040  /* G_MW_NUMLIGHT value for 1 directional + 1 ambient light */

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

/* Both light commands transfer 16 bytes. The ambient data occupies the first eight bytes of Lights1. */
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
    unsigned short perspNorm;   /* 0x140, copied from View.wScale for SET_PERSP_NORM */
    char pad142[6];
    Gfx glist[10000];           /* 0x148, total Dynamic size 0x139C8 */
} Dynamic;

extern int gSignalProcessorClaimed;
extern int gDisplayProcessorClaimed;
extern unsigned char gNoFog;
extern Dynamic *gRenderBank;
extern unsigned char gScreenBlackFrames; /* frames for which the screen stays black and its pictures are cleared */
extern Lights1 gRenderLight;
extern int gRenderTaskAwaited;
extern short gAmbientLightColor[4];
extern short gDirectLightColor[3];
extern LightDirection gLightDirection;
extern short gBackgroundColor[4];
extern short gFogNear;
extern short gFogFar;
extern Dynamic gRenderBanks[2];
extern unsigned char gFrameBufferIndex;
extern unsigned char gRenderBankIndex;
extern void *gFrameBuffer;
extern unsigned int gStarDrawCycles;    /* ticks spent in the most recent starsDraw call */
extern int gGraphicsBusy;
extern Gfx *gDisplayList;
extern short gFogColor[3];
extern int gRenderSettingsLocked;
extern int gRenderGeometryMode;

short *matrixGetMoving(int handle);
short *matrixGetStatic(int handle);
void frameSelectBuffers(void);
void renderResetSegment(void);
void renderSetupTask(short keepMicrocode);
void frameSetBlankCount(int count);
void frameSwapBuffers(void);
void renderEmitViewState(void);

void soundSetRange(float minRange, float maxRange);
int viewReaches(float distSq, float factor);
void fogSet(int near, int far, int r, int g, int b);
void lightSet(int numLights, float *ambient, float *diffuse, float *dir);
void backgroundSetColor(int r, int g, int b);
void renderDrawScene(void);
void renderExtraPass(void);

void renderBeginList(void);
void renderClearBuffers(int skipClear);
void renderSubmitList(short keepMicrocode, int wait);
void renderFrameStart(void);
void renderFrameFinish(void);

#endif
