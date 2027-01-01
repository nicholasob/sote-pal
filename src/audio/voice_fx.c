#include "audio.h"

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

/* Queues an update setting the wet effect send amount on the voice. */
void synthVoiceSetEffectMix(Synth *synth, Voice *voice, unsigned char amount)
{
    Param *update;
    Filter *knob;

    if (voice->pvoice) {
        update = synthAllocateUpdate();
        if (!update) {
            return;
        }
        update->sampleTime = synth->paramSamples + voice->pvoice->offset;
        update->type = AL_FILTER_SET_FXAMT;
        /* Original PAL code keeps this dead sign test on an unsigned byte. */
        if (amount < 0) {
            update->data.i = -amount;
        } else {
            update->data.i = amount;
        }
        update->next = 0;
        knob = voice->pvoice->channelKnob;
        (*knob->setParam)(knob, AL_FILTER_ADD_UPDATE, update);
    }
}
