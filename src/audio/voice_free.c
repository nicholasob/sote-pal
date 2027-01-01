#include "audio.h"

/* guess: file name. PAL has padding in front of this function, so it starts a unit of its own. */

/* Releases the physical voice immediately or schedules its release after a pending steal fade. */
void synthVoiceFree(Synth *synth, Voice *voice)
{
    Filter *knob;
    Param *update;

    if (voice->pvoice) {
        if (voice->pvoice->offset) {
            update = synthAllocateUpdate();
            if (!update) {
                return;
            }
            update->sampleTime = synth->paramSamples + voice->pvoice->offset;
            update->type = AL_FILTER_FREE_VOICE;
            update->data.p = voice->pvoice;
            knob = voice->pvoice->channelKnob;
            (*knob->setParam)(knob, AL_FILTER_ADD_UPDATE, update);
        } else {
            synthRetireVoice(synth, voice->pvoice);
        }
        voice->pvoice = 0;
    }
}
