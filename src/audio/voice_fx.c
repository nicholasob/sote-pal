#include "audio.h"

/* filter command numbers seen in the original */
#define FILTER_ADD_UPDATE 3
#define FILTER_SET_FXAMT 16

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

void func_800C83D0(Synth *synth, Voice *v, unsigned char amount)
{
    Param *update;
    Filter *f;

    if (v->pvoice) {
        update = func_800BED60();
        if (!update) {
            return;
        }
        update->delta = synth->paramSamples + v->pvoice->offset;
        update->type = FILTER_SET_FXAMT;
        /* guess: the sign test is dead for an unsigned byte but present */
        if (amount < 0) {
            update->data.i = -amount;
        } else {
            update->data.i = amount;
        }
        update->next = 0;
        f = v->pvoice->channelKnob;
        (*f->setParam)(f, FILTER_ADD_UPDATE, update);
    }
}
