#include "sound.h"

/* guess: the file name. PAL has padding on both sides of this function. */

/* Posts an event to start playing the targeted sound if it is currently stopped. */
void soundPlayerPlay(ALSndPlayer *player)
{
    ALEvent evt;
    ALSoundState *states = player->sndState;

    if ((states + player->target)->state == PLAYBACK_STOPPED) {
        evt.type = AUDIO_EVENT_PLAY;
        evt.msg.generic.snd = &states[player->target];
        audioEventQueuePost(&player->evtq, &evt, 0);
    }
}
