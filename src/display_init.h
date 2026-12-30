#ifndef SOTE_DISPLAY_INIT_H
#define SOTE_DISPLAY_INIT_H

#include "gfx.h"

/* Commands used to initialize the geometry and rasterization modes. */
#define G_CLEARGEOMETRYMODE 0xB6
#define G_SETGEOMETRYMODE 0xB7
#define G_NOOP 0xC0             /* guess: no operation */

/* RSP geometry mode bits. */
#define G_ZBUFFER 0x1
#define G_SHADE 0x4
#define G_SHADING_SMOOTH 0x200
#define G_CULL_FRONT 0x1000
#define G_CULL_BACK 0x2000
#define G_FOG 0x10000
#define G_LIGHTING 0x20000
#define G_TEXTURE_GEN 0x40000
#define G_TEXTURE_GEN_LINEAR 0x80000

/* RDP other-mode H fields and values. */
#define COMBINE_KEY 8, 1
#define COMBINE_KEY_NONE 0
#define TEXTURE_LOD_TILE 0
#define TEXTURE_DETAIL_CLAMP 0
#define TEXTURE_PERSPECTIVE_ON 1
#define PIPELINE_MODE 23, 1
#define PIPELINE_NPRIMITIVE 0

/* RDP other-mode L fields and values. */
#define ALPHA_COMPARE 0, 2
#define ALPHA_COMPARE_NONE 0
#define DEPTH_SOURCE 2, 1
#define DEPTH_SOURCE_PIXEL 0
#define RENDER_MODE_OPA_SURF (BLEND_NOTHING | FORCE_BL)

/* Static Gfx initializer macros corresponding to the commands in gfx.h. */
#define GFX_CMD(w0, w1) { (w0), (w1) }

#define GFX_SET_GEOMETRY_MODE(mode) \
    GFX_CMD(FIELD(G_SETGEOMETRYMODE, 24, 8), (mode))

#define GFX_CLEAR_GEOMETRY_MODE(mode) \
    GFX_CMD(FIELD(G_CLEARGEOMETRYMODE, 24, 8), (mode))

#define GFX_TEXTURE(scaleS, scaleT, level, tile, on) \
    GFX_CMD(FIELD(G_TEXTURE, 24, 8) | FIELD(level, 11, 3) | FIELD(tile, 8, 3) | FIELD(on, 0, 8), \
            FIELD(scaleS, 16, 16) | FIELD(scaleT, 0, 16))

#define GFX_END_LIST() \
    GFX_CMD(FIELD(G_ENDDL, 24, 8), 0)

#define GFX_NOOP() \
    GFX_CMD(FIELD(G_NOOP, 24, 8), 0)

#define GFX_OTHER_MODE_H(field, value) GFX_OTHER_MODE_H_FIELD(field, value)
#define GFX_OTHER_MODE_H_FIELD(shift, width, value) \
    GFX_CMD(FIELD(G_SETOTHERMODE_H, 24, 8) | FIELD(shift, 8, 8) | FIELD(width, 0, 8), \
            (unsigned int)(value) << (shift))

#define GFX_OTHER_MODE_L(field, value) GFX_OTHER_MODE_L_FIELD(field, value)
#define GFX_OTHER_MODE_L_FIELD(shift, width, value) \
    GFX_CMD(FIELD(G_SETOTHERMODE_L, 24, 8) | FIELD(shift, 8, 8) | FIELD(width, 0, 8), \
            (unsigned int)(value) << (shift))

#define GFX_SET_RENDER_MODE(mode) \
    GFX_CMD(FIELD(G_SETOTHERMODE_L, 24, 8) | FIELD(3, 8, 8) | FIELD(29, 0, 8), (mode))

#define GFX_SET_COMBINE(a0, b0, c0, d0, alphaA0, alphaB0, alphaC0, alphaD0, \
                        a1, b1, c1, d1, alphaA1, alphaB1, alphaC1, alphaD1) \
    GFX_CMD(COMBINE_HIGH(a0, c0, alphaA0, alphaC0, a1, c1), \
            COMBINE_LOW(b0, b1, alphaA1, alphaC1, d0, alphaB0, alphaD0, d1, alphaB1, alphaD1))

#endif
