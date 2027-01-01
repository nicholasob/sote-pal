#include "actor.h"
#include "actor_update.h"
#include "camera.h"
#include "debug_display.h"
#include "frame_time.h"
#include "level.h"
#include "level_state.h"
#include "materials.h"
#include "options.h"
#include "overlay.h"
#include "render.h"
#include "render_nodes.h"
#include "resource.h"
#include "scheduler.h"
#include "screen.h"
#include "sound_driver.h"
#include "transform.h"
#include "view_setup.h"
#include "viewport.h"
#include "os/memory.h"
#include "os/processor.h"
#include "os/video.h"

/*
 * A frame of the picture: view, fog, light, what of the areas is drawn, and the task for the graphics processor. At
 * the end the ground that moves along with the camera.
 *
 * guess: view transforms, display setup, frame submission and drawing are one file. The constants for the areas
 * begin inside the final alignment unit of the view code. See docs/facts.md for other cuts.
 */

/* Programs for the signal processor. The second begins where the first one ends, at 0x800CEF30. */
extern unsigned char gBootMicrocode[];          /* loads the other programs */
extern unsigned char gBootMicrocodeEnd[];
extern unsigned char gGraphicsMicrocode[];      /* works through the display lists */
extern unsigned char gGraphicsMicrocodeData[];  /* and its data */

/* Each kind has four lists. Bit zero requests fog. Bit one selects the
 * alternate render mode, usually without antialiasing. Even identical
 * settings have separate addresses in the table. */
static Gfx shaded[4][5] = {
    { ONE_CYCLE(CC_SHADE, BLEND_SOLID, OPAQUE_AA), GFX_END_LIST() },
    { TWO_CYCLES(CC_SHADE, CC_PASS, BLEND_FOG, BLEND_SOLID, OPAQUE_AA), GFX_END_LIST() },
    { ONE_CYCLE(CC_SHADE, BLEND_SOLID, OPAQUE), GFX_END_LIST() },
    { TWO_CYCLES(CC_SHADE, CC_PASS, BLEND_FOG, BLEND_SOLID, OPAQUE), GFX_END_LIST() }
};

#define OPAQUE_TEXTURE(palette) \
    { ONE_CYCLE(CC_TEXTURE, BLEND_SOLID, OPAQUE_AA), END_TEXTURE(palette) }, \
    { TWO_CYCLES(CC_TEXTURE, CC_PASS, BLEND_FOG, BLEND_SOLID, OPAQUE_AA), END_TEXTURE(palette) }, \
    { ONE_CYCLE(CC_TEXTURE, BLEND_SOLID, OPAQUE), END_TEXTURE(palette) }, \
    { TWO_CYCLES(CC_TEXTURE, CC_PASS, BLEND_FOG, BLEND_SOLID, OPAQUE), END_TEXTURE(palette) }

static Gfx textured[4][8] = { OPAQUE_TEXTURE(TLUT_NONE) };

#define ALPHA_TEXTURE { ONE_CYCLE(CC_TEX_ALPHA, BLEND_ALPHA, TEX_ALPHA), END_TEXTURE(TLUT_NONE) }
static Gfx translucent[4][8] = {
    ALPHA_TEXTURE, ALPHA_TEXTURE, ALPHA_TEXTURE, ALPHA_TEXTURE
};

static Gfx mipmap[4][9] = {
    { TWO_CYCLES(CC_MIX, CC_MIX_SHADE, BLEND_PASS, BLEND_SOLID, OPAQUE_AA), END_MIPMAP },
    { TWO_CYCLES(CC_MIX, CC_MIX_SHADE, BLEND_FOG, BLEND_SOLID, OPAQUE_AA), END_MIPMAP },
    { TWO_CYCLES(CC_MIX, CC_MIX_SHADE, BLEND_PASS, BLEND_SOLID, OPAQUE), END_MIPMAP },
    { TWO_CYCLES(CC_MIX, CC_MIX_SHADE, BLEND_FOG, BLEND_SOLID, OPAQUE), END_MIPMAP }
};

static Gfx mipmapAlpha[4][9] = {
    { TWO_CYCLES(CC_MIX, CC_MIX_ALPHA, BLEND_PASS, BLEND_ALPHA, LAYER_WRAP), END_MIPMAP },
    { TWO_CYCLES(CC_MIX, CC_PASS, BLEND_FOG, BLEND_ALPHA, LAYER_WRAP), END_MIPMAP },
    { TWO_CYCLES(CC_MIX, CC_MIX_ALPHA, BLEND_PASS, BLEND_ALPHA, LAYER_ALPHA), END_MIPMAP },
    { TWO_CYCLES(CC_MIX, CC_PASS, BLEND_FOG, BLEND_ALPHA, LAYER_ALPHA), END_MIPMAP }
};

#define MIPMAP_EDGE \
    { TWO_CYCLES(CC_MIX, CC_TEX_RGBA, BLEND_PASS, BLEND_SOLID, EDGE_AA), END_MIPMAP }, \
    { TWO_CYCLES(CC_MIX, CC_PASS, BLEND_FOG, BLEND_SOLID, EDGE_AA), END_MIPMAP }
static Gfx mipmapEdge[4][9] = { MIPMAP_EDGE, MIPMAP_EDGE };

static Gfx indexed[4][8] = { OPAQUE_TEXTURE(TLUT_RGBA16) };

static Gfx indexedDecal[4][8] = {
    { ONE_CYCLE(CC_TEXTURE, BLEND_SOLID, OPAQUE_AA | Z_INTERSECT), END_TEXTURE(TLUT_RGBA16) },
    { TWO_CYCLES(CC_TEXTURE, CC_PASS, BLEND_FOG, BLEND_SOLID, OPAQUE_AA | Z_INTERSECT), END_TEXTURE(TLUT_RGBA16) },
    { ONE_CYCLE(CC_TEXTURE, BLEND_SOLID, DECAL), END_TEXTURE(TLUT_RGBA16) },
    { TWO_CYCLES(CC_TEXTURE, CC_PASS, BLEND_FOG, BLEND_SOLID, DECAL), END_TEXTURE(TLUT_RGBA16) }
};

#define INDEXED_EDGE \
    { ONE_CYCLE(CC_TEX_RGBA, BLEND_SOLID, EDGE_AA), END_TEXTURE(TLUT_RGBA16) }, \
    { TWO_CYCLES(CC_TEX_ALPHA, CC_PASS, BLEND_FOG, BLEND_SOLID, EDGE_AA), END_TEXTURE(TLUT_RGBA16) }
static Gfx indexedEdge[4][8] = { INDEXED_EDGE, INDEXED_EDGE };

static Gfx indexedLayer[4][8] = {
    { ONE_CYCLE(CC_TEXTURE, BLEND_SOLID, LAYER_AA), END_TEXTURE(TLUT_RGBA16) },
    { TWO_CYCLES(CC_TEXTURE, CC_PASS, BLEND_FOG, BLEND_SOLID, LAYER_AA), END_TEXTURE(TLUT_RGBA16) },
    { ONE_CYCLE(CC_TEXTURE, BLEND_PASS, FORCE_BL), END_TEXTURE(TLUT_RGBA16) },
    { TWO_CYCLES(CC_TEXTURE, CC_PASS, BLEND_FOG, BLEND_PASS, FORCE_BL), END_TEXTURE(TLUT_RGBA16) }
};

static Gfx indexedAlt[4][8] = { OPAQUE_TEXTURE(TLUT_RGBA16) };

#define BLUE_COLORS \
    FILTER_TEXTURE(TLUT_NONE), MATERIAL_COLOR(G_SETENVCOLOR, 128, 0, 128, 0), \
    MATERIAL_COLOR(G_SETPRIMCOLOR, 10, 100, 255, 255), \
    GFX_OTHER_MODE_H(TEXTURE_FILTER, FILTER_BILERP), GFX_END_LIST()
#define BLUE_EDGE \
    { ONE_CYCLE(CC_TEX_RGBA, BLEND_SOLID, LAYER_EDGE), BLUE_COLORS }, \
    { TWO_CYCLES(CC_TEX_RGBA, CC_PASS, BLEND_FOG, BLEND_SOLID, LAYER_EDGE), BLUE_COLORS }
