#include "sound.h"

/* guess: the file name, and that the three functions share a file. There is
 * no padding between them, so each could also be a file of its own. IDO places
 * the definitions in reverse order at -O3. */
extern void func_800C7CDC(ALEventQueue *evtq, ALEvent *evt, int delta);

void func_800BFDE0(ALSndPlayer *sndp)
{
    ALEvent evt;
    ALSoundState *sState = sndp->sndState;

    evt.type = 1;
    evt.msg.generic.snd = &sState[sndp->target];
    func_800C7CDC(&sndp->evtq, &evt, 0);
}

void func_800BFD90(ALSndPlayer *sndp, short id)
{
    ALSoundState *sState = sndp->sndState;

    if ((sState + id)->state == 0) {
        sState[id].sound = 0;
        if (id == sndp->target) {
            sndp->target = -1;
        }
    }
}

int func_800BFD70(ALSndPlayer *sndp)
{
    ALSoundState *sState = sndp->sndState;

    return (sState + sndp->target)->state;
}
