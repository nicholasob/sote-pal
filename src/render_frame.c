#include "view_setup.h"
#include "render.h"
#include "node_state.h"
#include "vector.h"
#include "actor_update.h"
#include "overlay.h"
#include "sound_driver.h"
#include "os/processor.h"
#include "os/video.h"
#include "frame_time.h"
#include "viewport.h"
#include "display_init.h"
#include "area.h"
#include "render_nodes.h"
#include "materials.h"
#include "transform.h"

/* guess: view transforms, display setup, frame submission and drawing
 * are one file. The constants for the areas begin inside the final
 * alignment unit of the view code. See docs/facts.md for other cuts. */

extern short D_800D1390;        /* the camera is turned by hand, see camera.c */
extern float D_80112D0C;        /* its distance */
extern struct DrawNode *D_8013E4FC;
extern unsigned char D_800CEE60[]; /* guess: rspbootTextStart */
extern unsigned char D_800CEF30_rspBootEnd[]; /* guess: rspbootTextEnd */
extern unsigned char D_800CEF30_graphicsStart[]; /* guess: gspFast3DTextStart (same address 0x800CEF30 as rspbootTextEnd) */
extern unsigned char D_800EF240[]; /* guess: gspFast3DDataStart */
extern float D_800DDE38;

void func_800BD6D4(void);
void func_800BD864(void);
extern unsigned int func_800BEBC0(void *addr);
extern unsigned char D_800D5B4C;    /* no textures */

/* Each kind has four lists. Bit zero requests fog. Bit one selects the
 * alternate render mode, usually without antialiasing. Even identical
 * settings have separate addresses in the table. guess: material names. */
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
Gfx *D_800E8E30[14][4] = {
    SETUPS(shaded),      SETUPS(textured),    SETUPS(translucent),
    SETUPS(mipmap),      SETUPS(mipmapAlpha), SETUPS(mipmapEdge),
    SETUPS(indexed),     SETUPS(indexedDecal), SETUPS(indexedEdge),
    SETUPS(indexedLayer), SETUPS(indexedAlt), SETUPS(blueEdge),
    SETUPS(masked),       SETUPS(unshaded)
};

/* Only the first of the two directions below reaches the light packet. */

Lights1 D_800E8F10 = {
    { { 128, 128, 128 }, 0, { 128, 128, 128 }, 0 },
    { { { 0, 0, 0 }, 0, { 0, 0, 0 }, 0, { 0, 100, -20 }, { 0 } } }
};
int D_800E8F28 = 1;
short D_800E8F2C[4] = { 255, 255, 255, 255 };
short D_800E8F34[3] = { 0, 0, 0 };
/* guess: four unused color shorts follow the three diffuse channels
 * and their alignment. Two zero words give the same bytes. */
short D_800E8F3C[4] = { 0, 0, 0, 0 };

/* guess: two initial directions. Only the first is sent to the light. */
LightDirection D_800E8F44 = { { { 0, 0, 120 }, { 0, 0, 120 } } };
short D_800E8F50[4] = { 0, 0, 0, 1 };
short D_800E8F58 = -1;
short D_800E8F5C = -1;

/* guess: these initial display lists and the SP task belong to the same unit.
 * The viewport spans 320 by 240 pixels until screen_size.c changes it. */
Viewport D_800E8F60 = {
    { 320 * 2, 240 * 2, 0x1FF, 0 },
    { 320 * 2, 240 * 2, 0x1FF, 0 }
};

Gfx D_800E8F70[4] = {
    GFX_SET_GEOMETRY_MODE(G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK),
    GFX_CLEAR_GEOMETRY_MODE(G_CULL_FRONT | G_FOG | G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR),
    GFX_TEXTURE(0, 0, 0, G_TX_RENDERTILE, 0),
    GFX_END_LIST()
};

