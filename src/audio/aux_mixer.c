#include "mixer.h"

/* guess: the auxiliary mixer occupies its own unit between the two gaps. */
#define AL_AUX_L_OUT  0x6C0
#define AL_AUX_R_OUT  0x800

Acmd *func_800C7A20(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p)
{
    Acmd *ptr = p;
    ALAuxBus *m = (ALAuxBus *)filter;
    ALFilter **sources = m->sources;
    int i;

    aClearBuffer(ptr++, AL_AUX_L_OUT, outCount << 1);
    aClearBuffer(ptr++, AL_AUX_R_OUT, outCount << 1);

    for (i = 0; i < m->sourceCount; i++) {
        ptr = (sources[i]->handler)(sources[i], outp, outCount, sampleOffset, ptr);
    }
    return ptr;
}

int func_800C79F0(void *filter, int paramID, void *param)
{
    ALAuxBus *m = filter;
    ALFilter **sources = m->sources;

    switch (paramID) {
        case AL_FILTER_ADD_SOURCE:
            sources[m->sourceCount++] = (ALFilter *)param;
            break;
        default:
            break;
    }
    return 0;
}
