/* Display list commands used by the renderer. */
#ifndef GFX_H
#define GFX_H

typedef struct Gfx {
    unsigned int w0;
    unsigned int w1;
} Gfx;

/*
 * The compiler stops at about 32 KB of expanded text per file, blanks included. The macros are dense for that.
 */
#define FIELD(value, shift, width) (((unsigned int)(value)&(1<<width)-1)<<shift)

/* Every command macro below takes the pointer to the next free command and moves it on. */
#define COMMAND(list, first, second) \
 { \
 Gfx *command = (list)++; \
 command->w0 = (first); \
 command->w1 = (second); \
 }

/* Command numbers */
#define G_RDPHALF_2 0xB2
#define G_RDPHALF_1 0xB3
#define G_ENDDL 0xB8
#define G_SETOTHERMODE_L 0xB9
#define G_SETOTHERMODE_H 0xBA
#define G_TEXTURE 0xBB
#define G_TEXRECT 0xE4
#define G_RDPLOADSYNC 0xE6
#define G_RDPPIPESYNC 0xE7
#define G_RDPTILESYNC 0xE8
#define G_SETCONVERT 0xEC
#define G_LOADTLUT 0xF0
#define G_SETTILESIZE 0xF2
#define G_LOADBLOCK 0xF3
#define G_SETTILE 0xF5
#define G_SETBLENDCOLOR 0xF9
#define G_SETPRIMCOLOR 0xFA
#define G_SETENVCOLOR 0xFB
#define G_SETCOMBINE 0xFC
#define G_SETTIMG 0xFD

#define G_IM_FMT_RGBA 0
#define G_IM_FMT_YUV 1
#define G_IM_FMT_CI 2
#define G_IM_FMT_IA 3
#define G_IM_FMT_I 4
#define G_IM_SIZ_4b 0
#define G_IM_SIZ_8b 1
#define G_IM_SIZ_16b 2
#define G_IM_SIZ_32b 3
#define G_TX_LOADTILE 7
#define G_TX_RENDERTILE 0
#define G_TX_MIRROR 1
#define G_TX_CLAMP 2
#define TLUT_MEMORY 0x100       /* the upper half of the texture memory holds palettes */

/* Inputs of the color combiner. ZERO is a field of ones, whatever its width. */
#define COMBINED 0
#define TEXEL0 1
#define TEXEL1 2
#define PRIMITIVE 3
#define SHADE 4
#define K4 7                    /* only as b */
#define K5 15                   /* only as c */
#define ZERO 0xFF

/* Render modes */
#define AA_EN 0x8
#define IM_RD 0x40
#define CVG_DST_FULL 0x200
#define CVG_DST_SAVE 0x300
#define CVG_X_ALPHA 0x1000
#define ALPHA_CVG_SEL 0x2000
#define FORCE_BL 0x4000
#define BLEND_WITH_MEMORY (1 << 22)         /* with the pixel that is there already */
#define BLEND_WITH_MEMORY_SECOND (1 << 20)  /* the same in the second cycle */
#define BLEND_NOTHING (3 << 26 | 3 << 24 | 2 << 18 | 2 << 16)

/* Settings of the other mode, upper word: place, width and values */
#define COLOR_DITHER 6, 2
#define DITHER_NOISE 2
#define DITHER_NONE 3
#define TLUT_MODE 14, 2
#define TEXTURE_LOD 16, 1
#define TEXTURE_DETAIL 17, 2
#define TEXTURE_PERSPECTIVE 19, 1
#define CYCLE_TYPE 20, 2
#define TEXTURE_CONVERT 9, 3
#define TEXTURE_FILTER 12, 2
#define TLUT_NONE 0
#define TLUT_RGBA16 2
#define CYCLE_1 0
#define CYCLE_2 1
#define CYCLE_COPY 2
#define CONVERT_ONLY 0
#define CONVERT_AND_FILTER 5
#define FILTER_ONLY 6
#define FILTER_POINT 0
#define FILTER_BILERP 2
#define FILTER_AVERAGE 3

