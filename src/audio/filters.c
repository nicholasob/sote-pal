#include "mixer.h"

/* guess: declaration order. IDO emits these filters in reverse at -O3. */
void func_800C5890(ALLowPass *f)
{
    int i, temp;
    short ic;
    double r, fscale;

    temp = f->fc * 0x4000;
    ic = temp >> 15;
    f->fgain = 0x4000 - ic;
    f->first = 1;
    for (i = 0; i < 8; i++) {
        f->fcvec.fccoef[i] = 0;
    }
    f->fcvec.fccoef[i++] = ic;
    fscale = (double)ic / 16384.0;
    r = fscale;
    for (; i < 16; i++) {
        r *= fscale;
        f->fcvec.fccoef[i] = (short)(r * 16384.0);
    }
}

void func_800C57EC(ALEnvMixer *e, ALHeap *hp)
{
    func_800CCEA0(&e->filter, func_800C749C, func_800C6EA4, 4);
    e->state = func_800BE820(0, 0, hp, 1, 0x50);
    e->first = 1;
    e->motion = 0;
    e->volume = 1;
    e->ltgt = 1;
    e->rtgt = 1;
    e->cvolL = 1;
    e->cvolR = 1;
    e->dryamt = 0;
    e->wetamt = 0;
    e->lratm = 1;
    e->lratl = 0;
    e->delta = 0;
    e->segEnd = 0;
    e->pan = 0;
    e->ctrlList = 0;
    e->ctrlTail = 0;
    e->sources = 0;
}

void func_800C5744(ALLoadFilter *f, ALDMANew dmaNew, ALHeap *hp)
{
    func_800CCEA0(&f->filter, func_800C65EC, func_800C5F40, 0);
    f->state = func_800BE820(0, 0, hp, 1, 0x20);
    f->lstate = func_800BE820(0, 0, hp, 1, 0x20);
    f->dma = dmaNew(&f->dmaState);
    f->lastsam = 0;
    f->first = 1;
    f->memin = 0;
}

void func_800C56BC(ALResampler *r, ALHeap *hp)
{
    func_800CCEA0(&r->filter, func_800C6B7C, func_800C6A90, 1);
    r->state = func_800BE820(0, 0, hp, 1, 0x20);
    r->first = 1;
    r->motion = 0;
    r->upitch = 0;
    r->ctrlList = 0;
    r->ctrlTail = 0;
    r->delta = 0.0f;
    r->ratio = 1.0f;
}

void func_800C5668(ALAuxBus *m, void *ptr, int len)
{
    func_800CCEA0(&m->filter, func_800C7A20, func_800C79F0, 6);
    m->sourceCount = 0;
    m->maxSources = len;
    m->sources = (ALFilter **)ptr;
}

void func_800C5614(ALMainBus *m, void *ptr, int len)
{
    func_800CCEA0(&m->filter, func_800C5E20, func_800C5DF0, 7);
    m->sourceCount = 0;
    m->maxSources = len;
    m->sources = (ALFilter **)ptr;
}

void func_800C55D0(ALSave *f)
{
    func_800CCEA0(&f->filter, func_800C7B34, func_800C7B00, 3);
    f->dramout = 0;
    f->first = 1;
}
