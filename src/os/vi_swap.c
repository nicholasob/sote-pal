#include "vi_modes.h"

#define STATE_X_SCALE 0x02
#define STATE_Y_SCALE 0x04
#define STATE_BLACK 0x20
#define STATE_REPEAT_LINE 0x40
#define STATE_FADE 0x80

#define SCALE_MASK 0xFFF
#define OFFSET_MASK 0x3FF0000

#define VI_REG(offset) (*(volatile unsigned int *)(0xA4400000 + (offset)))
#define VI_CONTROL_REG VI_REG(0x00)
#define VI_ORIGIN_REG VI_REG(0x04)
#define VI_WIDTH_REG VI_REG(0x08)
#define VI_INTERRUPT_REG VI_REG(0x0C)
#define VI_CURRENT_REG VI_REG(0x10)
#define VI_BURST_REG VI_REG(0x14)
#define VI_V_SYNC_REG VI_REG(0x18)
#define VI_H_SYNC_REG VI_REG(0x1C)
#define VI_LEAP_REG VI_REG(0x20)
#define VI_H_START_REG VI_REG(0x24)
#define VI_V_START_REG VI_REG(0x28)
#define VI_V_BURST_REG VI_REG(0x2C)
#define VI_X_SCALE_REG VI_REG(0x30)
#define VI_Y_SCALE_REG VI_REG(0x34)

/* guess: the separate NTSC default is selected by func_800C12A0. */
VideoMode D_800E9E40 = VI_LOW(VI_NTSC_DEFAULT, 0x311E);

extern unsigned int func_800BEBC0(void *address);

void func_800CA980(void)
{
    register VideoMode *mode;
    register VideoContext *state;
    unsigned int origin;
    unsigned int hStart;
    unsigned int scale;
    unsigned int field = 0;

    state = D_800E9164;
    mode = state->mode;
    field = VI_CURRENT_REG & 1;
    origin = func_800BEBC0(state->buffer) + mode->fields[field].origin;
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
        origin = func_800BEBC0(state->buffer);
    }
    if (state->state & STATE_FADE) {
        state->y.scale = (state->y.offset << 16) & OFFSET_MASK;
        origin = func_800BEBC0(state->buffer);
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

    D_800E9164 = D_800E9160;
    D_800E9160 = state;
    *D_800E9164 = *D_800E9160;
}
