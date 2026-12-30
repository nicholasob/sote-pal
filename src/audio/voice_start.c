#include "audio.h"

/* filter command numbers seen in the original */
#define FILTER_ADD_UPDATE 3
#define FILTER_START_VOICE 14

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

void func_800C8180(Synth *synth, Voice *v, void *table)
{
    Param *update;
    Filter *f;

    if (v->pvoice) {
        update = func_800BED60();
        if (!update) {
            return;
        }
        update->delta = synth->paramSamples + v->pvoice->offset;
        update->type = FILTER_START_VOICE;
        update->data.p = table;
        update->next = 0;
        update->unity = v->unityPitch;
        f = v->pvoice->channelKnob;
        (*f->setParam)(f, FILTER_ADD_UPDATE, update);
    }
}
