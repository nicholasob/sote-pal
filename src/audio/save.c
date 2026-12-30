#include "mixer.h"

#define AL_MAIN_L_OUT 0x440
#define AL_MAIN_R_OUT 0x580

Acmd *func_800C7B34(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p)
{
    Acmd *ptr = p;
    ALSave *f = (ALSave *)filter;
    ALFilter *output = f->filter.source;

    ptr = (output->handler)(output, outp, outCount, sampleOffset, ptr);

    aSetBuffer(ptr++, 0, 0, 0, outCount << 1);
    aInterleave(ptr++, AL_MAIN_L_OUT, AL_MAIN_R_OUT);
    aSetBuffer(ptr++, 0, 0, 0, outCount << 2);
    aSaveBuffer(ptr++, f->dramout);
    return ptr;
}

int func_800C7B00(void *filter, int paramID, void *param)
{
    ALSave *f = filter;

    switch (paramID) {
        case AL_FILTER_SET_SOURCE:
            f->filter.source = param;
            break;
        case AL_FILTER_SET_DRAM:
            f->dramout = (int)param;
            break;
        default:
            break;
    }
    return 0;
}