static Gfx blueEdge[4][10] = { BLUE_EDGE, BLUE_EDGE };

#define MASK_COLORS \
    FILTER_TEXTURE(TLUT_NONE), MATERIAL_COLOR(G_SETBLENDCOLOR, 0, 0, 0, 0), \
    MATERIAL_COLOR(G_SETPRIMCOLOR, 130, 142, 193, 255), \
    GFX_OTHER_MODE_H(TEXTURE_FILTER, FILTER_BILERP), GFX_END_LIST()
static Gfx masked[4][10] = {
    { ONE_CYCLE(CC_PRIM_MASK, BLEND_ALPHA, MASK_AA), MASK_COLORS },
    { TWO_CYCLES(CC_PRIM_MASK, CC_PASS, BLEND_FOG, BLEND_ALPHA, MASK_AA), MASK_COLORS },
    { ONE_CYCLE(CC_PRIM_MASK, BLEND_ALPHA, MASK), MASK_COLORS },
    { TWO_CYCLES(CC_PRIM_MASK, CC_PASS, BLEND_FOG, BLEND_ALPHA, MASK), MASK_COLORS }
};

static Gfx unshaded[4][8] = {
    { ONE_CYCLE(CC_DECAL, BLEND_SOLID, OPAQUE_AA), END_TEXTURE(TLUT_RGBA16) },
    { TWO_CYCLES(CC_DECAL, CC_PASS, BLEND_FOG, BLEND_SOLID, OPAQUE_AA), END_TEXTURE(TLUT_RGBA16) },
    { ONE_CYCLE(CC_DECAL, BLEND_SOLID, OPAQUE), END_TEXTURE(TLUT_RGBA16) },
    { TWO_CYCLES(CC_DECAL, CC_PASS, BLEND_FOG, BLEND_SOLID, OPAQUE), END_TEXTURE(TLUT_RGBA16) }
};

#define SETUPS(lists) { lists[0], lists[1], lists[2], lists[3] }
/* Each texture kind has four setups, selected by fog and antialiasing. */
Gfx *gMaterialLists[MATERIAL_COUNT][4] = {
    SETUPS(shaded),      SETUPS(textured),    SETUPS(translucent),
    SETUPS(mipmap),      SETUPS(mipmapAlpha), SETUPS(mipmapEdge),
    SETUPS(indexed),     SETUPS(indexedDecal), SETUPS(indexedEdge),
    SETUPS(indexedLayer), SETUPS(indexedAlt), SETUPS(blueEdge),
    SETUPS(masked),       SETUPS(unshaded)
};


/* When lighting is enabled, the RSP gets one ambient and one directional light. */
Lights1 gRenderLight = {
    { { 128, 128, 128 }, 0, { 128, 128, 128 }, 0 },
    { { { 0, 0, 0 }, 0, { 0, 0, 0 }, 0, { 0, 100, -20 }, { 0 } } }
};
/* 0 from the start of a graphics task until somebody has waited for its end. Vertices may only change after that. */
int gRenderTaskAwaited = 1;
/* ambient light RGB channels (0..255) copied into the RSP light packet. */
short gAmbientLightColor[4] = { 255, 255, 255, 255 };
/* directional light RGB channels (0..255) copied into the RSP light packet. */
short gDirectLightColor[3] = { 0, 0, 0 };
/* guess: four unused color shorts follow the three diffuse channels
 * and their alignment. Two zero words give the same bytes. */
short D_800E8F3C[4] = { 0, 0, 0, 0 };

/* Only axis[0] supplies the direction in the light packet. */
LightDirection gLightDirection = { { { 0, 0, 120 }, { 0, 0, 120 } } };
short gBackgroundColor[4] = { 0, 0, 0, 1 }; /* background RGB color used when clearing the color framebuffer */
short gFogNear = -1;        /* where the fog begins, from 0 (near) to 1000 (far) */
short gFogFar = -1;         /* where nothing but fog is seen, the same. 0 or less: no fog */

/* guess: these initial display lists and the SP task belong to the same unit.
 * The viewport spans 320 by 240 pixels until screen_size.c changes it. */
Viewport gViewport = {
    { 320 * 2, 240 * 2, 0x1FF, 0 },
    { 320 * 2, 240 * 2, 0x1FF, 0 }
};

/* Static display list initializing RSP geometry mode and disabling textures. */
Gfx gRenderGeometryInitList[4] = {
    GFX_SET_GEOMETRY_MODE(G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK),
    GFX_CLEAR_GEOMETRY_MODE(G_CULL_FRONT | G_FOG | G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR),
    GFX_TEXTURE(0, 0, 0, G_TX_RENDERTILE, 0),
    GFX_END_LIST()
};

/* Static display list initializing RDP cycle, combiner, render and texture modes. */
Gfx gRenderModeInitList[16] = {
    GFX_OTHER_MODE_H(CYCLE_TYPE, CYCLE_1),
    GFX_OTHER_MODE_H(PIPELINE_MODE, PIPELINE_NPRIMITIVE),
    GFX_SET_COMBINE(ZERO, ZERO, ZERO, SHADE, ZERO, ZERO, ZERO, SHADE,
                    ZERO, ZERO, ZERO, SHADE, ZERO, ZERO, ZERO, SHADE),
    GFX_OTHER_MODE_H(COMBINE_KEY, COMBINE_KEY_NONE),
    GFX_OTHER_MODE_L(ALPHA_COMPARE, ALPHA_COMPARE_NONE),
    GFX_OTHER_MODE_L(DEPTH_SOURCE, DEPTH_SOURCE_PIXEL),
    GFX_SET_RENDER_MODE(RENDER_MODE_OPA_SURF),
    GFX_NOOP(), /* guess: the old blend mask command also emits this no-op */
    GFX_OTHER_MODE_H(COLOR_DITHER, DITHER_NONE),
    GFX_OTHER_MODE_H(TEXTURE_LOD, TEXTURE_LOD_TILE),
    GFX_OTHER_MODE_H(TLUT_MODE, TLUT_NONE),
    GFX_OTHER_MODE_H(TEXTURE_DETAIL, TEXTURE_DETAIL_CLAMP),
    GFX_OTHER_MODE_H(TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_ON),
    GFX_OTHER_MODE_H(TEXTURE_FILTER, FILTER_BILERP),
    GFX_OTHER_MODE_H(TEXTURE_CONVERT, FILTER_ONLY),
    GFX_END_LIST()
};

/* Static display list resetting texture modes and turning textures off for plain meshes. */
Gfx gRenderNoTextureList[5] = {
    GFX_OTHER_MODE_H(TLUT_MODE, TLUT_NONE),
    GFX_OTHER_MODE_H(TEXTURE_DETAIL, TEXTURE_DETAIL_CLAMP),
    GFX_OTHER_MODE_H(TEXTURE_LOD, TEXTURE_LOD_TILE),
    GFX_TEXTURE(0, 0, 0, G_TX_RENDERTILE, 0),
    GFX_END_LIST()
};

/* The task descriptor gives the two buffer sizes and both ends of the FIFO. */
unsigned char gGraphicsTaskStack[0x400];
unsigned char gGraphicsOutputBuffer[0x4000];    /* RDP output FIFO buffer for the graphics task */
View gView;
float D_801945F4;
Gfx *gDisplayList;                              /* current write cursor into the active frame display list */
/* guess: one unused word between the list cursor and the fog color. */
unsigned char D_801945FC[4];
short gFogColor[3];                             /* fog RGB color channels (0..255) sent via SET_FOG_COLOR. */
/* when nonzero, ignores level updates to projection, fog, lights and background color */
int gRenderSettingsLocked;
/* cached RSP geometry mode bits, or -1 when unknown, to avoid redundant updates */
int gRenderGeometryMode;
SpTask *gGraphicsTask;                          /* pointer to the active graphics SpTask submitted to the scheduler */
/* texture of the last part that had one, or -1 at the start of a mesh */
struct Texture *gRenderTexture;

typedef struct ScreenArea {
    short left;
    short top;
    short right;
    short bottom;
} ScreenArea;

