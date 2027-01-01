#include "audio.h"

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

/* Queues an update to start playing a wave table on the voice. */
void synthVoiceStart(Synth *synth, Voice *voice, void *table)
{
    Param *update;
    Filter *knob;

    if (voice->pvoice) {
        update = synthAllocateUpdate();
        if (!update) {
            return;
        }
        update->sampleTime = synth->paramSamples + voice->pvoice->offset;
        update->type = AL_FILTER_START_VOICE;
        update->data.p = table;
        update->next = 0;
        update->unity = voice->unityPitch;
        knob = voice->pvoice->channelKnob;
        (*knob->setParam)(knob, AL_FILTER_ADD_UPDATE, update);
    }
}
