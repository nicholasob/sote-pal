#include "processor.h"
#include "vi_modes.h"

/* guess: each timing family has eight low and six high resolution modes.
 * The separate default modes in vi_init.c and vi_swap.c repeat entries here.
 * Control words encode pixel depth (2=16-bit, 3=32-bit), gamma/divot/interlace,
 * antialias mode (bits 8..9) and pixel advance (bits 12..15). */
#define VI_FAMILY(base) \
    VI_LOW((base) + 0, 0x320E), \
    VI_LOW((base) + 1, 0x324E), \
    VI_LOW((base) + 2, 0x311E), \
    VI_LOW((base) + 3, 0x305E), \
    VI_LOW((base) + 4, 0x330F), \
    VI_LOW((base) + 5, 0x324F), \
    VI_LOW((base) + 6, 0x301F), \
    VI_LOW((base) + 7, 0x305F), \
    VI_HIGH((base) + 8,  0x324E, 1280, 0x00000400), \
    VI_HIGH((base) + 9,  0x324E,  640, 0x02000800), \
    VI_HIGH((base) + 10, 0x305E, 1280, 0x00000400), \
    VI_HIGH((base) + 11, 0x305E,  640, 0x02000800), \
    VI_HIGH((base) + 12, 0x334F, 1280, 0x00000400), \
    VI_HIGH((base) + 13, 0x324F,  640, 0x02000800)

/* Table of 14 NTSC and 14 PAL standard video modes. */
VideoMode gVideoModes[VI_MODE_COUNT] = {
    VI_FAMILY(0),
    VI_FAMILY(VI_PAL_FIRST)
};

/* guess: bits of the VI control register. */
#define VI_GAMMA_DITHER 0x00004
#define VI_GAMMA 0x00008
#define VI_DIVOT 0x00010
#define VI_ANTIALIAS_MASK 0x00300
#define VI_DITHER_FILTER 0x10000

/* Enables or disables video output features such as gamma, divot and dither filter. */
void videoSetFeatures(unsigned int features)
{
    register unsigned int mask = interruptsDisable();

    if (features & FEATURE_GAMMA_ON) {
        gVideoNextContext->control |= VI_GAMMA;
    }
    if (features & FEATURE_GAMMA_OFF) {
        gVideoNextContext->control &= ~VI_GAMMA;
    }
    if (features & FEATURE_GAMMA_DITHER_ON) {
        gVideoNextContext->control |= VI_GAMMA_DITHER;
    }
    if (features & FEATURE_GAMMA_DITHER_OFF) {
        gVideoNextContext->control &= ~VI_GAMMA_DITHER;
    }
    if (features & FEATURE_DIVOT_ON) {
        gVideoNextContext->control |= VI_DIVOT;
    }
    if (features & FEATURE_DIVOT_OFF) {
        gVideoNextContext->control &= ~VI_DIVOT;
    }
    if (features & FEATURE_DITHER_FILTER_ON) {
        gVideoNextContext->control |= VI_DITHER_FILTER;
        gVideoNextContext->control &= ~VI_ANTIALIAS_MASK;
    }
    if (features & FEATURE_DITHER_FILTER_OFF) {
        gVideoNextContext->control &= ~VI_DITHER_FILTER;
        gVideoNextContext->control |= gVideoNextContext->mode->control & VI_ANTIALIAS_MASK;
    }
    gVideoNextContext->state |= STATE_CONTROL_CHANGED;
    interruptsRestore(mask);
}