#define AREA_LIMIT 31

/* guess: 32 slots with the last unused, then eight bytes of IDO
 * alignment before the yield buffer. The writer stops at 31. */
ScreenArea gScreenAreas[32];

/* renderSetupTask supplies the microcode and the input display list. */
SpTask gRenderTask = {
    1, TASK_DP_WAIT,
    0, 0,
    0, 0x1000,
    0, 0x800,
    gGraphicsTaskStack, sizeof(gGraphicsTaskStack),
    gGraphicsOutputBuffer, &gView,
    0, 0,
    gGraphicsYieldBuffer, sizeof(gGraphicsYieldBuffer)
};

/* Scale the three axes by one eighth. Integer halves come first. */
#define EIGHTH (65536 / 8)
FixedMat4 gRenderScaleMatrix = {
    { 0, 0, 0, 0 },
    { 0, 0, 0, 1 },
    { EIGHTH << 16, 0, EIGHTH, 0 },
    { 0, EIGHTH << 16, 0, 0 }
};
short gRenderScalePushed = 0;   /* nonzero while the 1/8 mesh scale matrix is pushed on the RSP matrix stack */
short gRenderMatrixDepth = 0;   /* nesting of transform nodes, including levels beyond the push limit */
short gScreenAreaCount = 0;
int gGroundNode = 0;         /* scene Node pointer (stored as int) for the snapped ground mesh */
short gGroundGridPosition[2] = { 0, 0 };    /* current x and y position of the ground, snapped to multiples of 100 */

/*
 * The signal processor's form of a matrix has signed 16.16 numbers. The four by four upper halves
 * stand before the lower halves.
 */
#define HALVES 16
#define FIXED_ONE 65536.0f

#define MAT4_IDENTITY(m) \
    (m)[0][0] = 1.0f; (m)[1][1] = 1.0f; (m)[2][2] = 1.0f; (m)[3][3] = 1.0f; \
    (m)[0][1] = 0; (m)[0][2] = 0; (m)[0][3] = 0; \
    (m)[1][0] = 0; (m)[1][2] = 0; (m)[1][3] = 0; \
    (m)[2][0] = 0; (m)[2][1] = 0; (m)[2][3] = 0; \
    (m)[3][0] = 0; (m)[3][1] = 0; (m)[3][2] = 0

/* guess: correction of the picture for the shape of the pixels. */
float viewPixelAspect(void)
{
    return 1.0f;
}

/* Prepares the view and the graphics task once at the start. */
void renderInit(void)
{
    FixedMat4 projection;

    gFrameBufferIndex = 0;
    gRenderBankIndex = 0;
    D_801945F4 = 0.0f;
    MAT4_IDENTITY(gView.transform.parent);
    MAT4_IDENTITY(gView.transform.view);
    gView.fieldOfView = 67.5f;
    gView.aspect = 4.0f / 3.0f;
    gView.near = 1;
    gView.far = 5000.0f;
    gView.fieldOfView = viewPixelAspect() * gView.fieldOfView;
    gView.aspect = gView.aspect / viewPixelAspect();
    fixedMat4SetPerspective(projection, &gView.wScale, gView.fieldOfView, gView.aspect,
                            gView.near, gView.far, 1.0f);
    mat4FromFixed(gView.projection, (short *)projection);
    statusInit();
    gGraphicsTask = &gRenderTask;
}

/* Returns the root DrawNode of the current scene tree. */
struct DrawNode *renderGetRoot(void)
{
    return gSceneRoot;
}

/* Changes the projection. A value that is not positive keeps the old one. */
void viewSetProjection(float fieldOfView, float aspect, float near, float far)
{
    FixedMat4 projection;
    unsigned short unusedScale;

    if (gRenderSettingsLocked == 0) {
        if (fieldOfView > 0.0) {
            gView.fieldOfView = fieldOfView;
        }
        if (aspect > 0.0) {
            gView.aspect = aspect;
        }
        if (near > 0.0) {
            gView.near = near;
        }
        if (far > 0.0) {
            gView.far = far;
        }
        if (fieldOfView > 0.0) {
            gView.fieldOfView = viewPixelAspect() * fieldOfView;
        }
        if (aspect > 0.0) {
            gView.aspect = aspect / viewPixelAspect();
        }
        if (gOrbitCameraOn == 0) {
            /* The scale is for half the depth, the matrix for all of it. */
            fixedMat4SetPerspective(projection, &gView.wScale, gView.fieldOfView, gView.aspect,
                                    gView.near, gView.far * 0.5f, 1.0f);
            fixedMat4SetPerspective(projection, &unusedScale, gView.fieldOfView, gView.aspect,
                                    gView.near, gView.far, 1.0f);
        } else {
            fixedMat4SetPerspective(projection, &gView.wScale, 30.0f, gView.aspect,
                                    gView.near, gOrbitCameraDistance + gView.far, 1.0f);
        }
        mat4FromFixed(gView.projection, (short *)projection);
    }
}

/* Writes a matrix in the form of the signal processor: first the whole parts of all numbers, then the fractions.
 * Nodes use the shorter transformToFixed below. */
void mat4ToFixed(short *out, const Mat4 m)
{
    short row, column;
    short *high = out;
    short *low = out + HALVES;
    short *upper;
    short *lower;
    float scale = FIXED_ONE;
    int fixed;

    upper = (short *)&fixed;
    lower = upper + 1;
    for (row = 0; row < 4; row++) {
        for (column = 0; column < 4; column++) {
            fixed = m[row][column] * scale;
            *high++ = *upper;
            *low++ = *lower;
        }
    }
}

/* Writes a 4x3 affine transform as a 4x4 fixed-point RSP matrix, clamping large values and zeroing tiny ones. */
void transformToFixed(short *out, const Mat4x3 m)
{
    short row, column;
    short *high;
    short *low;
    short *upper;
    short *lower;
    float value;
    int fixed;

    high = out;
    low = out + HALVES;
    upper = (short *)&fixed;
    lower = upper + 1;

    for (row = 0; row < 4; row++) {
        for (column = 0; column < 4; column++) {
            if (column < 3) {
                value = m[row][column];
                if (value > 0) {
                    if (value > 32000.0f) {
                        value = 32000.0f;
                    } else if (value < 0.000001f) {
                        value = 0.0f;
                    }
                } else {
                    if (value < -32000.0f) {
                        value = -32000.0f;
                    } else if (value > -0.000001f) {
                        value = 0.0f;
                    }
                }
                fixed = value * FIXED_ONE;
            } else if (row < 3) {
                fixed = 0;
            } else {
                fixed = 0x10000;
            }
            *high++ = *upper;
            *low++ = *lower;
        }
    }
}

/* Reads a matrix in the form of the signal processor. */
void mat4FromFixed(Mat4 out, short *in)
{
    short *high;
    short *low;
    short *upper;
    short *lower;
    int fixed;
    short row, column;

    high = in;
    low = in + HALVES;
    upper = (short *)&fixed;
    lower = upper + 1;

    for (row = 0; row < 4; row++) {
        for (column = 0; column < 4; column++) {
            *upper = *high++;
            *lower = *low++;
            out[row][column] = fixed / FIXED_ONE;
        }
    }
}

/* Nobody calls this one or the next. */
void func_800BB488(int unused0, int unused1, int unused2, int unused3)
{
}

/* guess: it printed a matrix, only the loops are left. */
void mat4Print(const Mat4 m)
{
    short row, column;

    for (row = 0; row < 4; row++) {
        for (column = 0; column < 4; column++) {
        }
    }
}

/* Hands the matrices of a view to the frame that is being built. */
void viewPackMatrices(View *view)
{
    Mat4 m;

    mat4Identity(m);
    mat4ToFixed((short *)gRenderBank->identity, m);
    mat4ToFixed((short *)gRenderBank->view, view->transform.view);
    mat4ToFixed((short *)gRenderBank->projection, view->projection);
    mat4Multiply(m, view->transform.view, view->projection);
    mat4ToFixed((short *)gRenderBank->viewProjection, m);
    gRenderBank->perspNorm = view->wScale;
}

