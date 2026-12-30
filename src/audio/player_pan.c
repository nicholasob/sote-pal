#include "sound.h"

/* guess: the file name. PAL has padding on both sides of this function. */
extern void func_800C7CDC(ALEventQueue *evtq, ALEvent *evt, int delta);

void func_800BFF20(ALSndPlayer *sndp, unsigned char pan)
{
    ALEvent evt;
    ALSoundState *sState = sndp->sndState;

    evt.type = 2;
    evt.msg.pan.pan = pan;
    evt.msg.pan.snd = &sState[sndp->target];
    func_800C7CDC(&sndp->evtq, &evt, 0);
}
