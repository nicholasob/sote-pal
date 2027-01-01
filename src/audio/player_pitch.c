#include "sound.h"

/* guess: the file name. PAL has padding on both sides of this function. */

/* Posts an event changing the playback pitch of the targeted sound. */
void soundPlayerSetPitch(ALSndPlayer *player, float pitch)
{
    ALEvent evt;
    ALSoundState *states = player->sndState;

    evt.type = AUDIO_EVENT_PITCH;
    evt.msg.pitch.snd = &states[player->target];
    evt.msg.pitch.pitch = pitch;
    audioEventQueuePost(&player->evtq, &evt, 0);
}