/* Places the view at the camera and notes where that is. */
void viewUpdate(void)
{
    if (!gameIsPaused()) {
        cameraUpdate(&gView.transform);
    }
    viewGetLocalPose(&gView.transform, gLevelState.camera.position, gLevelState.camera.angles);
}

/* Packs the global gView matrices into the current frame dynamic buffer. */
void renderPackView(void)
{
    viewPackMatrices(&gView);
}

/* Selects the active dynamic display buffer and color framebuffer for this frame. */
void frameSelectBuffers(void)
{
    gRenderBank = &gRenderBanks[gRenderBankIndex];
    gFrameBuffer = gFrameBuffers[gFrameBufferIndex];
}

/* Emits a command setting RSP segment 0 base address to zero. */
void renderResetSegment(void)
{
    MOVE_WORD(gDisplayList, G_MW_SEGMENT, 0, 0);
}

/* Fills in the task for the graphics processor. keepMicrocode: with the program of the task before. */
void renderSetupTask(short keepMicrocode)
{
    gGraphicsTask->bootCode = gBootMicrocode;
    gGraphicsTask->bootCodeSize = (unsigned int)gBootMicrocodeEnd - (unsigned int)gBootMicrocode;
    gGraphicsTask->output = gGraphicsOutputBuffer;
    gGraphicsTask->outputEnd = &gView;
    if (keepMicrocode == 0) {
        gGraphicsTask->code = gGraphicsMicrocode;
        gGraphicsTask->data = gGraphicsMicrocodeData;
    }
    gGraphicsTask->input = gRenderBank->glist;
}

/* Keeps the picture black for up to 120 frames. The framebuffers are cleared too, except in the last of them. */
void frameSetBlankCount(int count)
{
    if (count > 120) {
        count = 120;
    }
    gScreenBlackFrames = count;
}

/* Updates VI blanking, swaps gFrameBuffer, rotates buffer indices and waits for a free buffer. */
void frameSwapBuffers(void)
{
    if (gScreenBlackFrames > 0) {
        gScreenBlackFrames--;
        videoSetBlack(1);
    } else {
        videoSetBlack(0);
    }
    screenClearWhileBlack();
    videoSetNextBuffer(gFrameBuffer);
    gFrameBufferIndex++;
    if (gFrameBufferIndex >= PICTURE_COUNT) {
        gFrameBufferIndex = 0;
    }
    gRenderBankIndex = 1 - gRenderBankIndex;
    while (videoGetNextBuffer() == gFrameBuffers[gFrameBufferIndex] ||
           videoGetCurrentBuffer() == gFrameBuffers[gFrameBufferIndex]) {
    }
}

/* Emits matrices, perspective norm, lights, fog parameters and dither mode to the display list. */
void renderEmitViewState(void)
{
    LOAD_MATRIX(gDisplayList, gRenderBank->viewProjection, G_MTX_PROJECTION | G_MTX_LOAD);
    LOAD_MATRIX(gDisplayList, gRenderBank->identity, G_MTX_LOAD);
    SET_PERSP_NORM(gDisplayList, gRenderBank->perspNorm);
    if (gNoLighting == 0) {
        gRenderLight.a.colc[0] = gRenderLight.a.col[0] = gAmbientLightColor[0];
        gRenderLight.a.colc[1] = gRenderLight.a.col[1] = gAmbientLightColor[1];
        gRenderLight.a.colc[2] = gRenderLight.a.col[2] = gAmbientLightColor[2];
        gRenderLight.l[0].colc[0] = gRenderLight.l[0].col[0] = gDirectLightColor[0];
        gRenderLight.l[0].colc[1] = gRenderLight.l[0].col[1] = gDirectLightColor[1];
        gRenderLight.l[0].colc[2] = gRenderLight.l[0].col[2] = gDirectLightColor[2];
        gRenderLight.l[0].dir[0] = gLightDirection.axis[0][0];
        gRenderLight.l[0].dir[1] = gLightDirection.axis[0][1];
        gRenderLight.l[0].dir[2] = gLightDirection.axis[0][2];
        MOVE_WORD(gDisplayList, G_MW_NUMLIGHT, 0, LIGHT_COUNT_ONE);
        MOVE_MEM(gDisplayList, 0x10, G_MV_L0, &gRenderLight.l[0]);
        MOVE_MEM(gDisplayList, 0x10, G_MV_L1, &gRenderLight.a);
    }
    if (gNoFog == 0 && gFogFar > 0) {
        MOVE_WORD(gDisplayList, G_MW_FOG, 0,
                  FIELD(128000 / (gFogFar - gFogNear), 16, 16) |
                  FIELD((500 - gFogNear) * 256 / (gFogFar - gFogNear), 0, 16));
        SET_FOG_COLOR(gDisplayList, gFogColor[0], gFogColor[1], gFogColor[2], 0xFF);
    }
    if (gScreenModes[gScreenMode].dither != 0) {
        SET_OTHER_MODE(gDisplayList, COLOR_DITHER, DITHER_NOISE);
    } else {
        SET_OTHER_MODE(gDisplayList, COLOR_DITHER, DITHER_NONE);
    }
}

/* Sets the minimum and maximum attenuation distances for 3D sound playback. */
void soundSetRange(float minRange, float maxRange)
{
    gSoundMinRange = minRange;
    gSoundMaxRange = maxRange;
}

/* Returns 1 if the view reaches a distance, given as its square: if it is below (factor - 0.1) times gView.far. */
int viewReaches(float distSq, float factor)
{
    float limit;

    factor = factor - 0.1;
    limit = gView.far * factor;
    if (distSq < limit * limit) {
        return 1;
    }
    return 0;
}

/* Sets the distance fog range and RGB color unless render settings are locked.
 * For per-level fog ranges see the lighting code in human.c, bike.c and rail_hud.c. */
void fogSet(int near, int far, int r, int g, int b)
{
    if (gRenderSettingsLocked == 0) {
        gFogNear = near;
        gFogFar = far;
        gFogColor[0] = r;
        gFogColor[1] = g;
        gFogColor[2] = b;
    }
}

/* Sets ambient light, directional light color and direction unless render settings are locked. The direction is changed
 * for the caller too: it gets the length 120. */
void lightSet(int numLights, float *ambient, float *diffuse, float *dir)
{
    if (numLights != 1) {
        /* guess: a check on the single directional light used by the renderer.
         * All six callers pass one. The count never changes the update. */
    }
    if (gRenderSettingsLocked == 0) {
        vec3Normalize(dir);
        dir[0] *= 120.0f;
        dir[1] *= 120.0f;
        dir[2] *= 120.0f;
        gAmbientLightColor[0] = ambient[0];
        gAmbientLightColor[1] = ambient[1];
        gAmbientLightColor[2] = ambient[2];
        gDirectLightColor[0] = diffuse[0];
        gDirectLightColor[1] = diffuse[1];
        gDirectLightColor[2] = diffuse[2];
        gLightDirection.axis[0][0] = dir[0];
        gLightDirection.axis[0][1] = dir[1];
        gLightDirection.axis[0][2] = dir[2];
    }
}

/* Sets the framebuffer clear RGB color unless render settings are locked. */
void backgroundSetColor(int r, int g, int b)
{
    if (gRenderSettingsLocked == 0) {
        gBackgroundColor[0] = r;
        gBackgroundColor[1] = g;
        gBackgroundColor[2] = b;
    }
}

/* Emits display commands for background overlay, 3D scene, foreground overlay, HUD and screen areas. */
void renderDrawScene(void)
{
    overlayDraw(&gDisplayList, OVERLAY_PASS_BACKGROUND);
    gRenderGeometryMode = G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK;
    if (gBonusScreenTime <= 0.0) {
        renderDrawTree();
    }
    overlayDraw(&gDisplayList, OVERLAY_PASS_FOREGROUND);
    statusDraw(&gDisplayList);
    renderDrawScreenAreas();
}

/* Empty. Called inside the extra pass of DRAW_EXTRA_PASS, which nothing asks for. */
void renderExtraPass(void)
{
}

