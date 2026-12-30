#include "audio.h"

/* filter command numbers seen in the original */
#define FILTER_ADD_UPDATE 3
#define FILTER_FREE_VOICE 0

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

void func_800C84F0(Synth *synth, Voice *voice)
{
    Filter *f;
    Param *update;

    if (voice->pvoice) {
        if (voice->pvoice->offset) {
            update = func_800BED60();
            if (!update) {
                return;
            }
            update->delta = synth->paramSamples + voice->pvoice->offset;
            update->type = FILTER_FREE_VOICE;
            update->data.p = voice->pvoice;
            f = voice->pvoice->channelKnob;
            (*f->setParam)(f, FILTER_ADD_UPDATE, update);
        } else {
            func_800BECB0(synth, voice->pvoice);
        }
        voice->pvoice = 0;
    }
}
