#include "sound.h"

/* guess: the file name. PAL has padding on both sides of this function. */

short func_800BFCB0(ALSndPlayer *sndp, ALSound *sound)
{
    short i;
    ALSoundState *sState = sndp->sndState;

    for (i = 0; i < sndp->maxSounds; i++) {
        if (sState[i].sound == 0) {
            sState[i].sound = sound;
            sState[i].priority = 5;
            sState[i].state = 0;
            sState[i].pitch = 1.0f;
            sState[i].pan = 64;
            sState[i].fxMix = 0;
            sState[i].vol = (short)(32767 * sound->sampleVolume / 127);
            return i;
        }
    }
    return -1;
}
