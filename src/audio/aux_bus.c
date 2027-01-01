#include "mixer.h"

/* guess: the auxiliary mixer occupies its own unit between the two gaps. */

/* Clears the auxiliary stereo buffers and runs each attached voice filter. */
Acmd *auxiliaryBusRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    ALAuxBus *bus = (ALAuxBus *)filter;
    ALFilter **sources = bus->sources;
    int i;

    aClearBuffer(cmd++, AL_AUX_L_OUT, outCount << 1);
    aClearBuffer(cmd++, AL_AUX_R_OUT, outCount << 1);

    for (i = 0; i < bus->sourceCount; i++) {
        cmd = (sources[i]->handler)(sources[i], outp, outCount, sampleOffset, cmd);
    }
    return cmd;
}

/* Appends a voice filter to the auxiliary audio bus. */
int auxiliaryBusSetParameter(void *filter, int paramID, void *param)
{
    ALAuxBus *bus = filter;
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