#define PIPE_SYNC(list) COMMAND(list, FIELD(G_RDPPIPESYNC, 24, 8), 0)
#define LOAD_SYNC(list) COMMAND(list, FIELD(G_RDPLOADSYNC, 24, 8), 0)
#define TILE_SYNC(list) COMMAND(list, FIELD(G_RDPTILESYNC, 24, 8), 0)
#define END_LIST(list) COMMAND(list, FIELD(G_ENDDL, 24, 8), 0)

/* The field is one of the pairs above. */
#define SET_OTHER_MODE(list, field, value) SET_OTHER_MODE_FIELD(list, field, value)
#define SET_OTHER_MODE_FIELD(list, shift, width, value) \
 COMMAND(list, FIELD(G_SETOTHERMODE_H, 24, 8) | FIELD(shift, 8, 8) | FIELD(width, 0, 8), \
 (value) << (shift))

#define SET_ALPHA_COMPARE(list, mode) \
 COMMAND(list, FIELD(G_SETOTHERMODE_L, 24, 8) | FIELD(0, 8, 8) | FIELD(2, 0, 8), mode)

#define SET_TEXTURE(list, scaleS, scaleT, on) \
 COMMAND(list, FIELD(G_TEXTURE, 24, 8) | FIELD(on, 0, 8), FIELD(scaleS, 16, 16) | FIELD(scaleT, 0, 16))

#define SET_BLEND_COLOR(list, r, g, b, a) \
 COMMAND(list, FIELD(G_SETBLENDCOLOR, 24, 8), \
 FIELD(r, 24, 8) | FIELD(g, 16, 8) | FIELD(b, 8, 8) | FIELD(a, 0, 8))

/* From YUV to RGB, nine bits with a sign each */
#define SET_CONVERT(list, k0, k1, k2, k3, k4, k5) \
 COMMAND(list, FIELD(G_SETCONVERT, 24, 8) | FIELD(k0, 13, 9) | FIELD(k1, 4, 9) | FIELD((k2) >> 5, 0, 4), \
 FIELD(k2, 27, 5) | FIELD(k3, 18, 9) | FIELD(k4, 9, 9) | FIELD(k5, 0, 9))

/* The palette goes to the tile that loads. */
#define LOAD_PALETTE(list, tile, count) \
 COMMAND(list, FIELD(G_LOADTLUT, 24, 8), FIELD(tile, 24, 3) | FIELD((count) - 1, 14, 10))

/* (a - b) * c + d for color and alpha in both cycles. The two words also
 * appear in the initializers for the material display lists. */
#define COMBINE_HIGH(a0, c0, alphaA0, alphaC0, a1, c1) \
 (FIELD(G_SETCOMBINE, 24, 8) | FIELD(a0, 20, 4) | FIELD(c0, 15, 5) | FIELD(alphaA0, 12, 3) \
 | FIELD(alphaC0, 9, 3) | FIELD(a1, 5, 4) | FIELD(c1, 0, 5))
#define COMBINE_LOW(b0, b1, alphaA1, alphaC1, d0, alphaB0, alphaD0, d1, alphaB1, alphaD1) \
 (FIELD(b0, 28, 4) | FIELD(b1, 24, 4) | FIELD(alphaA1, 21, 3) | FIELD(alphaC1, 18, 3) \
 | FIELD(d0, 15, 3) | FIELD(alphaB0, 12, 3) | FIELD(alphaD0, 9, 3) | FIELD(d1, 6, 3) \
 | FIELD(alphaB1, 3, 3) | FIELD(alphaD1, 0, 3))

#define SET_COMBINE(list, a0, b0, c0, d0, alphaA0, alphaB0, alphaC0, alphaD0, \
 a1, b1, c1, d1, alphaA1, alphaB1, alphaC1, alphaD1) \
 COMMAND(list, COMBINE_HIGH(a0, c0, alphaA0, alphaC0, a1, c1), \
 COMBINE_LOW(b0, b1, alphaA1, alphaC1, d0, alphaB0, alphaD0, d1, alphaB1, alphaD1))

