#include "sound.h"

/* guess: the file name. PAL has padding on both sides of this function. */
extern void func_800C7CDC(ALEventQueue *evtq, ALEvent *evt, int delta);

void func_800BFEC0(ALSndPlayer *sndp, float pitch)
{
    ALEvent evt;
    ALSoundState *sState = sndp->sndState;

    evt.type = 4;
    evt.msg.pitch.snd = &sState[sndp->target];
    evt.msg.pitch.pitch = pitch;
    func_800C7CDC(&sndp->evtq, &evt, 0);
}