/* Resets the display list cursor and emits initial viewport, RSP, RDP, depth and view state. */
void renderBeginList(void)
{
    gDisplayList = gRenderBank->glist;
    renderResetSegment();
    MOVE_MEM(gDisplayList, sizeof(Viewport), G_MV_VIEWPORT, &gViewport);
    CALL_LIST(gDisplayList, gRenderGeometryInitList);
    SET_SCISSOR(gDisplayList,
                (int)(gScreenModes[gScreenMode].width * 4.0f),
                (int)(gScreenModes[gScreenMode].height * 4.0f));
    CALL_LIST(gDisplayList, gRenderModeInitList);
    SET_DEPTH_IMAGE(gDisplayList, addressToPhysical(gDepthImage));
    renderEmitViewState();
}

/* Clears the depth buffer and, unless skipClear is set, the picture: with the background color in 16-bit mode, else
 * black. */
void renderClearBuffers(int skipClear)
{
    unsigned int fillColor;
    int i;
    short rgb[3];

    PIPE_SYNC(gDisplayList);
    SET_OTHER_MODE(gDisplayList, CYCLE_TYPE, CYCLE_FILL);
    SET_COLOR_IMAGE(gDisplayList, G_IM_FMT_RGBA, G_IM_SIZ_16b,
                    gScreenModes[gScreenMode].width, addressToPhysical(gDepthImage));
    SET_FILL_COLOR(gDisplayList, 0xFFFCFFFC); /* two copies of the depth clear value 0xFFFC */
    FILL_RECTANGLE(gDisplayList,
                   gScreenModes[gScreenMode].width - 1,
                   gScreenModes[gScreenMode].height - 1);
    PIPE_SYNC(gDisplayList);
    SET_COLOR_IMAGE(gDisplayList, G_IM_FMT_RGBA,
                    gScreenModes[gScreenMode].depth == 32 ? G_IM_SIZ_32b : G_IM_SIZ_16b,
                    gScreenModes[gScreenMode].width, addressToPhysical(gFrameBuffer));
    if (skipClear == 0) {
        if (gScreenModes[gScreenMode].depth == 16) {
            for (i = 0; i < 3; i++) {
                rgb[i] = gBackgroundColor[i] + 4;
                if (rgb[i] >= 256) {
                    rgb[i] = 255;
                }
            }
            fillColor = (PACK_RGBA5551(rgb[0], rgb[1], rgb[2], 1) << 16) |
                        PACK_RGBA5551(rgb[0], rgb[1], rgb[2], 1);
        } else {
            fillColor = 0xFF;
        }
        SET_FILL_COLOR(gDisplayList, fillColor);
        FILL_RECTANGLE(gDisplayList,
                       gScreenModes[gScreenMode].width - 1,
                       gScreenModes[gScreenMode].height - 1);
        PIPE_SYNC(gDisplayList);
    }
    SET_OTHER_MODE(gDisplayList, CYCLE_TYPE, CYCLE_1);
}

/* Terminates the display list, flushes dynamic buffers, submits the graphics task and optionally waits. */
void renderSubmitList(short keepMicrocode, int wait)
{
    Gfx *lastFirst = &gRenderBanks[0].glist[9999];
    Gfx *lastSecond = &gRenderBanks[1].glist[9999];

    FULL_SYNC(gDisplayList);
    END_LIST(gDisplayList);
    cacheWriteBackAllData();
    /* guess: check whether either list reached its last slot. */
    if (lastFirst->w0 != 0 || lastFirst->w1 != 0 || lastSecond->w0 != 0 || lastSecond->w1 != 0) {
        lastFirst->w0 = 0;
        lastFirst->w1 = 0;
        lastSecond->w0 = 0;
        lastSecond->w1 = 0;
    }
    gGraphicsTask->inputSize = (gDisplayList - gRenderBank->glist) * sizeof(Gfx);
    cacheWriteBackData(gRenderBanks, sizeof(gRenderBanks));
    renderSetupTask(keepMicrocode);
    if (wait != 0) {
        schedulerPoll();
        if (gSignalProcessorClaimed == 0 || gDisplayProcessorClaimed == 0) {
            gSignalProcessorClaimed = 1;
            gDisplayProcessorClaimed = 1;
        }
    }
    schedulerStartGraphics();
    if (wait != 0) {
        signalProcessorClaim();
        displayProcessorClaim();
    }
    cacheWriteBackAllData();
}

/* Prepares buffers, clears screen, draws starfield, scene and overlays, and submits the frame. */
void renderFrameStart(void)
{
    int clear;
    int skipClear;
    int start;

    frameSelectBuffers();
    renderPackView();
    renderBeginList();
    clear = 0;
    if (gLevelState.drawFlags & DRAW_BACKGROUND) {
        clear = 1;
    }
    if (gOrbitCameraOn != 0) {
        clear = 1;
    }
    skipClear = !clear;
    renderClearBuffers(skipClear);
    renderSubmitList(0, 1);
    if (gLevelState.drawFlags & DRAW_STARS) {
        start = counterRead();
        starsDraw(&gView, gFrameBuffer);
        gStarDrawCycles = counterRead() - start;
    }
    renderBeginList();
    renderDrawScene();
    renderSubmitList(0, 0);
    gRenderTaskAwaited = 0;
}

/* Waits for the submitted graphics task to finish, runs optional extra pass and swaps framebuffers. */
void renderFrameFinish(void)
{
    if (gSignalProcessorClaimed != 0 || gDisplayProcessorClaimed != 0) {
        gGraphicsBusy = 1;
    } else {
        gGraphicsBusy = 0;
    }
    if (gRenderTaskAwaited == 0) {
        signalProcessorClaim();
        gRenderTaskAwaited = 1;
    }
    displayProcessorClaim();
    if (gLevelState.drawFlags & DRAW_EXTRA_PASS) {
        renderBeginList();
        renderExtraPass();
        renderSubmitList(1, 1);
    }
    frameSwapBuffers();
}

/* Chooses the order in which the areas are drawn: 3 for this one, 2 for its children, 1 for their children. The highest
 * comes first. Before that, only the areas in the list ITEM_NEIGHBORS lose the layer that they had. */
void areaSetDrawLayers(Area *area)
{
    Area **neighbors;
    DrawNode *node;
    Area *child;
    int count;
    int subCount;
    int i;
    int j;

    if (area == 0) {
        return;
    }
    neighbors = (Area **)areaGetItem(area, ITEM_NEIGHBORS);
    if (neighbors != 0) {
        for (i = 0; neighbors[i] != 0; i++) {
            node = (DrawNode *)areaGetItem(neighbors[i], ITEM_SCENERY);
            if (node != 0) {
                node->flags &= ~NODE_LAYER_MASK;
            }
        }
    }
    node = (DrawNode *)areaGetItem(area, ITEM_SCENERY);
    if (node != 0) {
        node->flags |= NODE_LAYER_BITS(3);
    }
    count = areaCountChildren(area);
    for (i = 0; i < count; i++) {
        child = areaGetChild(area, i);
        node = (DrawNode *)areaGetItem(child, ITEM_SCENERY);
        if (node != 0 && NODE_LAYER(node) == 0) {
            node->flags |= NODE_LAYER_BITS(2);
            subCount = areaCountChildren(child);
            for (j = 0; j < subCount; j++) {
                node = (DrawNode *)areaGetItem(areaGetChild(child, j), ITEM_SCENERY);
                if (node != 0 && NODE_LAYER(node) == 0) {
                    node->flags |= NODE_LAYER_BITS(1);
                }
            }
        }
    }
}

#define G_VTX 0x04
#define G_POPMTX 0xBD
#define G_CULLDL 0xBE
#define G_MTX_PUSH 0x04             /* multiplies the matrix on top of the stack and keeps the old one */
#define G_DL_NOPUSH 0x01

#define ALL_GEOMETRY_MODES \
 (G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_FRONT | G_CULL_BACK \
  | G_FOG | G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR)

#define PUSH_MATRIX(list, matrix) LOAD_MATRIX(list, matrix, G_MTX_PUSH)
#define POP_MATRIX(list) COMMAND(list, FIELD(G_POPMTX, 24, 8), 0)
#define LOAD_VERTICES(list, vertices, count) \
 COMMAND(list, FIELD(G_VTX, 24, 8) | FIELD(count, 9, 7) | FIELD(sizeof(Vertex) * (count) - 1, 0, 9), \
         (unsigned int)(vertices))
