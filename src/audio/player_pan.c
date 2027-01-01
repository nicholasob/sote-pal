#include "sound.h"

/* guess: the file name. PAL has padding on both sides of this function. */

/* Posts an event changing the stereo pan of the targeted sound. */
void soundPlayerSetPan(ALSndPlayer *player, unsigned char pan)
{
    ALEvent evt;
    ALSoundState *states = player->sndState;

    evt.type = AUDIO_EVENT_PAN;
    evt.msg.pan.pan = pan;
    evt.msg.pan.snd = &states[player->target];
    audioEventQueuePost(&player->evtq, &evt, 0);
}
