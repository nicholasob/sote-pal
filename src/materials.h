#ifndef SOTE_MATERIALS_H
#define SOTE_MATERIALS_H

#include "display_init.h"

/* Color and alpha sources for one cycle of the combiner.
 * guess: descriptive names for the formulas and render modes. */
#define LOD_RGB 13
#define LOD_ALPHA 0
#define ALPHA_ONE 6
#define CC_SHADE       ZERO, ZERO, ZERO, SHADE, ZERO, ZERO, ZERO, SHADE
#define CC_TEXTURE     TEXEL0, ZERO, SHADE, ZERO, ZERO, ZERO, ZERO, SHADE
#define CC_DECAL       ZERO, ZERO, ZERO, TEXEL0, ZERO, ZERO, ZERO, SHADE
#define CC_PASS        ZERO, ZERO, ZERO, COMBINED, ZERO, ZERO, ZERO, COMBINED
#define CC_MIX         TEXEL1, TEXEL0, LOD_RGB, TEXEL0, TEXEL1, TEXEL0, LOD_ALPHA, TEXEL0
#define CC_MIX_SHADE   COMBINED, ZERO, SHADE, ZERO, ZERO, ZERO, ZERO, SHADE
#define CC_MIX_ALPHA   COMBINED, ZERO, SHADE, ZERO, COMBINED, ZERO, SHADE, ZERO
#define CC_TEX_ALPHA   TEXEL0, ZERO, SHADE, ZERO, ZERO, ZERO, ZERO, TEXEL0
#define CC_TEX_RGBA    TEXEL0, ZERO, SHADE, ZERO, TEXEL0, ZERO, SHADE, ZERO
#define CC_PRIM_MASK   ZERO, ZERO, ZERO, PRIMITIVE, ALPHA_ONE, ZERO, TEXEL0, ZERO

/* The blender interleaves four two-bit selectors from each cycle.
 * The fields below are in the second cycle's positions. */
#define BLEND_ALPHA  BLEND_WITH_MEMORY_FIRST
#define BLEND_SOLID  (BLEND_ALPHA | 1 << 16)
#define BLEND_PASS   (3 << 24 | 2 << 16)
#define BLEND_FOG    (3U << 28 | 2 << 24)
#define BLEND_CYCLES(first, second) (((unsigned)(first) << 2) | (second))

#define Z_CMP 0x10
#define Z_UPD 0x20
#define CLR_ON_CVG 0x80
#define CVG_DST_WRAP 0x100
#define Z_INTERSECT 0x400
#define Z_TRANSLUCENT 0x800
#define Z_DECAL 0xC00

#define OPAQUE_AA    (AA_EN | Z_CMP | Z_UPD | IM_RD | ALPHA_CVG_SEL)
#define OPAQUE       (Z_CMP | Z_UPD | CVG_DST_FULL | ALPHA_CVG_SEL)
#define EDGE_AA      (OPAQUE_AA | CVG_X_ALPHA)
#define LAYER_AA     (AA_EN | IM_RD | ALPHA_CVG_SEL)
#define LAYER_EDGE   (LAYER_AA | CVG_X_ALPHA)
#define LAYER_ALPHA  (IM_RD | FORCE_BL | CVG_DST_FULL)
#define LAYER_WRAP   (AA_EN | IM_RD | CLR_ON_CVG | CVG_DST_WRAP | FORCE_BL)
#define MASK_AA      (LAYER_WRAP | Z_CMP | Z_TRANSLUCENT)
#define MASK         (LAYER_ALPHA | Z_CMP | Z_TRANSLUCENT)
#define TEX_ALPHA    (IM_RD | Z_CMP | Z_TRANSLUCENT | CVG_DST_SAVE | FORCE_BL)
#define DECAL        (Z_CMP | Z_DECAL | CVG_DST_FULL | ALPHA_CVG_SEL)

#define BEGIN_MATERIAL(cycles) \
    GFX_CMD(FIELD(G_RDPPIPESYNC, 24, 8), 0), GFX_OTHER_MODE_H(CYCLE_TYPE, cycles)
#define ONE_CYCLE(combine, blend, flags) \
    BEGIN_MATERIAL(CYCLE_1), GFX_SET_COMBINE(combine, combine), \
    GFX_SET_RENDER_MODE(BLEND_CYCLES(blend, blend) | (flags))
#define TWO_CYCLES(first, second, blend1, blend2, flags) \
    BEGIN_MATERIAL(CYCLE_2), GFX_SET_COMBINE(first, second), \
    GFX_SET_RENDER_MODE(BLEND_CYCLES(blend1, blend2) | (flags))
#define FILTER_TEXTURE(palette) \
    GFX_OTHER_MODE_H(TLUT_MODE, palette), GFX_OTHER_MODE_H(TEXTURE_DETAIL, TEXTURE_DETAIL_CLAMP)
#define END_TEXTURE(palette) \
    FILTER_TEXTURE(palette), GFX_OTHER_MODE_H(TEXTURE_FILTER, FILTER_BILERP), GFX_END_LIST()
#define END_MIPMAP \
    FILTER_TEXTURE(TLUT_NONE), GFX_OTHER_MODE_H(TEXTURE_FILTER, FILTER_BILERP), \
    GFX_OTHER_MODE_H(TEXTURE_LOD, 1), GFX_END_LIST()
#define MATERIAL_COLOR(op, r, g, b, a) \
    GFX_CMD(FIELD(op, 24, 8), FIELD(r, 24, 8) | FIELD(g, 16, 8) | FIELD(b, 8, 8) | FIELD(a, 0, 8))

#endif