/* Ends the list if none of the vertices is in view. */
#define CULL_VERTICES(list, count) COMMAND(list, FIELD(G_CULLDL, 24, 8), (count) * 40)
#define SET_GEOMETRY_MODE(list, mode) COMMAND(list, FIELD(G_SETGEOMETRYMODE, 24, 8), mode)
#define CLEAR_GEOMETRY_MODE(list, mode) COMMAND(list, FIELD(G_CLEARGEOMETRYMODE, 24, 8), mode)
#define SET_TILE_AREA(list, left, top, right, bottom) \
 COMMAND(list, FIELD(G_SETTILESIZE, 24, 8) | FIELD(left, 12, 12) | FIELD(top, 0, 12), \
 FIELD(right, 12, 12) | FIELD(bottom, 0, 12))

#define CORNER_COUNT 8
#define MAX_DEPTH 10                /* of the matrix stack */
#define NO_MODE (-1)

/* Additional DrawNode.flags bits (see object.h for visibility, dirty and layer bits) */
#define NODE_STARTS_PUSHED 0x80     /* the finished list expects the scale matrix on the stack */
#define NODE_ENDS_PUSHED 0x40       /* and leaves it there */
#define NODE_KEEP_LIST 0x20         /* the list can be called again in the same frame */
#define NODE_SORTED 0x10            /* draws the children by their layer, 3 first */

/* Which list of a row in gMaterialLists */
#define SETUP_FOG 1
#define SETUP_SECOND 2              /* alternate setup when antialiasing is off */

typedef struct TransformNode {
    unsigned short type;            /* 0x00, NODE_TRANSFORM or NODE_MOVING */
    unsigned short flags;           /* 0x02 */
    int frame;                      /* 0x04 */
    Gfx *list;                      /* 0x08 */
    int count;                      /* 0x0C */
    struct Node **children;         /* 0x10 */
    Mat4x3 transform;               /* 0x14, row 3 is the translation */
    int matrix;                     /* 0x44, handle for matrixGetMoving and matrixGetStatic */
} TransformNode;

/* Primitive color alone */
#define COMBINE_PLAIN(list) \
 SET_COMBINE(list, ZERO, ZERO, ZERO, PRIMITIVE, ZERO, ZERO, ZERO, PRIMITIVE, \
 ZERO, ZERO, ZERO, PRIMITIVE, ZERO, ZERO, ZERO, PRIMITIVE)
/* Primitive color, but alpha times that of the texture */
#define COMBINE_COLOR(list) \
 SET_COMBINE(list, ZERO, ZERO, ZERO, PRIMITIVE, TEXEL0, ZERO, PRIMITIVE, ZERO, \
 ZERO, ZERO, ZERO, PRIMITIVE, TEXEL0, ZERO, PRIMITIVE, ZERO)
#define PLAIN_RENDER_MODE (BLEND_WITH_MEMORY | BLEND_WITH_MEMORY_SECOND | FORCE_BL | CVG_DST_FULL | IM_RD)

/* Yellow for meshes without collision indices, otherwise green scaled in alpha by matrix stack depth */
#define SET_PLAIN_COLOR(list, part) \
 CALL_LIST(list, gMaterialLists[MATERIAL_SHADED][setup]); \
 CALL_LIST(list, gRenderNoTextureList); \
 COMBINE_PLAIN(list); \
 if ((part)->indices == 0) { \
 SET_PRIM_COLOR(list, 255, 255, 0, 255); \
 } else if (gRenderMatrixDepth >= 2) { \
 SET_PRIM_COLOR(list, 0, 255, 0, 255); \
 } else if (gRenderMatrixDepth > 0) { \
 SET_PRIM_COLOR(list, 0, 255, 0, 128); \
 } else { \
 SET_PRIM_COLOR(list, 0, 255, 0, 64); \
 } \
 SET_RENDER_MODE(list, PLAIN_RENDER_MODE)

#define IS_VISIBLE(node) ((node) != 0 && ((node)->flags & NODE_VISIBLE))

/* guess: do and while (0). The original has a block boundary after the condition of the second one. */
#define NEED_SCALE_MATRIX() \
 do { \
 if (gRenderScalePushed == 0) { \
 PUSH_MATRIX(gDisplayList, gRenderScaleMatrix); \
 } \
 } while (0)
#define DROP_SCALE_MATRIX() \
 do { \
 if (gRenderScalePushed != 0) { \
 POP_MATRIX(gDisplayList); \
 } \
 } while (0)

/* Draws the children one after the other. guess: its own child, only the size of the stack frame shows it. */
#define DRAW_CHILDREN(node, i, count) \
 for (i = 0; i < count; i++) { \
 DrawNode *child = (DrawNode *)nodeGetChild((Node *)(node), i); \
 if (IS_VISIBLE(child)) { \
 renderDrawNode(child); \
 } \
 }

