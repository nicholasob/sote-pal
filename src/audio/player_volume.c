#include "sound.h"

/* guess: the file name, and that both functions share a file. There is no
 * padding between them, so each could also be a file of its own. IDO places
 * the definitions in reverse order at -O3. */

/* Posts an event changing the volume of the targeted sound. */
void soundPlayerSetVolume(ALSndPlayer *player, short volume)
{
    ALEvent evt;
    ALSoundState *states = player->sndState;

    evt.type = AUDIO_EVENT_VOLUME;
    evt.msg.vol.snd = &states[player->target];
    evt.msg.vol.vol = volume;
    audioEventQueuePost(&player->evtq, &evt, 0);
}

/* Sets the priority of sound slot id, without an event. It counts from the next start of the sound. */
void soundPlayerSetPriority(ALSndPlayer *player, short id, unsigned char priority)
{
    ALSoundState *states = player->sndState;

    states[id].priority = priority;
}
