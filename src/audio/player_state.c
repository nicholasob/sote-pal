#include "sound.h"

/* guess: the file name, and that the three functions share a file. There is
 * no padding between them, so each could also be a file of its own. IDO places
 * the definitions in reverse order at -O3. */

/* Posts an event to begin release and stop playback of the targeted sound. */
void soundPlayerStop(ALSndPlayer *player)
{
    ALEvent evt;
    ALSoundState *states = player->sndState;

    evt.type = AUDIO_EVENT_STOP;
    evt.msg.generic.snd = &states[player->target];
    audioEventQueuePost(&player->evtq, &evt, 0);
}

/* Releases a stopped sound slot id and clears target if it pointed to that slot. */
void soundPlayerFree(ALSndPlayer *player, short id)
{
    ALSoundState *states = player->sndState;

    if ((states + id)->state == PLAYBACK_STOPPED) {
        states[id].sound = 0;
        if (id == player->target) {
            player->target = NO_SOUND_SLOT;
        }
    }
}

/* Returns the playback state (PLAYBACK_STOPPED, PLAYBACK_PLAYING or PLAYBACK_RELEASING) of the targeted sound. */
int soundPlayerGetState(ALSndPlayer *player)
{
    ALSoundState *states = player->sndState;

    return (states + player->target)->state;
}