Gfx D_800E8F90[16] = {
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

Gfx D_800E9010[5] = {
    GFX_OTHER_MODE_H(TLUT_MODE, TLUT_NONE),
    GFX_OTHER_MODE_H(TEXTURE_DETAIL, TEXTURE_DETAIL_CLAMP),
    GFX_OTHER_MODE_H(TEXTURE_LOD, TEXTURE_LOD_TILE),
    GFX_TEXTURE(0, 0, 0, G_TX_RENDERTILE, 0),
    GFX_END_LIST()
};

/* The task descriptor gives the two buffer sizes and both ends of the FIFO. */
unsigned char D_801900E0[0x400];
unsigned char D_801904E0[0x4000];
View D_801944E0;
float D_801945F4;
Gfx *D_801945F8;
/* guess: one unused word between the list cursor and the fog color. */
unsigned char D_801945FC[4];
short D_80194600[3];
int D_80194608;
int D_8019460C;
SpTask *D_80194610;
struct Texture *D_80194614;

typedef struct ScreenArea {
    short left;
    short top;
    short right;
    short bottom;
} ScreenArea;

#define AREA_LIMIT 31

/* guess: 32 slots with the last unused, then eight bytes of IDO
 * alignment before the yield buffer. The writer stops at 31. */
ScreenArea D_80194618[32];

extern unsigned char D_80194720[0xC00];

/* func_800BB670 supplies the microcode and the input display list. */
SpTask D_800E9038 = {
    1, TASK_DP_WAIT,
    0, 0,
    0, 0x1000,
    0, 0x800,
    D_801900E0, sizeof(D_801900E0),
    D_801904E0, &D_801944E0,
    0, 0,
    D_80194720, sizeof(D_80194720)
};

/* Scale the three axes by one eighth. Integer halves come first. */
#define EIGHTH (65536 / 8)
FixedMat4 D_800E9078 = {
    { 0, 0, 0, 0 },
    { 0, 0, 0, 1 },
    { EIGHTH << 16, 0, EIGHTH, 0 },
    { 0, EIGHTH << 16, 0, 0 }
};
short D_800E90B8 = 0;
short D_800E90BC = 0;
short D_800E90C0 = 0;        /* number of areas */
int D_800E90C4 = 0;
short D_800E90C8[2] = { 0, 0 };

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

int func_800265E4(void);
void func_8000A370(ViewTransform *output);
void func_800210E0(void);
/* guess: correction of the picture for the shape of the pixels. */
float func_800BAE60(void)
{
    return 1.0f;
}

/* Prepares the view and the graphics task once at the start. */
void func_800BAE70(void)
{
    FixedMat4 projection;

    D_8013E4E8 = 0;
    D_8013E4E9 = 0;
    D_801945F4 = 0.0f;
    MAT4_IDENTITY(D_801944E0.transform.parent);
    MAT4_IDENTITY(D_801944E0.transform.view);
    D_801944E0.fieldOfView = 67.5f;
    D_801944E0.aspect = 4.0f / 3.0f;
    D_801944E0.near = 1;
    D_801944E0.far = 5000.0f;
    D_801944E0.fieldOfView = func_800BAE60() * D_801944E0.fieldOfView;
    D_801944E0.aspect = D_801944E0.aspect / func_800BAE60();
    func_800C1F60(projection, &D_801944E0.wScale, D_801944E0.fieldOfView, D_801944E0.aspect,
                  D_801944E0.near, D_801944E0.far, 1.0f);
    func_800BB3F0(D_801944E0.projection, (short *)projection);
    func_800210E0();
    D_80194610 = &D_800E9038;
}

struct DrawNode *func_800BAFF0(void)
{
    return D_8013E4FC;
}

/* Changes the projection. A value that is not positive keeps the old one. */
void func_800BAFFC(float fieldOfView, float aspect, float near, float far)
{
    FixedMat4 projection;
    unsigned short unusedScale;

    if (D_80194608 == 0) {
        if (fieldOfView > 0.0) {
            D_801944E0.fieldOfView = fieldOfView;
        }
        if (aspect > 0.0) {
            D_801944E0.aspect = aspect;
        }
        if (near > 0.0) {
            D_801944E0.near = near;
        }
        if (far > 0.0) {
            D_801944E0.far = far;
        }
        if (fieldOfView > 0.0) {
            D_801944E0.fieldOfView = func_800BAE60() * fieldOfView;
        }
        if (aspect > 0.0) {
            D_801944E0.aspect = aspect / func_800BAE60();
        }
        if (D_800D1390 == 0) {
            /* The scale is for half the depth, the matrix for all of it. */
            func_800C1F60(projection, &D_801944E0.wScale, D_801944E0.fieldOfView, D_801944E0.aspect,
                          D_801944E0.near, D_801944E0.far * 0.5f, 1.0f);
            func_800C1F60(projection, &unusedScale, D_801944E0.fieldOfView, D_801944E0.aspect,
                          D_801944E0.near, D_801944E0.far, 1.0f);
        } else {
            func_800C1F60(projection, &D_801944E0.wScale, 30.0f, D_801944E0.aspect,
                          D_801944E0.near, D_80112D0C + D_801944E0.far, 1.0f);
        }
        func_800BB3F0(D_801944E0.projection, (short *)projection);
    }
}

/* Writes a matrix in the form of the signal processor. */
void func_800BB1F0(short *out, const Mat4 m)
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

/* The same for a turn without a place. Keeps the values in the range of the format and drops tiny ones. */
void func_800BB288(short *out, const Mat3 m)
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
void func_800BB3F0(Mat4 out, short *in)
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

/* guess: left empty, like the next one. Nobody calls them. */
void func_800BB488(int unused0, int unused1, int unused2, int unused3)
{
}

/* guess: it printed a matrix, only the loops are left. */
void func_800BB49C(const Mat4 m)
{
    short row, column;

    for (row = 0; row < 4; row++) {
        for (column = 0; column < 4; column++) {
        }
    }
}

/* Hands the matrices of a view to the frame that is being built. */
void func_800BB4E0(View *view)
{
    Mat4 m;

    func_80010F10(m);
    func_800BB1F0((short *)D_800D5B8C->identity, m);
    func_800BB1F0((short *)D_800D5B8C->view, view->transform.view);
    func_800BB1F0((short *)D_800D5B8C->projection, view->projection);
    mat4Multiply(m, view->transform.view, view->projection);
    func_800BB1F0((short *)D_800D5B8C->viewProjection, m);
    D_800D5B8C->perspNorm = view->wScale;
}

/* Places the view at the camera and notes where that is. */
void func_800BB588(void)
{
    if (!func_800265E4()) {
        func_8000A370(&D_801944E0.transform);
    }
    func_80011810(&D_801944E0.transform, D_80113100.camera.position, D_80113100.camera.angles);
}

void func_800BB5D4(void)
{
    func_800BB4E0(&D_801944E0);
}

void func_800BB5F8(void)
{
    D_800D5B8C = &D_80116FA0[D_8013E4E9];
    D_8013E514 = D_8018D008[D_8013E4E8];
}

void func_800BB648(void)
{
    MOVE_WORD(D_801945F8, G_MW_SEGMENT, 0, 0);
}

void func_800BB670(short flag)
{
    D_80194610->bootCode = D_800CEE60;
    D_80194610->bootCodeSize = (unsigned int)D_800CEF30_rspBootEnd - (unsigned int)D_800CEE60;
    D_80194610->output = D_801904E0;
    D_80194610->outputEnd = &D_801944E0;
    if (flag == 0) {
        D_80194610->code = D_800CEF30_graphicsStart;
        D_80194610->data = D_800EF240;
    }
    D_80194610->input = D_800D5B8C->glist;
}

void func_800BB704(int count)
{
    if (count > 120) {
        count = 120;
    }
    D_800DE124 = count;
}

void func_800BB720(void)
{
    if (D_800DE124 > 0) {
        D_800DE124--;
        func_800C19B0(1);
    } else {
        func_800C19B0(0);
    }
    func_8001C140();
    func_800C1FC0(D_8013E514);
    D_8013E4E8++;
    if (D_8013E4E8 >= 3) {
        D_8013E4E8 = 0;
    }
    D_8013E4E9 = 1 - D_8013E4E9;
    while (func_800C3520() == D_8018D008[D_8013E4E8] ||
           func_800C3560() == D_8018D008[D_8013E4E8]) {
    }
}

void func_800BB848(void)
{
    LOAD_MATRIX(D_801945F8, D_800D5B8C->viewProjection, G_MTX_PROJECTION | G_MTX_LOAD);
    LOAD_MATRIX(D_801945F8, D_800D5B8C->identity, G_MTX_LOAD);
    SET_PERSP_NORM(D_801945F8, D_800D5B8C->perspNorm);
    if (D_800D5B50 == 0) {
        D_800E8F10.a.colc[0] = D_800E8F10.a.col[0] = D_800E8F2C[0];
        D_800E8F10.a.colc[1] = D_800E8F10.a.col[1] = D_800E8F2C[1];
        D_800E8F10.a.colc[2] = D_800E8F10.a.col[2] = D_800E8F2C[2];
        D_800E8F10.l[0].colc[0] = D_800E8F10.l[0].col[0] = D_800E8F34[0];
        D_800E8F10.l[0].colc[1] = D_800E8F10.l[0].col[1] = D_800E8F34[1];
        D_800E8F10.l[0].colc[2] = D_800E8F10.l[0].col[2] = D_800E8F34[2];
        D_800E8F10.l[0].dir[0] = D_800E8F44.axis[0][0];
        D_800E8F10.l[0].dir[1] = D_800E8F44.axis[0][1];
        D_800E8F10.l[0].dir[2] = D_800E8F44.axis[0][2];
        MOVE_WORD(D_801945F8, G_MW_NUMLIGHT, 0, 0x80000040);
        MOVE_MEM(D_801945F8, 0x10, G_MV_L0, &D_800E8F10.l[0]);
        MOVE_MEM(D_801945F8, 0x10, G_MV_L1, &D_800E8F10.a);
    }
    if (D_800D5B54 == 0 && D_800E8F5C > 0) {
        MOVE_WORD(D_801945F8, G_MW_FOG, 0,
                  FIELD(128000 / (D_800E8F5C - D_800E8F58), 16, 16) |
                  FIELD((500 - D_800E8F58) * 256 / (D_800E8F5C - D_800E8F58), 0, 16));
        SET_FOG_COLOR(D_801945F8, D_80194600[0], D_80194600[1], D_80194600[2], 0xFF);
    }
    if (D_800D5BD4[D_800D5BD0].dither != 0) {
        SET_OTHER_MODE(D_801945F8, COLOR_DITHER, COLOR_DITHER_BAYER);
    } else {
        SET_OTHER_MODE(D_801945F8, COLOR_DITHER, COLOR_DITHER_DISABLE);
    }
}

void func_800BBB48(float minRange, float maxRange)
{
    D_800D12B8 = minRange;
    D_800D12BC = maxRange;
}

int func_800BBB5C(float distSq, float factor)
{
    float limit;

    factor = factor - 0.1;
    limit = D_801944E0.far * factor;
    if (distSq < limit * limit) {
        return 1;
    }
    return 0;
}

void func_800BBBA8(int near, int far, int r, int g, int b)
{
    if (D_80194608 == 0) {
        D_800E8F58 = near;
        D_800E8F5C = far;
        D_80194600[0] = r;
        D_80194600[1] = g;
        D_80194600[2] = b;
    }
}

void func_800BBBE4(int numLights, float *ambient, float *diffuse, float *dir)
{
    if (numLights != 1) {
        /* guess: a check on the single directional light used by the renderer.
         * All six callers pass one. The count never changes the update. */
    }
    if (D_80194608 == 0) {
        vec3Normalize(dir);
        dir[0] *= 120.0f;
        dir[1] *= 120.0f;
        dir[2] *= 120.0f;
        D_800E8F2C[0] = ambient[0];
        D_800E8F2C[1] = ambient[1];
        D_800E8F2C[2] = ambient[2];
        D_800E8F34[0] = diffuse[0];
        D_800E8F34[1] = diffuse[1];
        D_800E8F34[2] = diffuse[2];
        D_800E8F44.axis[0][0] = dir[0];
        D_800E8F44.axis[0][1] = dir[1];
        D_800E8F44.axis[0][2] = dir[2];
    }
}

void func_800BBD20(int r, int g, int b)
{
    if (D_80194608 == 0) {
        D_800E8F50[0] = r;
        D_800E8F50[1] = g;
        D_800E8F50[2] = b;
    }
}

void func_800BBD4C(void)
{
    func_800088A0(&D_801945F8, 1);
    D_8019460C = 0x2205;
    if (D_800DDE38 <= 0.0) {
        func_800BD6D4();
    }
    func_800088A0(&D_801945F8, 0);
    func_80025F98(&D_801945F8);
    func_800BD864();
}

void func_800BBDD0(void)
{
}

void func_800BBDD8(void)
{
    D_801945F8 = D_800D5B8C->glist;
    func_800BB648();
    MOVE_MEM(D_801945F8, sizeof(Viewport), G_MV_VIEWPORT, &D_800E8F60);
    CALL_LIST(D_801945F8, D_800E8F70);
    SET_SCISSOR(D_801945F8,
                (int)(D_800D5BD4[D_800D5BD0].width * 4.0f),
                (int)(D_800D5BD4[D_800D5BD0].height * 4.0f));
    CALL_LIST(D_801945F8, D_800E8F90);
    SET_DEPTH_IMAGE(D_801945F8, func_800BEBC0(D_8018D000));
    func_800BB848();
}

void func_800BBF28(int skipClear)
{
    unsigned int fillColor;
    int i;
    short rgb[3];

    PIPE_SYNC(D_801945F8);
    SET_OTHER_MODE(D_801945F8, CYCLE_TYPE, CYCLE_FILL);
    SET_COLOR_IMAGE(D_801945F8, G_IM_FMT_RGBA, G_IM_SIZ_16b,
                    D_800D5BD4[D_800D5BD0].width, func_800BEBC0(D_8018D000));
    SET_FILL_COLOR(D_801945F8, 0xFFFCFFFC);
    FILL_RECTANGLE(D_801945F8,
                   D_800D5BD4[D_800D5BD0].width - 1,
                   D_800D5BD4[D_800D5BD0].height - 1);
    PIPE_SYNC(D_801945F8);
    SET_COLOR_IMAGE(D_801945F8, G_IM_FMT_RGBA,
                    D_800D5BD4[D_800D5BD0].depth == 32 ? G_IM_SIZ_32b : G_IM_SIZ_16b,
                    D_800D5BD4[D_800D5BD0].width, func_800BEBC0(D_8013E514));
    if (skipClear == 0) {
        if (D_800D5BD4[D_800D5BD0].depth == 16) {
            for (i = 0; i < 3; i++) {
                rgb[i] = D_800E8F50[i] + 4;
                if (rgb[i] >= 256) {
                    rgb[i] = 255;
                }
            }
            fillColor = (PACK_RGBA5551(rgb[0], rgb[1], rgb[2], 1) << 16) |
                        PACK_RGBA5551(rgb[0], rgb[1], rgb[2], 1);
        } else {
            fillColor = 0xFF;
        }
        SET_FILL_COLOR(D_801945F8, fillColor);
        FILL_RECTANGLE(D_801945F8,
                       D_800D5BD4[D_800D5BD0].width - 1,
                       D_800D5BD4[D_800D5BD0].height - 1);
        PIPE_SYNC(D_801945F8);
    }
    SET_OTHER_MODE(D_801945F8, CYCLE_TYPE, CYCLE_1);
}

void func_800BC260(short taskFlag, int wait)
{
    Gfx *lastFirst = &D_80116FA0[0].glist[9999];
    Gfx *lastSecond = &D_80116FA0[1].glist[9999];

    FULL_SYNC(D_801945F8);
    END_LIST(D_801945F8);
    func_800BF320();
    /* guess: the last slot of a list is only in use after an overflow */
    if (lastFirst->w0 != 0 || lastFirst->w1 != 0 || lastSecond->w0 != 0 || lastSecond->w1 != 0) {
        lastFirst->w0 = 0;
        lastFirst->w1 = 0;
        lastSecond->w0 = 0;
        lastSecond->w1 = 0;
    }
    D_80194610->inputSize = (D_801945F8 - D_800D5B8C->glist) * sizeof(Gfx);
    func_800C2010(D_80116FA0, sizeof(D_80116FA0));
    func_800BB670(taskFlag);
    if (wait != 0) {
        func_800135D0();
        if (D_800D3E9C == 0 || D_800D3EA0 == 0) {
            D_800D3E9C = 1;
            D_800D3EA0 = 1;
        }
    }
    func_80013828();
    if (wait != 0) {
        func_8001332C();
        func_800133A4();
    }
    func_800BF320();
}

void func_800BC3D0(void)
{
    int clear;
    int skipClear;
    int start;

    func_800BB5F8();
    func_800BB5D4();
    func_800BBDD8();
    clear = 0;
    if (D_80113100.unkCF8 & 2) {
        clear = 1;
    }
    if (D_800D1390 != 0) {
        clear = 1;
    }
    skipClear = !clear;
    func_800BBF28(skipClear);
    func_800BC260(0, 1);
    if (D_80113100.unkCF8 & 1) {
        start = func_800BAD48();
        func_8001F740(&D_801944E0, D_8013E514);
        D_8018D0A0 = func_800BAD48() - start;
    }
    func_800BBDD8();
    func_800BBD4C();
    func_800BC260(0, 0);
    D_800E8F28 = 0;
}

void func_800BC4B0(void)
{
    if (D_800D3E9C != 0 || D_800D3EA0 != 0) {
        D_8018D0A4 = 1;
    } else {
        D_8018D0A4 = 0;
    }
    if (D_800E8F28 == 0) {
        func_8001332C();
        D_800E8F28 = 1;
    }
    func_800133A4();
    if (D_80113100.unkCF8 & 4) {
        func_800BBDD8();
        func_800BBDD0();
        func_800BC260(1, 1);
    }
    func_800BB720();
}

/* guess: visibility/LOD node header attached to an Area via ITEM_NODE_9 */
typedef struct AreaNode {
    short unk0;
    unsigned short flags;       /* 0x02, bits 2..3 hold visibility tier */
} AreaNode;

void func_800BC55C(Area *area)
{
    Area **neighbors;
    AreaNode *node;
    Area *child;
    int count;
    int subCount;
    int i;
    int j;

    if (area == 0) {
        return;
    }
    neighbors = (Area **)func_80019038(area, ITEM_NEIGHBORS);
    if (neighbors != 0) {
        for (i = 0; neighbors[i] != 0; i++) {
            node = (AreaNode *)func_80019038(neighbors[i], ITEM_NODE_9);
            if (node != 0) {
                node->flags &= ~0xC;
            }
        }
    }
    node = (AreaNode *)func_80019038(area, ITEM_NODE_9);
    if (node != 0) {
        node->flags |= 0xC;
    }
    count = func_800190C4(area);
    for (i = 0; i < count; i++) {
        child = func_80019108(area, i);
        node = (AreaNode *)func_80019038(child, ITEM_NODE_9);
        if (node != 0 && ((node->flags & 0xC) >> 2) == 0) {
            node->flags |= 0x8;
            subCount = func_800190C4(child);
            for (j = 0; j < subCount; j++) {
                node = (AreaNode *)func_80019038(func_80019108(child, j), ITEM_NODE_9);
                if (node != 0 && ((node->flags & 0xC) >> 2) == 0) {
                    node->flags |= 0x4;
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
 (G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_FRONT | G_CULL_BACK | G_FOG | G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR)

#define PUSH_MATRIX(list, matrix) LOAD_MATRIX(list, matrix, G_MTX_PUSH)
#define POP_MATRIX(list) COMMAND(list, FIELD(G_POPMTX, 24, 8), 0)
#define LOAD_VERTICES(list, vertices, count) \
 COMMAND(list, FIELD(G_VTX, 24, 8) | FIELD(count, 9, 7) | FIELD(sizeof(Vertex) * (count) - 1, 0, 9), (unsigned int)(vertices))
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

/* Flags of a node */
#define NODE_VISIBLE 0xFF00
#define NODE_STARTS_PUSHED 0x80     /* the finished list expects the scale matrix on the stack */
#define NODE_ENDS_PUSHED 0x40       /* and leaves it there */
#define NODE_KEEP_LIST 0x20         /* the list can be called again in the same frame */
#define NODE_SORTED 0x10            /* draws the children by their layer, 3 first */
#define NODE_LAYER(node) (((node)->flags & 0xC) >> 2)

/* Flags of a surface */
#define SURFACE_SCROLLS 0x1         /* s and t are the place in the texture */
#define SURFACE_LIT 0x2
#define SURFACE_FOG 0x4
#define SURFACE_SMOOTH 0x8
#define SURFACE_TWO_SIDED 0x10
#define SURFACE_TEXTURE_GEN 0x20
#define SURFACE_TEXTURE_GEN_LINEAR 0x40
#define SURFACE_COLOR 0x80          /* s and t hold a color */
#define SURFACE_COLOR_TIMES_TEXTURE 0x100

/* Which list of a row in D_800E8E30 */
#define SETUP_FOG 1
#define SETUP_SECOND 2              /* guess: without D_800D5BFC */

typedef struct TransformNode {
    unsigned short type;            /* 0x00 */
    unsigned short flags;           /* 0x02 */
    int frame;                      /* 0x04 */
    Gfx *list;                      /* 0x08 */
    int count;                      /* 0x0C */
    struct Node **children;         /* 0x10 */
    Mat3 transform;                 /* 0x14 */
    char unk38[0xC];
    int matrix;                     /* 0x44, handle for func_80019680 and func_800196A4 */
} TransformNode;

/* Primitive color alone */
#define COMBINE_PLAIN(list) \
 SET_COMBINE(list, ZERO, ZERO, ZERO, PRIMITIVE, ZERO, ZERO, ZERO, PRIMITIVE, \
 ZERO, ZERO, ZERO, PRIMITIVE, ZERO, ZERO, ZERO, PRIMITIVE)
/* Primitive color, but alpha times that of the texture */
#define COMBINE_COLOR(list) \
 SET_COMBINE(list, ZERO, ZERO, ZERO, PRIMITIVE, TEXEL0, ZERO, PRIMITIVE, ZERO, \
 ZERO, ZERO, ZERO, PRIMITIVE, TEXEL0, ZERO, PRIMITIVE, ZERO)
#define PLAIN_RENDER_MODE (BLEND_WITH_MEMORY | BLEND_WITH_MEMORY_FIRST | FORCE_BL | CVG_DST_FULL | IM_RD)

/* Yellow for parts without unk20, otherwise green that is weaker with fewer matrices on the stack */
#define SET_PLAIN_COLOR(list, part) \
 CALL_LIST(list, D_800E8E30[0][setup]); \
 CALL_LIST(list, D_800E9010); \
 COMBINE_PLAIN(list); \
 if ((part)->unk20 == 0) { \
 SET_PRIM_COLOR(list, 255, 255, 0, 255); \
 } else if (D_800E90BC >= 2) { \
 SET_PRIM_COLOR(list, 0, 255, 0, 255); \
 } else if (D_800E90BC > 0) { \
 SET_PRIM_COLOR(list, 0, 255, 0, 128); \
 } else { \
 SET_PRIM_COLOR(list, 0, 255, 0, 64); \
 } \
 SET_RENDER_MODE(list, PLAIN_RENDER_MODE)

#define IS_VISIBLE(node) ((node) != 0 && ((node)->flags & NODE_VISIBLE))

/* guess: do and while (0). The original has a block boundary after the condition of the second one. */
#define NEED_SCALE_MATRIX() \
 do { \
 if (D_800E90B8 == 0) { \
 PUSH_MATRIX(D_801945F8, D_800E9078); \
 } \
 } while (0)
#define DROP_SCALE_MATRIX() \
 do { \
 if (D_800E90B8 != 0) { \
 POP_MATRIX(D_801945F8); \
 } \
 } while (0)

/* Draws the children one after the other. guess: its own child, only the size of the stack frame shows it. */
#define DRAW_CHILDREN(node, i, count) \
 for (i = 0; i < count; i++) { \
 DrawNode *child = (DrawNode *)func_80011508((Node *)(node), i); \
 if (IS_VISIBLE(child)) { \
 func_800BC6D0(child); \
 } \
 }

/* Draws a node with all that belongs to it. */
void func_800BC6D0(DrawNode *node)
{
    /* guess: the order and number of the locals, from their places in the stack frame */
    int i;
    int count;
    DrawNode *child;
    int type;
    int tooDeep;
    short *matrix;
    DrawMesh *part;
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
    type = func_800114F8((Node *)node);
    if (D_80190080 == node->frame) {
        if (node->flags & NODE_STARTS_PUSHED) {
            NEED_SCALE_MATRIX();
        } else {
            DROP_SCALE_MATRIX();
        }
        CALL_LIST(D_801945F8, node->list);
        D_8019460C = NO_MODE;
        if (node->flags & NODE_ENDS_PUSHED) {
            D_800E90B8 = 1;
        } else {
            D_800E90B8 = 0;
        }
        return;
    }
    if ((node->flags & NODE_KEEP_LIST) || type == NODE_MESHES) {
        if (D_800E90B8 != 0) {
            node->flags |= NODE_STARTS_PUSHED;
        } else {
            node->flags &= ~NODE_STARTS_PUSHED;
        }
        D_8019460C = NO_MODE;
        node->frame = D_80190080;
        node->list = D_801945F8 + 2;
        CALL_LIST(D_801945F8, node->list);
        skip = D_801945F8++;
    }
    switch (type) {
    case NODE_MOVING:
        if (D_800E90B8 != 0) {
            POP_MATRIX(D_801945F8);
            D_800E90B8 = 0;
        }
        matrix = func_80019680(((TransformNode *)node)->matrix);
        if (node->flags & 3) {
            func_800BB288(matrix, ((TransformNode *)node)->transform);
            if (D_8013E4E9 != 0) {
                node->flags &= ~1;
            } else {
                node->flags &= ~2;
            }
        }
        D_800E90BC++;
        if (D_800E90BC >= MAX_DEPTH) {
            tooDeep = 1;
        } else {
            tooDeep = 0;
            PUSH_MATRIX(D_801945F8, matrix);
        }
        count = func_80011500((Node *)node);
        DRAW_CHILDREN(node, i, count);
        if (D_800E90B8 != 0) {
            POP_MATRIX(D_801945F8);
            D_800E90B8 = 0;
        }
        if (!tooDeep) {
            POP_MATRIX(D_801945F8);
        }
        D_800E90BC--;
        break;
    case NODE_TRANSFORM:
        if (D_800E90B8 != 0) {
            POP_MATRIX(D_801945F8);
            D_800E90B8 = 0;
        }
        matrix = func_800196A4(((TransformNode *)node)->matrix);
        if (node->flags & 1) {
            func_800BB288(matrix, ((TransformNode *)node)->transform);
            node->flags &= ~1;
        }
        D_800E90BC++;
        if (D_800E90BC >= MAX_DEPTH) {
            tooDeep = 1;
        } else {
            tooDeep = 0;
            PUSH_MATRIX(D_801945F8, matrix);
        }
        count = func_80011500((Node *)node);
        DRAW_CHILDREN(node, i, count);
        if (D_800E90B8 != 0) {
            POP_MATRIX(D_801945F8);
            D_800E90B8 = 0;
        }
        if (!tooDeep) {
            POP_MATRIX(D_801945F8);
        }
        D_800E90BC--;
        break;
    case NODE_CHOICE:
        count = func_80011500((Node *)node);
        i = ((Node *)node)->state.selected;
        /* guess: a variable for the condition, only the size of the stack frame shows it */
        inside = (i >= 0) & (i < count);
        if (inside) {
            child = (DrawNode *)func_80011508((Node *)node, i);
            if (IS_VISIBLE(child)) {
                func_800BC6D0(child);
            }
        }
        break;
    case NODE_GROUP:
        if (node->flags & NODE_SORTED) {
            count = func_80011500((Node *)node);
            for (i = 0; i < count; i++) {
                child = (DrawNode *)func_80011508((Node *)node, i);
                if (IS_VISIBLE(child) && NODE_LAYER(child) == 3) {
                    func_800BC6D0(child);
                }
            }
            for (i = 0; i < count; i++) {
                child = (DrawNode *)func_80011508((Node *)node, i);
                if (IS_VISIBLE(child) && NODE_LAYER(child) == 2) {
                    func_800BC6D0(child);
                }
            }
            for (i = 0; i < count; i++) {
                child = (DrawNode *)func_80011508((Node *)node, i);
                if (IS_VISIBLE(child) && NODE_LAYER(child) == 1) {
                    func_800BC6D0(child);
                }
            }
            for (i = 0; i < count; i++) {
                child = (DrawNode *)func_80011508((Node *)node, i);
                if (IS_VISIBLE(child) && NODE_LAYER(child) == 0) {
                    func_800BC6D0(child);
                }
            }
        } else {
            count = func_80011500((Node *)node);
            DRAW_CHILDREN(node, i, count);
        }
        break;
    case NODE_MESHES:
        mesh = node;        /* guess: the original keeps the node a second time for this case */
        if (D_800E90B8 == 0) {
            PUSH_MATRIX(D_801945F8, D_800E9078);
            D_800E90B8 = 1;
        }
        LOAD_VERTICES(D_801945F8, mesh->corners, CORNER_COUNT);
        CULL_VERTICES(D_801945F8, CORNER_COUNT);
        D_80194614 = (Texture *)-1;
        for (i = 0; i < mesh->count; i++) {
            part = mesh->parts[i];
            list = part->list;
            mode = G_CULL_BACK | G_SHADING_SMOOTH | G_SHADE | G_ZBUFFER;
            setup = 0;
            if (part->surface != 0) {
                flags = part->surface->flags;
                if ((flags & SURFACE_FOG) && D_800D5B54 == 0 && D_800E8F5C > 0) {
                    mode |= G_FOG;
                } else {
                    mode &= ~G_FOG;
                }
                if ((flags & SURFACE_LIT) && D_800D5B50 == 0) {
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
            if (D_8019460C == NO_MODE || mode != D_8019460C) {
                PIPE_SYNC(D_801945F8);
                SET_GEOMETRY_MODE(D_801945F8, mode & ALL_GEOMETRY_MODES);
                CLEAR_GEOMETRY_MODE(D_801945F8, ~mode & ALL_GEOMETRY_MODES);
            }
            if ((mode & G_FOG) && D_800D1390 == 0) {
                setup = SETUP_FOG;
            }
            if (D_800D5BFC == 0) {
                setup |= SETUP_SECOND;
            }
            if (D_800D5B4C == 0 && part->surface != 0 && part->surface->texture != 0) {
                if (D_80194614 != part->surface->texture) {
                    D_80194614 = part->surface->texture;
                    if (D_800D1390 != 0) {
                        SET_PLAIN_COLOR(D_801945F8, part);
                        if (D_80194614->kind == 2) {
                            list = 0;
                        }
                    } else if (part->surface->flags & SURFACE_COLOR) {
                        CALL_LIST(D_801945F8, D_800E8E30[D_80194614->kind][setup]);
                        CALL_LIST(D_801945F8, D_80194614->load);
                        if (part->surface->flags & SURFACE_COLOR_TIMES_TEXTURE) {
                            SET_COMBINE_PRODUCT(D_801945F8, TEXEL0, PRIMITIVE);
                        }
                        if (!(part->surface->flags & SURFACE_COLOR_TIMES_TEXTURE)) {
                            COMBINE_COLOR(D_801945F8);
                        }
                        SET_PRIM_COLOR(D_801945F8, (part->surface->s >> 8) & 0xFF, part->surface->s & 0xFF,
                                       (part->surface->t >> 8) & 0xFF, part->surface->t & 0xFF);
                    } else if (D_80194614->load != 0) {
                        CALL_LIST(D_801945F8, D_800E8E30[D_80194614->kind][setup]);
                        CALL_LIST(D_801945F8, D_80194614->load);
                    } else {
                        CALL_LIST(D_801945F8, D_800E8E30[0][setup]);
                        CALL_LIST(D_801945F8, D_800E9010);
                    }
                } else {
                    PIPE_SYNC(D_801945F8);
                }
                if ((part->surface->flags & SURFACE_SCROLLS) && D_800D1390 == 0) {
                    SET_TILE_AREA(D_801945F8, part->surface->s, part->surface->t,
                                  part->surface->s + D_80194614->width, part->surface->t + D_80194614->height);
                }
            } else if (D_800D1390 != 0) {
                SET_PLAIN_COLOR(D_801945F8, part);
            } else {
                CALL_LIST(D_801945F8, D_800E8E30[0][setup]);
                CALL_LIST(D_801945F8, D_800E9010);
            }
            if (list != 0) {
                CALL_LIST(D_801945F8, list);
            }
            D_8019460C = mode;
        }
        break;
    }
    if ((node->flags & NODE_KEEP_LIST) || type == NODE_MESHES) {
        END_LIST(D_801945F8);
        skip->w0 = FIELD(G_DL, 24, 8) | FIELD(G_DL_NOPUSH, 16, 8);
        skip->w1 = (unsigned int)D_801945F8;
        if (D_800E90B8 != 0) {
            node->flags |= NODE_ENDS_PUSHED;
        } else {
            node->flags &= ~NODE_ENDS_PUSHED;
        }
    }
}

/* Draws the whole tree. */
void func_800BD6D4(void)
{
    D_800E90B8 = 0;
    D_800E90BC = 0;
    func_800BC6D0(D_8013E4FC);
    if (D_800E90B8 != 0) {
        POP_MATRIX(D_801945F8);
        D_800E90B8 = 0;
    }
}

/* Areas of the screen to fill and the place of the ground. guess: all names. */

#define FILL_RENDER_MODE (BLEND_NOTHING | BLEND_WITH_MEMORY | BLEND_WITH_MEMORY_FIRST | FORCE_BL | CVG_DST_FULL | IM_RD)

/* Pixels, both corners belong to the area. */
#define FILL_AREA(list, left, top, right, bottom) \
 COMMAND(list, FIELD(G_FILLRECT, 24, 8) | FIELD(right, 14, 10) | FIELD(bottom, 2, 10), \
 FIELD(left, 14, 10) | FIELD(top, 2, 10))

/* Notes an area of the screen, one pixel larger on each side. */
void func_800BD740(short left, short top, short right, short bottom)
{
    if (D_800E90C0 < AREA_LIMIT) {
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
        if (right > D_800D5BD4[D_800D5BD0].width - 1) {
            right = D_800D5BD4[D_800D5BD0].width - 1;
        }
        if (bottom > D_800D5BD4[D_800D5BD0].height - 1) {
            bottom = D_800D5BD4[D_800D5BD0].height - 1;
        }
        if (left < right && top < bottom) {
            D_80194618[D_800E90C0].left = left;
            D_80194618[D_800E90C0].top = top;
            D_80194618[D_800E90C0].right = right;
            D_80194618[D_800E90C0].bottom = bottom;
            D_800E90C0++;
        }
    }
}

/* Draws the areas and forgets them. */
void func_800BD864(void)
{
    unsigned int i;

    if (D_800E90C0 > 0) {
        PIPE_SYNC(D_801945F8);
        SET_OTHER_MODE(D_801945F8, CYCLE_TYPE, CYCLE_1);
        SET_RENDER_MODE(D_801945F8, FILL_RENDER_MODE);
        for (i = 0; i < D_800E90C0; i++) {
            FILL_AREA(D_801945F8, D_80194618[i].left - 1, D_80194618[i].top - 1,
                           D_80194618[i].right + 1, D_80194618[i].bottom + 1);
        }
        PIPE_SYNC(D_801945F8);
        PIPE_SYNC(D_801945F8);
        D_800E90C0 = 0;
    }
}

void func_800BD998(void)
{
    D_800E90C8[0] = D_800E90C8[1] = 0;
}

/* guess: one grid coordinate unit is eight vertex units. */
#define GRID_TO_VERTEX(x) do { (x) *= 8; } while (0)

/* Moves all vertices of a node by as much as the ground lies behind its last place. */
void func_800BD9B0(DrawNode *node, short last[2])
{
    Vertex *vertex;
    Gfx *list;                  /* guess: also holds the corners */
    int dx = last[0] - D_800E90C8[0];
    int dy = last[1] - D_800E90C8[1];
    int i;
    int j;
    int count;

    if (dx != 0 || dy != 0) {
        if (D_800E8F28 == 0) {
            func_8001332C();
            D_800E8F28 = 1;
        }
        if (func_800114F8((Node *)node) == NODE_MESHES) {
            last[0] = D_800E90C8[0];
            last[1] = D_800E90C8[1];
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

/* Disturbs the vertices of an object and moves the ground with the player. guess: all names. */

#define SHAKE_VERTICES 1
#define GRID_SIZE 100

/* Gives the vertices random brightness. With SHAKE_VERTICES each is also moved by a part of its neighbour. */
void func_800BDBC4(DrawNode *node, int flags)
{
    int i;
    int j;
    int count;
    int base;
    int value;
    double x;                   /* guess: these three, only the size of the stack frame shows them */
    double y;
    double z;
    Vertex *vertex;
    Gfx *list;

    while (func_800114F8((Node *)node) != NODE_MESHES) {
        if (func_80011500((Node *)node) > 0) {
            node = (DrawNode *)func_80011508((Node *)node, 0);
        } else {
            return;
        }
    }
    if (D_800E8F28 == 0) {
        func_8001332C();
        D_800E8F28 = 1;
    }
    if (func_800114F8((Node *)node) == NODE_MESHES) {
        if ((func_800B9750() & 0xFF) < 240) {
            base = 0;
        } else {
            base = 255;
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
                    value = func_800B9750() & 0xFF;
                    if (value < base) {
                        value = base;
                    }
                    vertex->redGreen = value << 8 | base >> 1;
                    vertex->blueAlpha = 255;
                    vertex++;
                }
            }
        }
    }
}

/* Puts the ground at the point of its grid that is next to the position. */
void func_800BDE98(const Area *area, const Vec3 position)
{
    Mat4 matrix;
    short last[2];

    if (D_800E90C4 == 0) {
        D_800E90C8[0] = D_800E90C8[1] = 0;
    } else {
        last[0] = D_800E90C8[0];
        last[1] = D_800E90C8[1];
        if (area) {
            D_800E90C8[0] = position[0];
            D_800E90C8[1] = position[1];
            D_800E90C8[0] = (D_800E90C8[0] + GRID_SIZE / 2) / GRID_SIZE * GRID_SIZE;
            D_800E90C8[1] = (D_800E90C8[1] + GRID_SIZE / 2) / GRID_SIZE * GRID_SIZE;
        }
        func_80010C1C(matrix, D_800E90C8[0], D_800E90C8[1], 0.0f);
        func_80011378((Node *)D_800E90C4, matrix);
        if (D_800E90C8[0] != last[0] || D_800E90C8[1] != last[1]) {
            D_800D13B0 = 1;
        }
    }
}
