#include "audio.h"

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

/* Queues a volume ramp to volume over micros microseconds on the voice. */
void synthVoiceSetVolume(ALSynth *synth, Voice *voice, short volume, int micros)
{
    ALParam *update;
    ALFilter *knob;

    if (voice->pvoice) {
        update = synthAllocateUpdate();
        if (!update) {
            return;
        }
        update->sampleTime = synth->paramSamples + voice->pvoice->offset;
        update->type = AL_FILTER_SET_VOLUME;
        update->data.i = volume;
        update->moredata.i = synthTimeToAlignedSamples(synth, micros);
        update->next = 0;
        knob = voice->pvoice->channelKnob;
        (*knob->setParam)(knob, AL_FILTER_ADD_UPDATE, update);
    }
}
