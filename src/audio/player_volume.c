#include "sound.h"

/* guess: the file name, and that both functions share a file. There is no
 * padding between them, so each could also be a file of its own. IDO places
 * the definitions in reverse order at -O3. */
extern void func_800C7CDC(ALEventQueue *evtq, ALEvent *evt, int delta);

void func_800BFE60(ALSndPlayer *sndp, short vol)
{
    ALEvent evt;
    ALSoundState *sState = sndp->sndState;

    evt.type = 3;
    evt.msg.vol.snd = &sState[sndp->target];
    evt.msg.vol.vol = vol;
    func_800C7CDC(&sndp->evtq, &evt, 0);
}

void func_800BFE30(ALSndPlayer *sndp, short id, unsigned char priority)
{
    ALSoundState *sState = sndp->sndState;

    sState[id].priority = priority;
}
