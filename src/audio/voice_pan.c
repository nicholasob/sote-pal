#include "audio.h"

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

/* Queues an update setting stereo pan (0 left to 127 right) on the voice. */
void synthVoiceSetPan(Synth *synth, Voice *voice, unsigned char pan)
{
    Param *update;
    Filter *knob;

    if (voice->pvoice) {
        update = synthAllocateUpdate();
        if (!update) {
            return;
        }
        update->sampleTime = synth->paramSamples + voice->pvoice->offset;
        update->type = AL_FILTER_SET_PAN;
        update->data.i = pan;
        update->next = 0;
        knob = voice->pvoice->channelKnob;
        (*knob->setParam)(knob, AL_FILTER_ADD_UPDATE, update);
    }
}
