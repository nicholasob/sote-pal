#include "mixer.h"

/* guess: effect creation ends a separate unit before the main bus. */

void *func_800C5D50(ALSynth *s, short bus, ALSynConfig *c, ALHeap *hp)
{
    func_800C5930(&s->auxBus[bus].fx, c, hp);
    func_800CD770(&s->auxBus[bus].fx, AL_FILTER_SET_SOURCE, &s->auxBus[bus]);
    func_800C5DF0(s->mainBus, AL_FILTER_ADD_SOURCE, &s->auxBus[bus].fx);
    return &s->auxBus[bus].fx;
}