#define SET_PRIM_COLOR(list, r, g, b, a) \
 COMMAND(list, FIELD(G_SETPRIMCOLOR, 24, 8), \
 FIELD(r, 24, 8) | FIELD(g, 16, 8) | FIELD(b, 8, 8) | FIELD(a, 0, 8))

/* Both cycles multiply a and c, for the color and for alpha. */
#define SET_COMBINE_PRODUCT(list, a, c) \
 SET_COMBINE(list, a, ZERO, c, ZERO, a, ZERO, c, ZERO, a, ZERO, c, ZERO, a, ZERO, c, ZERO)

#define SET_TEXTURE_IMAGE(list, format, size, width, image) \
 COMMAND(list, FIELD(G_SETTIMG, 24, 8) | FIELD(format, 21, 3) | FIELD(size, 19, 2) \
 | FIELD((width) - 1, 0, 12), \
 (unsigned int)(image))

#define SET_TILE(list, format, size, line, memory, tile, clampT, maskT, shiftT, clampS, maskS, shiftS) \
 COMMAND(list, FIELD(G_SETTILE, 24, 8) | FIELD(format, 21, 3) | FIELD(size, 19, 2) | FIELD(line, 9, 9) \
 | FIELD(memory, 0, 9), \
 FIELD(tile, 24, 3) | FIELD(clampT, 18, 2) | FIELD(maskT, 14, 4) | FIELD(shiftT, 10, 4) \
 | FIELD(clampS, 8, 2) | FIELD(maskS, 4, 4) | FIELD(shiftS, 0, 4))

#define LOAD_BLOCK(list, tile, last, step) \
 COMMAND(list, FIELD(G_LOADBLOCK, 24, 8), \
 FIELD(tile, 24, 3) | FIELD(last, 12, 12) | FIELD(step, 0, 12))

#define SET_TILE_SIZE(list, tile, right, bottom) \
 COMMAND(list, FIELD(G_SETTILESIZE, 24, 8), \
 FIELD(tile, 24, 3) | FIELD(right, 12, 12) | FIELD(bottom, 0, 12))

#define SET_RENDER_MODE(list, mode) \
 COMMAND(list, FIELD(G_SETOTHERMODE_L, 24, 8) | FIELD(3, 8, 8) | FIELD(29, 0, 8), mode)

/* A whole image with four bits per pixel */
#define LOAD_TEXTURE_4b(list, image, format, width, height) \
 SET_TEXTURE_IMAGE(list, format, G_IM_SIZ_16b, 1, image); \
 SET_TILE(list, format, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, G_TX_CLAMP, 0, 0, G_TX_CLAMP, 0, 0); \
 LOAD_SYNC(list); \
 LOAD_BLOCK(list, G_TX_LOADTILE, (width) * (height) / 4 - 1, 2048 / ((width) / 16)); \
 SET_TILE(list, format, G_IM_SIZ_4b, (width) / 16, 0, G_TX_RENDERTILE, G_TX_CLAMP, 0, 0, G_TX_CLAMP, 0, 0); \
 SET_TILE_SIZE(list, G_TX_RENDERTILE, ((width) - 1) << 2, ((height) - 1) << 2)

/* Places have two binary digits behind the point, s and t have five, the steps ten. */
#define TEXTURE_RECTANGLE(list, left, top, right, bottom, tile, s, t, stepS, stepT) \
 COMMAND(list, FIELD(G_TEXRECT, 24, 8) | FIELD(right, 12, 12) | FIELD(bottom, 0, 12), \
 FIELD(tile, 24, 3) | FIELD(left, 12, 12) | FIELD(top, 0, 12)); \
 COMMAND(list, FIELD(G_RDPHALF_1, 24, 8), FIELD(s, 16, 16) | FIELD(t, 0, 16)); \
 COMMAND(list, FIELD(G_RDPHALF_2, 24, 8), FIELD(stepS, 16, 16) | FIELD(stepT, 0, 16))

#endif