/* Draws a node with all that belongs to it. The commands of some nodes are kept and used again in the same frame. */
void renderDrawNode(DrawNode *node)
{
    /* guess: the order and number of the locals, from their places in the stack frame */
    int i;
    int count;
    DrawNode *child;
    int type;
    int tooDeep;
    short *matrix;
    Mesh *part;
    Gfx *list;
    int mode;
    int setup;
    DrawNode *mesh;
    int flags;
    int inside;
    Gfx *skip;

    if (node == 0 || (node->flags & NODE_VISIBLE) == 0) {
        return;
    }
    type = nodeGetType((Node *)node);
    /* Replay a saved list with the mesh scale it expected on entry. */
    if (gFrameNumber == node->frame) {
        if (node->flags & NODE_STARTS_PUSHED) {
            NEED_SCALE_MATRIX();
        } else {
            DROP_SCALE_MATRIX();
        }
        CALL_LIST(gDisplayList, node->list);
        gRenderGeometryMode = NO_MODE;
        if (node->flags & NODE_ENDS_PUSHED) {
            gRenderScalePushed = 1;
        } else {
            gRenderScalePushed = 0;
        }
        return;
    }

    /* Reserve a branch past the inline list so it runs only once per call. */
    if ((node->flags & NODE_KEEP_LIST) || type == NODE_MESHES) {
        if (gRenderScalePushed != 0) {
            node->flags |= NODE_STARTS_PUSHED;
        } else {
            node->flags &= ~NODE_STARTS_PUSHED;
        }
        gRenderGeometryMode = NO_MODE;
        node->frame = gFrameNumber;
        node->list = gDisplayList + 2;
        CALL_LIST(gDisplayList, node->list);
        skip = gDisplayList++;
    }
    switch (type) {
    case NODE_MOVING:
        /* Refresh the moving transform in this frame's bank before drawing its children. */
        if (gRenderScalePushed != 0) {
            POP_MATRIX(gDisplayList);
            gRenderScalePushed = 0;
        }
        matrix = matrixGetMoving(((TransformNode *)node)->matrix);
        if (node->flags & NODE_TRANSFORM_CHANGED) {
            transformToFixed(matrix, ((TransformNode *)node)->transform);
            if (gRenderBankIndex != 0) {
                node->flags &= ~NODE_DIRTY_BANK_1;
            } else {
                node->flags &= ~NODE_DIRTY_BANK_0;
            }
        }
        gRenderMatrixDepth++;
        if (gRenderMatrixDepth >= MAX_DEPTH) {
            tooDeep = 1;
        } else {
            tooDeep = 0;
            PUSH_MATRIX(gDisplayList, matrix);
        }
        count = nodeCountChildren((Node *)node);
        DRAW_CHILDREN(node, i, count);
        if (gRenderScalePushed != 0) {
            POP_MATRIX(gDisplayList);
            gRenderScalePushed = 0;
        }
        if (!tooDeep) {
            POP_MATRIX(gDisplayList);
        }
        gRenderMatrixDepth--;
        break;
    case NODE_TRANSFORM:
        /* Static nodes share a matrix across banks and use only one dirty bit. */
        if (gRenderScalePushed != 0) {
            POP_MATRIX(gDisplayList);
            gRenderScalePushed = 0;
        }
        matrix = matrixGetStatic(((TransformNode *)node)->matrix);
        if (node->flags & NODE_DIRTY_BANK_1) {
            transformToFixed(matrix, ((TransformNode *)node)->transform);
            node->flags &= ~NODE_DIRTY_BANK_1;
        }
        gRenderMatrixDepth++;
        if (gRenderMatrixDepth >= MAX_DEPTH) {
            tooDeep = 1;
        } else {
            tooDeep = 0;
            PUSH_MATRIX(gDisplayList, matrix);
        }
        count = nodeCountChildren((Node *)node);
        DRAW_CHILDREN(node, i, count);
        if (gRenderScalePushed != 0) {
            POP_MATRIX(gDisplayList);
            gRenderScalePushed = 0;
        }
        if (!tooDeep) {
            POP_MATRIX(gDisplayList);
        }
        gRenderMatrixDepth--;
        break;
    case NODE_CHOICE:
        count = nodeCountChildren((Node *)node);
        i = ((Node *)node)->state.selected;
        /* guess: a variable for the condition, only the size of the stack frame shows it */
        inside = (i >= 0) & (i < count);
        if (inside) {
            child = (DrawNode *)nodeGetChild((Node *)node, i);
            if (IS_VISIBLE(child)) {
                renderDrawNode(child);
            }
        }
        break;
    case NODE_GROUP:
        /* Sorted groups visit higher layers first and keep child order within each layer. */
        if (node->flags & NODE_SORTED) {
            count = nodeCountChildren((Node *)node);
            for (i = 0; i < count; i++) {
                child = (DrawNode *)nodeGetChild((Node *)node, i);
                if (IS_VISIBLE(child) && NODE_LAYER(child) == 3) {
                    renderDrawNode(child);
                }
            }
            for (i = 0; i < count; i++) {
                child = (DrawNode *)nodeGetChild((Node *)node, i);
                if (IS_VISIBLE(child) && NODE_LAYER(child) == 2) {
                    renderDrawNode(child);
                }
            }
            for (i = 0; i < count; i++) {
                child = (DrawNode *)nodeGetChild((Node *)node, i);
                if (IS_VISIBLE(child) && NODE_LAYER(child) == 1) {
                    renderDrawNode(child);
                }
            }
            for (i = 0; i < count; i++) {
                child = (DrawNode *)nodeGetChild((Node *)node, i);
                if (IS_VISIBLE(child) && NODE_LAYER(child) == 0) {
                    renderDrawNode(child);
                }
            }
        } else {
            count = nodeCountChildren((Node *)node);
            DRAW_CHILDREN(node, i, count);
        }
        break;
    case NODE_MESHES:
        mesh = node;        /* guess: a second local holds the mesh node in this case */
        /* The bounding box and the mesh share the same one-eighth scale. */
        if (gRenderScalePushed == 0) {
            PUSH_MATRIX(gDisplayList, gRenderScaleMatrix);
            gRenderScalePushed = 1;
        }
        LOAD_VERTICES(gDisplayList, mesh->corners, CORNER_COUNT);
        CULL_VERTICES(gDisplayList, CORNER_COUNT);
        gRenderTexture = (Texture *)-1;
        for (i = 0; i < mesh->count; i++) {
            part = mesh->parts[i];
            list = part->list;
            /* Derive geometry modes from the surface, then send them only when they change. */
            mode = G_CULL_BACK | G_SHADING_SMOOTH | G_SHADE | G_ZBUFFER;
            setup = 0;
            if (part->surface != 0) {
                flags = part->surface->flags;
                if ((flags & SURFACE_FOG) && gNoFog == 0 && gFogFar > 0) {
                    mode |= G_FOG;
                } else {
                    mode &= ~G_FOG;
                }
                if ((flags & SURFACE_LIT) && gNoLighting == 0) {
                    mode |= G_LIGHTING;
                } else {
                    mode &= ~G_LIGHTING;
                }
                if (flags & SURFACE_SMOOTH) {
                    mode |= G_SHADING_SMOOTH;
                } else {
                    mode &= ~G_SHADING_SMOOTH;
                }
                if (!(flags & SURFACE_TWO_SIDED)) {
                    mode |= G_CULL_BACK;
                } else {
                    mode &= ~G_CULL_BACK;
                }
                if (flags & SURFACE_TEXTURE_GEN) {
                    mode |= G_TEXTURE_GEN;
                } else {
                    mode &= ~G_TEXTURE_GEN;
                }
                if (flags & SURFACE_TEXTURE_GEN_LINEAR) {
                    mode |= G_TEXTURE_GEN_LINEAR;
                } else {
                    mode &= ~G_TEXTURE_GEN_LINEAR;
                }
            }
            if (gRenderGeometryMode == NO_MODE || mode != gRenderGeometryMode) {
                PIPE_SYNC(gDisplayList);
                SET_GEOMETRY_MODE(gDisplayList, mode & ALL_GEOMETRY_MODES);
                CLEAR_GEOMETRY_MODE(gDisplayList, ~mode & ALL_GEOMETRY_MODES);
            }

            /* Choose the material variant and reuse the previous texture setup when possible. */
            if ((mode & G_FOG) && gOrbitCameraOn == 0) {
                setup = SETUP_FOG;
            }
            if (gAntialiasing == 0) {
                setup |= SETUP_SECOND;
            }
            if (gNoTextures == 0 && part->surface != 0 && part->surface->texture != 0) {
                if (gRenderTexture != part->surface->texture) {
                    gRenderTexture = part->surface->texture;
                    if (gOrbitCameraOn != 0) {
                        SET_PLAIN_COLOR(gDisplayList, part);
                        if (gRenderTexture->kind == MATERIAL_TRANSLUCENT) {
                            list = 0;
                        }
                    } else if (part->surface->flags & SURFACE_COLOR) {
                        CALL_LIST(gDisplayList, gMaterialLists[gRenderTexture->kind][setup]);
                        CALL_LIST(gDisplayList, gRenderTexture->load);
                        if (part->surface->flags & SURFACE_COLOR_TIMES_TEXTURE) {
                            SET_COMBINE_PRODUCT(gDisplayList, TEXEL0, PRIMITIVE);
                        }
                        if (!(part->surface->flags & SURFACE_COLOR_TIMES_TEXTURE)) {
                            COMBINE_COLOR(gDisplayList);
                        }
                        SET_PRIM_COLOR(gDisplayList, (part->surface->s >> 8) & 0xFF, part->surface->s & 0xFF,
                                       (part->surface->t >> 8) & 0xFF, part->surface->t & 0xFF);
                    } else if (gRenderTexture->load != 0) {
                        CALL_LIST(gDisplayList, gMaterialLists[gRenderTexture->kind][setup]);
                        CALL_LIST(gDisplayList, gRenderTexture->load);
                    } else {
                        CALL_LIST(gDisplayList, gMaterialLists[MATERIAL_SHADED][setup]);
                        CALL_LIST(gDisplayList, gRenderNoTextureList);
                    }
                } else {
                    PIPE_SYNC(gDisplayList);
                }
                /* Scrolling can change the tile even when two parts share a texture. */
                if ((part->surface->flags & SURFACE_SCROLLS) && gOrbitCameraOn == 0) {
                    SET_TILE_AREA(gDisplayList, part->surface->s, part->surface->t,
                                  part->surface->s + gRenderTexture->width, part->surface->t + gRenderTexture->height);
                }
            } else if (gOrbitCameraOn != 0) {
                SET_PLAIN_COLOR(gDisplayList, part);
            } else {
                CALL_LIST(gDisplayList, gMaterialLists[MATERIAL_SHADED][setup]);
                CALL_LIST(gDisplayList, gRenderNoTextureList);
            }
            if (list != 0) {
                CALL_LIST(gDisplayList, list);
            }
            gRenderGeometryMode = mode;
        }
        break;
    }

    /* Patch the return path to skip the saved list and remember the scale it leaves on the stack. */
    if ((node->flags & NODE_KEEP_LIST) || type == NODE_MESHES) {
        END_LIST(gDisplayList);
        skip->w0 = FIELD(G_DL, 24, 8) | FIELD(G_DL_NOPUSH, 16, 8);
        skip->w1 = (unsigned int)gDisplayList;
        if (gRenderScalePushed != 0) {
            node->flags |= NODE_ENDS_PUSHED;
        } else {
            node->flags &= ~NODE_ENDS_PUSHED;
        }
    }
}

