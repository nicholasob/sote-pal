#include "memory.h"
#include "vi_modes.h"

/* Bitfields of VI_X_SCALE_REG / VI_Y_SCALE_REG: 2.10 scale and 10-bit subpixel offset. */
#define SCALE_MASK 0xFFF
#define OFFSET_MASK 0x3FF0000

VideoMode gVideoNtscMode = VI_LOW(VI_NTSC_DEFAULT, 0x311E);

/* Applies the staged video context to hardware registers and swaps current and next. */
void videoSwapContext(void)
{
    register VideoMode *mode;
    register VideoContext *state;
    unsigned int origin;
    unsigned int hStart;
    unsigned int scale;
    unsigned int field = 0;

    state = gVideoNextContext;
    mode = state->mode;
    field = VI_CURRENT_REG & 1;
    origin = addressToPhysical(state->buffer) + mode->fields[field].origin;
    if (state->state & STATE_X_SCALE) {
        state->x.scale |= mode->xScale & ~SCALE_MASK;
    } else {
        state->x.scale = mode->xScale;
    }
    if (state->state & STATE_Y_SCALE) {
        scale = mode->fields[field].yScale & SCALE_MASK;
        state->y.scale = state->y.factor * scale;
        state->y.scale |= mode->fields[field].yScale & ~SCALE_MASK;
    } else {
        state->y.scale = mode->fields[field].yScale;
    }
    hStart = mode->hStart;
    if (state->state & STATE_BLACK) {
        hStart = 0;
    }
    if (state->state & STATE_REPEAT_LINE) {
        state->y.scale = 0;
        origin = addressToPhysical(state->buffer);
    }
    if (state->state & STATE_REPEAT_LINE_OFFSET) {
        state->y.scale = (state->y.offset << 16) & OFFSET_MASK;
        origin = addressToPhysical(state->buffer);
    }

    VI_ORIGIN_REG = origin;
    VI_WIDTH_REG = mode->width;
    VI_BURST_REG = mode->burst;
    VI_V_SYNC_REG = mode->vSync;
    VI_H_SYNC_REG = mode->hSync;
    VI_LEAP_REG = mode->leap;
    VI_H_START_REG = hStart;
    VI_V_START_REG = mode->fields[field].vStart;
    VI_V_BURST_REG = mode->fields[field].vBurst;
    VI_INTERRUPT_REG = mode->fields[field].interruptLine;
    VI_X_SCALE_REG = state->x.scale;
    VI_Y_SCALE_REG = state->y.scale;
    VI_CONTROL_REG = state->control;

    gVideoNextContext = gVideoCurrentContext;
    gVideoCurrentContext = state;
    *gVideoNextContext = *gVideoCurrentContext;
}
