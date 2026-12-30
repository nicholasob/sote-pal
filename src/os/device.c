#include "vi_modes.h"
#include "memory.h"

#define VI_CONTROL_REG (*(volatile unsigned int *)0xA4400000)
#define VI_CURRENT_REG (*(volatile unsigned int *)0xA4400010)
#define VI_BLANK_LINE 10

#define VI_CLOCK_NTSC 48681812
#define VI_CLOCK_PAL 49656530

VideoContext D_800E9100[2] = { { 0 }, { 0 } };
VideoContext *D_800E9160 = &D_800E9100[0];
VideoContext *D_800E9164 = &D_800E9100[1];
int D_800E9168 = 1;
int D_800E916C = VI_CLOCK_NTSC;
VideoMode D_800E9170 = VI_LOW(VI_PAL_DEFAULT, 0x311E);

extern void func_800CA980(void);

void func_800C12A0(void)
{
    func_800C9A80(D_800E9100, sizeof(D_800E9100));
    D_800E9160 = &D_800E9100[0];
    D_800E9164 = &D_800E9100[1];
    D_800E9164->retraceCount = 1;
    D_800E9160->retraceCount = 1;
    if (D_800E9168) {
        D_800E9164->mode = &D_800E9E40;
        D_800E916C = VI_CLOCK_NTSC;
    } else {
        D_800E9164->mode = &D_800E9170;
        D_800E916C = VI_CLOCK_PAL;
    }
    D_800E9164->state = 0x20;
    D_800E9164->control = D_800E9164->mode->control;
    while (VI_CURRENT_REG > VI_BLANK_LINE) {
    }
    VI_CONTROL_REG = 0;
    func_800CA980();
}
