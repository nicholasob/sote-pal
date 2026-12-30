#include "audio.h"

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

void func_800C82A0(ALSynth *synth, Voice *v, short volume, int t)
{
    ALParam *update;
    ALFilter *f;

    if (v->pvoice) {
        update = func_800BED60();
        if (!update) {
            return;
        }
        update->delta = synth->paramSamples + v->pvoice->offset;
        update->type = AL_FILTER_SET_VOLUME;
        update->data.i = volume;
        update->moredata.i = func_800BEC58(synth, t);
        update->next = 0;
        f = v->pvoice->channelKnob;
        (*f->setParam)(f, AL_FILTER_ADD_UPDATE, update);
    }
}
