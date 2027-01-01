#include "sound.h"

/* Selects the sound slot id targeted by subsequent sound player control calls. */
void soundPlayerSelect(ALSndPlayer *player, short id)
{
    player->target = id;
}
