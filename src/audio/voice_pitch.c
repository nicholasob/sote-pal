#include "audio.h"

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

/* Queues an update setting the playback pitch ratio on the voice. */
void synthVoiceSetPitch(Synth *synth, Voice *voice, float pitch)
{
    Param *update;
    Filter *knob;

    if (voice->pvoice) {
        update = synthAllocateUpdate();
        if (!update) {
            return;
        }
        update->sampleTime = synth->paramSamples + voice->pvoice->offset;
        update->type = AL_FILTER_SET_PITCH;
        update->data.f = pitch;
        update->next = 0;
        knob = voice->pvoice->channelKnob;
        (*knob->setParam)(knob, AL_FILTER_ADD_UPDATE, update);
    }
}
