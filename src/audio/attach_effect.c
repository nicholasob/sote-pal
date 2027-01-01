#include "mixer.h"

/* guess: effect creation ends a separate unit before the main bus. */

/* Initializes an auxiliary bus effect and wires it between auxBus and mainBus. */
void *synthAttachEffect(ALSynth *synth, short bus, ALSynConfig *config, ALHeap *heap)
{
    audioEffectInit(&synth->auxBus[bus].fx, config, heap);
    audioEffectSetParameter(&synth->auxBus[bus].fx, AL_FILTER_SET_SOURCE, &synth->auxBus[bus]);
    mainBusSetParameter(synth->mainBus, AL_FILTER_ADD_SOURCE, &synth->auxBus[bus].fx);
    return &synth->auxBus[bus].fx;
}
