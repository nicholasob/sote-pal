#include "sound.h"

/* guess: the file name. PAL has padding on both sides of this function. */

/* Allocates a sound slot for sound with default playback settings and returns its index, or NO_SOUND_SLOT if full. */
short soundPlayerAllocate(ALSndPlayer *player, ALSound *sound)
{
    short i;
    ALSoundState *states = player->sndState;

    for (i = 0; i < player->maxSounds; i++) {
        if (states[i].sound == 0) {
            states[i].sound = sound;
            states[i].priority = 5;
            states[i].state = PLAYBACK_STOPPED;
            states[i].pitch = 1.0f;
            states[i].pan = 64;
            states[i].fxMix = 0;
            states[i].vol = (short)(32767 * sound->sampleVolume / 127);
            return i;
        }
    }
    return NO_SOUND_SLOT;
}
