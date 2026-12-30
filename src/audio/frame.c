#include "mixer.h"

/* guess: the two bare returns are these helpers. The sample conversion
 * serves both func_800BEC58 and the frame loop. */
static int func_800BEC50(ALSynth *synth, int micros);
static int func_800BED90(ALSynth *drvr, ALPlayer **client);

void func_800BF020(ALSynth *drvr, ALSynConfig *c)
{
    int i;
    PVoice *pv;
    PVoice *pvoices;
    ALHeap *hp = c->heap;
    ALParam *params;
    ALParam *paramPtr;
    ALSave *save;
    void *sources;
    ALAuxBus *auxBus;
    ALMainBus *mainBus;

    drvr->head = 0;
    drvr->numPVoices = c->maxPVoices;
    drvr->curSamples = 0;
    drvr->paramSamples = 0;
    drvr->outputRate = c->outputRate;
    drvr->maxOutSamples = 160;
    drvr->dma = c->dmaproc;

    save = func_800BE820(0, 0, hp, 1, sizeof(ALSave));
    func_800C55D0(save);
    drvr->outputFilter = (ALFilter *)save;

    auxBus = func_800BE820(0, 0, hp, 1, sizeof(ALAuxBus));
    drvr->auxBus = auxBus;
    drvr->maxAuxBusses = 1;
    sources = func_800BE820(0, 0, hp, c->maxPVoices, 4);
    func_800C5668(drvr->auxBus, sources, c->maxPVoices);

    mainBus = func_800BE820(0, 0, hp, 1, sizeof(ALMainBus));
    drvr->mainBus = mainBus;
    sources = func_800BE820(0, 0, hp, c->maxPVoices, 4);
    func_800C5614(drvr->mainBus, sources, c->maxPVoices);

    if (c->fxType != 0) {
        func_800C5D50(drvr, 0, c, hp);
    } else {
        func_800C5DF0(drvr->mainBus, AL_FILTER_ADD_SOURCE, drvr->auxBus);
    }

    drvr->pFreeList.next = 0;
    drvr->pFreeList.prev = 0;
    drvr->pLameList.next = 0;
    drvr->pLameList.prev = 0;
    drvr->pAllocList.next = 0;
    drvr->pAllocList.prev = 0;

    pvoices = func_800BE820(0, 0, hp, c->maxPVoices, sizeof(PVoice));
    for (i = 0; i < c->maxPVoices; i++) {
        pv = &pvoices[i];
        func_800BE8B0(&pv->link, &drvr->pFreeList);
        pv->vvoice = 0;

        func_800C5744(&pv->decoder, drvr->dma, hp);
        func_800C5F40(&pv->decoder, AL_FILTER_SET_SOURCE, 0);

        func_800C56BC(&pv->resampler, hp);
        func_800C6A90(&pv->resampler, AL_FILTER_SET_SOURCE, &pv->decoder);

        func_800C57EC(&pv->envmixer, hp);
        func_800C6EA4(&pv->envmixer, AL_FILTER_SET_SOURCE, &pv->resampler);

        func_800C79F0(drvr->auxBus, AL_FILTER_ADD_SOURCE, &pv->envmixer);

        pv->channelKnob = (ALFilter *)&pv->envmixer;
    }

    func_800C7B00(save, AL_FILTER_SET_SOURCE, drvr->mainBus);

    params = func_800BE820(0, 0, hp, c->maxUpdates, sizeof(ALParam));
    drvr->paramList = 0;
    for (i = 0; i < c->maxUpdates; i++) {
        paramPtr = &params[i];
        paramPtr->next = drvr->paramList;
        drvr->paramList = paramPtr;
    }

    drvr->heap = hp;
}

Acmd *func_800BED98(Acmd *cmdList, int *cmdLen, short *outBuf, int outLen)
{
    ALPlayer *client;
    int nextDelta;
    int count;
    short tmp = 0;
    Acmd *cmdPtr;
    Acmd *cmdlEnd = cmdList;
    int nOut;
    short *lOutBuf = outBuf;
    ALSynth *drvr = &D_800E90D0->drvr;

    if (drvr->head == 0) {
        *cmdLen = 0;
        return cmdList;
    }

    for (; (drvr->paramSamples = func_800BED90(drvr, &client)) - drvr->curSamples < outLen; ) {
        drvr->paramSamples &= ~0xF;
        nextDelta = (*client->handler)(client);
        client->samplesLeft += func_800BEC50(drvr, nextDelta);
    }

    while (outLen > 0) {
        ALFilter *f;

        if (outLen > drvr->maxOutSamples) {
            nOut = drvr->maxOutSamples;
        } else {
            nOut = outLen;
        }

        cmdPtr = cmdlEnd;
        cmdPtr->words.w0 = 0x07000000;
        cmdPtr->words.w1 = 0;

        f = drvr->outputFilter;
        (*f->setParam)(f, AL_FILTER_SET_DRAM, lOutBuf);
        cmdlEnd = (*f->handler)(f, &tmp, nOut, drvr->curSamples, cmdPtr + 1);

        outLen -= nOut;
        lOutBuf += nOut << 1;
        drvr->curSamples += nOut;
    }

    count = (int)(cmdlEnd - cmdList);
    *cmdLen = count;
    func_800BECE8(drvr);
    return cmdlEnd;
}

static int func_800BED90(ALSynth *drvr, ALPlayer **client)
{
    int delta = 0x7FFFFFFF;
    ALPlayer *cl;

    *client = 0;
    for (cl = drvr->head; cl != 0; cl = cl->next) {
        if ((cl->samplesLeft - drvr->curSamples) < delta) {
            *client = cl;
            delta = cl->samplesLeft - drvr->curSamples;
        }
    }
    return (*client)->samplesLeft;
}

ALParam *func_800BED60(void)
{
    ALParam *update = 0;

    if (D_800E90D0->drvr.paramList) {
        update = D_800E90D0->drvr.paramList;
        D_800E90D0->drvr.paramList = D_800E90D0->drvr.paramList->next;
        update->next = 0;
    }
    return update;
}

void func_800BED48(ALParam *param)
{
    ALSynth *drvr = &D_800E90D0->drvr;

    param->next = drvr->paramList;
    drvr->paramList = param;
}

void func_800BECE8(ALSynth *drvr)
{
    Link *dl;

    while ((dl = drvr->pLameList.next) != 0) {
        func_800BE880(dl);
        func_800BE8B0(dl, &drvr->pFreeList);
    }
}

void func_800BECB0(ALSynth *drvr, PVoice *pvoice)
{
    func_800BE880(&pvoice->link);
    func_800BE8B0(&pvoice->link, &drvr->pLameList);
}

int func_800BEC58(ALSynth *s, int usecs)
{
    return func_800BEC50(s, usecs) & ~0xf;
}

static int func_800BEC50(ALSynth *synth, int micros)
{
    float tmp = (float)micros * (float)synth->outputRate / 1000000.0 + 0.5;
    return (int)tmp;
}
