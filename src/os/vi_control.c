#include "thread.h"
#include "vi_modes.h"

/* guess: each timing family has eight low and six high resolution modes.
 * The separate default modes in device.c and vi_swap.c repeat entries here. */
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

VideoMode D_800E9210[VI_MODE_COUNT] = {
    VI_FAMILY(0),
    VI_FAMILY(VI_PAL_FIRST)
};

/* guess: bits of the VI control register. */
#define VI_GAMMA_DITHER 0x00004
#define VI_GAMMA 0x00008
#define VI_DIVOT 0x00010
#define VI_ANTIALIAS_MASK 0x00300
#define VI_DITHER_FILTER 0x10000

#define STATE_CONTROL_CHANGED 0x08

void func_800C3140(unsigned int features)
{
    register unsigned int mask = func_800C4BE0();

    if (features & FEATURE_GAMMA_ON) {
        D_800E9164->control |= VI_GAMMA;
    }
    if (features & FEATURE_GAMMA_OFF) {
        D_800E9164->control &= ~VI_GAMMA;
    }
    if (features & FEATURE_GAMMA_DITHER_ON) {
        D_800E9164->control |= VI_GAMMA_DITHER;
    }
    if (features & FEATURE_GAMMA_DITHER_OFF) {
        D_800E9164->control &= ~VI_GAMMA_DITHER;
    }
    if (features & FEATURE_DIVOT_ON) {
        D_800E9164->control |= VI_DIVOT;
    }
    if (features & FEATURE_DIVOT_OFF) {
        D_800E9164->control &= ~VI_DIVOT;
    }
    if (features & FEATURE_DITHER_FILTER_ON) {
        D_800E9164->control |= VI_DITHER_FILTER;
        D_800E9164->control &= ~VI_ANTIALIAS_MASK;
    }
    if (features & FEATURE_DITHER_FILTER_OFF) {
        D_800E9164->control &= ~VI_DITHER_FILTER;
        D_800E9164->control |= D_800E9164->mode->control & VI_ANTIALIAS_MASK;
    }
    D_800E9164->state |= STATE_CONTROL_CHANGED;
    func_800C4C00(mask);
}
