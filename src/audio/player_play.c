#include "sound.h"

/* guess: the file name. PAL has padding on both sides of this function. */
extern void func_800C7CDC(ALEventQueue *evtq, ALEvent *evt, int delta);

void func_800BFF80(ALSndPlayer *sndp)
{
    ALEvent evt;
    ALSoundState *sState = sndp->sndState;

    if ((sState + sndp->target)->state == 0) {
        evt.type = 0;
        evt.msg.generic.snd = &sState[sndp->target];
        func_800C7CDC(&sndp->evtq, &evt, 0);
    }
}
