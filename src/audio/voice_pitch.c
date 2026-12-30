#include "audio.h"

/* filter command numbers seen in the original */
#define FILTER_ADD_UPDATE 3
#define FILTER_SET_PITCH 7

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

void func_800C8340(Synth *synth, Voice *v, float pitch)
{
    Param *update;
    Filter *f;

    if (v->pvoice) {
        update = func_800BED60();
        if (!update) {
            return;
        }
        update->delta = synth->paramSamples + v->pvoice->offset;
        update->type = FILTER_SET_PITCH;
        update->data.f = pitch;
        update->next = 0;
        f = v->pvoice->channelKnob;
        (*f->setParam)(f, FILTER_ADD_UPDATE, update);
    }
}