/* Draws the whole scene, beginning at its root, and removes the scale that the last mesh can leave on the stack. */
void renderDrawTree(void)
{
    gRenderScalePushed = 0;
    gRenderMatrixDepth = 0;
    renderDrawNode(gSceneRoot);
    if (gRenderScalePushed != 0) {
        POP_MATRIX(gDisplayList);
        gRenderScalePushed = 0;
    }
}

/* Areas of the screen to fill and the place of the ground. */

#define FILL_RENDER_MODE \
 (BLEND_NOTHING | BLEND_WITH_MEMORY | BLEND_WITH_MEMORY_SECOND | FORCE_BL | CVG_DST_FULL | IM_RD)

/* Pixels. With CYCLE_1 the right column and the bottom row do not belong to the area. */
#define FILL_AREA(list, left, top, right, bottom) \
 COMMAND(list, FIELD(G_FILLRECT, 24, 8) | FIELD(right, 14, 10) | FIELD(bottom, 2, 10), \
 FIELD(left, 14, 10) | FIELD(top, 2, 10))

/* Notes an area of the screen, one pixel larger on each side. */
void renderAddScreenArea(short left, short top, short right, short bottom)
{
    if (gScreenAreaCount < AREA_LIMIT) {
        left--;
        top--;
        right++;
        bottom++;
        if (left < 0) {
            left = 0;
        }
        if (top < 0) {
            top = 0;
        }
        if (right > gScreenModes[gScreenMode].width - 1) {
            right = gScreenModes[gScreenMode].width - 1;
        }
        if (bottom > gScreenModes[gScreenMode].height - 1) {
            bottom = gScreenModes[gScreenMode].height - 1;
        }
        if (left < right && top < bottom) {
            gScreenAreas[gScreenAreaCount].left = left;
            gScreenAreas[gScreenAreaCount].top = top;
            gScreenAreas[gScreenAreaCount].right = right;
            gScreenAreas[gScreenAreaCount].bottom = bottom;
            gScreenAreaCount++;
        }
    }
}

/* Draws the areas and forgets them. */
void renderDrawScreenAreas(void)
{
    unsigned int i;

    if (gScreenAreaCount > 0) {
        PIPE_SYNC(gDisplayList);
        SET_OTHER_MODE(gDisplayList, CYCLE_TYPE, CYCLE_1);
        SET_RENDER_MODE(gDisplayList, FILL_RENDER_MODE);
        for (i = 0; i < gScreenAreaCount; i++) {
            FILL_AREA(gDisplayList, gScreenAreas[i].left - 1, gScreenAreas[i].top - 1,
                           gScreenAreas[i].right + 1, gScreenAreas[i].bottom + 1);
        }
        PIPE_SYNC(gDisplayList);
        PIPE_SYNC(gDisplayList);
        gScreenAreaCount = 0;
    }
}

void groundResetGrid(void)
{
    gGroundGridPosition[0] = gGroundGridPosition[1] = 0;
}

/* Mesh coordinates are scaled by one eighth on the matrix stack. */
#define GRID_TO_VERTEX(x) do { (x) *= 8; } while (0)

/* Moves all vertices of a node by as much as the ground lies behind its last place. */
void groundShiftNode(DrawNode *node, short last[2])
{
    Vertex *vertex;
    Gfx *list;                  /* reused for the bounding box corners */
    int dx = last[0] - gGroundGridPosition[0];
    int dy = last[1] - gGroundGridPosition[1];
    int i;
    int j;
    int count;

    if (dx != 0 || dy != 0) {
        if (gRenderTaskAwaited == 0) {
            signalProcessorClaim();
            gRenderTaskAwaited = 1;
        }
        if (nodeGetType((Node *)node) == NODE_MESHES) {
            last[0] = gGroundGridPosition[0];
            last[1] = gGroundGridPosition[1];
            GRID_TO_VERTEX(dx);
            GRID_TO_VERTEX(dy);
            list = (Gfx *)node->corners;
            count = CORNER_COUNT;
            j = 0;
            if (list != 0) {
                vertex = (Vertex *)list;
                while (j < count) {
                    vertex->x += dx;
                    vertex->y += dy;
                    j++;
                    vertex++;
                }
            }
            for (i = 0; i < node->count; i++) {
                if (node->parts[i] != 0 && (list = node->parts[i]->list) != 0) {
                    vertex = PART_VERTICES(list);
                    count = PART_VERTEX_COUNT(list);
                    for (j = 0; j < count; j++, vertex++) {
                        vertex->x += dx;
                        vertex->y += dy;
                    }
                }
            }
        }
    }
}


#define GRID_SIZE 100

/*
 * Flickers vertex colors red/orange (used on exploding Skyhook tunnel parts). With SHAKE_VERTICES each
 * vertex takes an offset from the previous vertex, or from itself for the first vertex.
 */
void nodeDisturbVertices(DrawNode *node, int flags)
{
    int i;
    int j;
    int count;
    int flash;
    int red;
    double x;                   /* guess: these three, only the size of the stack frame shows them */
    double y;
    double z;
    Vertex *vertex;
    Gfx *list;

    while (nodeGetType((Node *)node) != NODE_MESHES) {
        if (nodeCountChildren((Node *)node) > 0) {
            node = (DrawNode *)nodeGetChild((Node *)node, 0);
        } else {
            return;
        }
    }
    if (gRenderTaskAwaited == 0) {
        signalProcessorClaim();
        gRenderTaskAwaited = 1;
    }
    if (nodeGetType((Node *)node) == NODE_MESHES) {
        if ((randomNumber() & 0xFF) < 240) {
            flash = 0;
        } else {
            flash = 255;
        }
        for (i = 0; i < node->count; i++) {
            if (node->parts[i] != 0 && (list = node->parts[i]->list) != 0) {
                vertex = PART_VERTICES(list);
                count = PART_VERTEX_COUNT(list);
                for (j = 0; j < count; j++) {
                    if (flags & SHAKE_VERTICES) {
                        if (j == 0) {
                            x = vertex->x;
                            vertex->x += x * 0.1;
                            y = vertex->y;
                            vertex->y += y * 0.1;
                            z = vertex->z;
                            vertex->z += z * 0.05;
                        } else {
                            vertex->x += vertex[-1].x * 0.1;
                            vertex->y += vertex[-1].y * 0.1;
                            vertex->z += vertex[-1].z * 0.05;
                        }
                    }
                    red = randomNumber() & 0xFF;
                    if (red < flash) {
                        red = flash;
                    }
                    vertex->redGreen = red << 8 | flash >> 1;
                    vertex->blueAlpha = 255;
                    vertex++;
                }
            }
        }
    }
}

/* Puts the ground at the nearest point of its grid. Below -GRID_SIZE / 2 it takes the next one toward zero. */
void groundMoveTo(const Area *area, const Vec3 position)
{
    Mat4 matrix;
    short last[2];

    if (gGroundNode == 0) {
        gGroundGridPosition[0] = gGroundGridPosition[1] = 0;
    } else {
        last[0] = gGroundGridPosition[0];
        last[1] = gGroundGridPosition[1];
        if (area) {
            gGroundGridPosition[0] = position[0];
            gGroundGridPosition[1] = position[1];
            gGroundGridPosition[0] = (gGroundGridPosition[0] + GRID_SIZE / 2) / GRID_SIZE * GRID_SIZE;
            gGroundGridPosition[1] = (gGroundGridPosition[1] + GRID_SIZE / 2) / GRID_SIZE * GRID_SIZE;
        }
        mat4Translation(matrix, gGroundGridPosition[0], gGroundGridPosition[1], 0.0f);
        nodeSetMatrix((Node *)gGroundNode, matrix);
        if (gGroundGridPosition[0] != last[0] || gGroundGridPosition[1] != last[1]) {
            gRefreshAreas = 1;
        }
    }
}
