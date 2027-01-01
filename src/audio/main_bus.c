#include "mixer.h"

/* Clears the main stereo buffers, runs each source, and mixes auxiliary outputs into main. */
Acmd *mainBusRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    ALMainBus *bus = (ALMainBus *)filter;
    ALFilter **sources = bus->sources;
    int i;

    aClearBuffer(cmd++, AL_MAIN_L_OUT, outCount << 1);
    aClearBuffer(cmd++, AL_MAIN_R_OUT, outCount << 1);

    for (i = 0; i < bus->sourceCount; i++) {
        cmd = (sources[i]->handler)(sources[i], outp, outCount, sampleOffset, cmd);
        aSetBuffer(cmd++, 0, 0, 0, outCount << 1);
        aMix(cmd++, 0, MIX_UNITY_GAIN, AL_AUX_L_OUT, AL_MAIN_L_OUT);
        aMix(cmd++, 0, MIX_UNITY_GAIN, AL_AUX_R_OUT, AL_MAIN_R_OUT);
    }
    return cmd;
}

/* Appends an upstream source filter to the main audio bus. */
int mainBusSetParameter(void *filter, int paramID, void *param)
{
    ALMainBus *bus = filter;
    ALFilter **sources = bus->sources;

    switch (paramID) {
        case AL_FILTER_ADD_SOURCE:
            sources[bus->sourceCount++] = (ALFilter *)param;
            break;
        default:
            break;
    }
    return 0;
}
