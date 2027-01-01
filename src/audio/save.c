#include "mixer.h"

/* Runs the upstream filter, interleaves left and right main buffers, and saves them to memory. */
Acmd *audioSaveRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList)
{
    Acmd *ptr = cmdList;
    ALSave *save = (ALSave *)filter;
    ALFilter *source = save->filter.source;

    ptr = (source->handler)(source, outp, outCount, sampleOffset, ptr);

    aSetBuffer(ptr++, 0, 0, 0, outCount << 1);
    aInterleave(ptr++, AL_MAIN_L_OUT, AL_MAIN_R_OUT);
    aSetBuffer(ptr++, 0, 0, 0, outCount << 2);
    aSaveBuffer(ptr++, save->dramout);
    return ptr;
}

/* Sets the upstream source filter or destination buffer address of the save filter. */
int audioSaveSetParameter(void *filter, int paramID, void *param)
{
    ALSave *save = filter;

    switch (paramID) {
        case AL_FILTER_SET_SOURCE:
            save->filter.source = param;
            break;
        case AL_FILTER_SET_DRAM:
            save->dramout = (int)param;
            break;
        default:
            break;
    }
    return 0;
}
