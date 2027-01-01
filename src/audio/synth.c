#include "mixer.h"

/* guess: the two bare returns are these helpers. The sample conversion
 * serves both synthTimeToAlignedSamples and the frame loop. */
static int synthTimeToSamples(ALSynth *synth, int micros);
static int synthFindNextPlayer(ALSynth *drvr, ALPlayer **client);

/* Initializes the synthesizer buses, optional effect, physical voices and update record pool. */
void synthInit(ALSynth *drvr, ALSynConfig *config)
{
    int i;
    PVoice *pv;
    PVoice *pvoices;
    ALHeap *heap = config->heap;
    ALParam *params;
    ALParam *paramPtr;
    ALSave *save;
    void *sources;
    ALAuxBus *auxBus;
    ALMainBus *mainBus;

    drvr->head = 0;
    drvr->numPVoices = config->maxPVoices;
    drvr->curSamples = 0;
    drvr->paramSamples = 0;
    drvr->outputRate = config->outputRate;
    drvr->maxOutSamples = SYNTH_MAX_OUT_SAMPLES;
    drvr->dma = config->dmaproc;

    save = audioHeapAllocate(0, 0, heap, 1, sizeof(ALSave));
    audioSaveInit(save);
    drvr->outputFilter = (ALFilter *)save;

    auxBus = audioHeapAllocate(0, 0, heap, 1, sizeof(ALAuxBus));
    drvr->auxBus = auxBus;
    drvr->maxAuxBusses = 1;
    sources = audioHeapAllocate(0, 0, heap, config->maxPVoices, 4);
    auxiliaryBusInit(drvr->auxBus, sources, config->maxPVoices);

    mainBus = audioHeapAllocate(0, 0, heap, 1, sizeof(ALMainBus));
    drvr->mainBus = mainBus;
    sources = audioHeapAllocate(0, 0, heap, config->maxPVoices, 4);
    mainBusInit(drvr->mainBus, sources, config->maxPVoices);

    if (config->fxType != AL_FX_NONE) {
        synthAttachEffect(drvr, 0, config, heap);
    } else {
        mainBusSetParameter(drvr->mainBus, AL_FILTER_ADD_SOURCE, drvr->auxBus);
    }

    drvr->pFreeList.next = 0;
    drvr->pFreeList.prev = 0;
    drvr->pLameList.next = 0;
    drvr->pLameList.prev = 0;
    drvr->pAllocList.next = 0;
    drvr->pAllocList.prev = 0;

    /* Allocate each physical voice and chain decoder -> resampler -> envelope mixer -> aux bus. */
    pvoices = audioHeapAllocate(0, 0, heap, config->maxPVoices, sizeof(PVoice));
    for (i = 0; i < config->maxPVoices; i++) {
        pv = &pvoices[i];
        audioLinkInsert(&pv->link, &drvr->pFreeList);
        pv->vvoice = 0;

        loadFilterInit(&pv->decoder, drvr->dma, heap);
        loadFilterSetParameter(&pv->decoder, AL_FILTER_SET_SOURCE, 0);

        resamplerInit(&pv->resampler, heap);
        resamplerSetParameter(&pv->resampler, AL_FILTER_SET_SOURCE, &pv->decoder);

        envelopeMixerInit(&pv->envmixer, heap);
        envelopeMixerSetParameter(&pv->envmixer, AL_FILTER_SET_SOURCE, &pv->resampler);

        auxiliaryBusSetParameter(drvr->auxBus, AL_FILTER_ADD_SOURCE, &pv->envmixer);

        pv->channelKnob = (ALFilter *)&pv->envmixer;
    }

    audioSaveSetParameter(save, AL_FILTER_SET_SOURCE, drvr->mainBus);

    params = audioHeapAllocate(0, 0, heap, config->maxUpdates, sizeof(ALParam));
    drvr->paramList = 0;
    for (i = 0; i < config->maxUpdates; i++) {
        paramPtr = &params[i];
        paramPtr->next = drvr->paramList;
        drvr->paramList = paramPtr;
    }

    drvr->heap = heap;
}

/* Advances audio players and builds RSP command lists for outLen stereo output samples. */
Acmd *synthRenderFrame(Acmd *cmdList, int *cmdLen, short *outBuf, int outLen)
{
    ALPlayer *client;
    int nextDelta;
    int count;
    short outOffset = 0;
    Acmd *cmdPtr;
    Acmd *cmdlEnd = cmdList;
    int sliceSamples;
    short *curOutBuf = outBuf;
    ALSynth *drvr = &gAudioGlobals->drvr;

    if (drvr->head == 0) {
        *cmdLen = 0;
        return cmdList;
    }

    /* Advance any player whose next event falls inside this frame, aligned to 16-sample blocks. */
    for (; (drvr->paramSamples = synthFindNextPlayer(drvr, &client)) - drvr->curSamples < outLen; ) {
        drvr->paramSamples &= ~0xF;
        nextDelta = (*client->handler)(client);
        client->nextSample += synthTimeToSamples(drvr, nextDelta);
    }

    /* Render the frame in slices that fit the RSP DMEM buffers. */
    while (outLen > 0) {
        ALFilter *outputFilter;

        if (outLen > drvr->maxOutSamples) {
            sliceSamples = drvr->maxOutSamples;
        } else {
            sliceSamples = outLen;
        }

        /* Reset RSP segment 0 base address to 0 before rendering this slice. */
        cmdPtr = cmdlEnd;
        cmdPtr->words.w0 = _SHIFTL(A_SEGMENT, 24, 8);
        cmdPtr->words.w1 = 0;

        outputFilter = drvr->outputFilter;
        (*outputFilter->setParam)(outputFilter, AL_FILTER_SET_DRAM, curOutBuf);
        cmdlEnd = (*outputFilter->handler)(outputFilter, &outOffset, sliceSamples, drvr->curSamples, cmdPtr + 1);

        outLen -= sliceSamples;
        curOutBuf += sliceSamples << 1;
        drvr->curSamples += sliceSamples;
    }

    count = (int)(cmdlEnd - cmdList);
    *cmdLen = count;
    synthReclaimVoices(drvr);
    return cmdlEnd;
}

/* Finds the player client due earliest and returns its target sample time. */
static int synthFindNextPlayer(ALSynth *drvr, ALPlayer **client)
{
    int delta = 0x7FFFFFFF;
    ALPlayer *player;

    *client = 0;
    for (player = drvr->head; player != 0; player = player->next) {
        if ((player->nextSample - drvr->curSamples) < delta) {
            *client = player;
            delta = player->nextSample - drvr->curSamples;
        }
    }
    return (*client)->nextSample;
}

/* Pops one update record from the synthesizer free list, or returns null if empty. */
ALParam *synthAllocateUpdate(void)
{
    ALParam *update = 0;

    if (gAudioGlobals->drvr.paramList) {
        update = gAudioGlobals->drvr.paramList;
        gAudioGlobals->drvr.paramList = gAudioGlobals->drvr.paramList->next;
        update->next = 0;
    }
    return update;
}

/* Returns an update record to the synthesizer free list. */
void synthFreeUpdate(ALParam *param)
{
    ALSynth *drvr = &gAudioGlobals->drvr;

    param->next = drvr->paramList;
    drvr->paramList = param;
}

/* Moves all retired physical voices from pLameList back to pFreeList. */
void synthReclaimVoices(ALSynth *drvr)
{
    Link *node;

    while ((node = drvr->pLameList.next) != 0) {
        audioLinkRemove(node);
        audioLinkInsert(node, &drvr->pFreeList);
    }
}

/* Moves a physical voice onto pLameList to be freed after the current audio frame. */
void synthRetireVoice(ALSynth *drvr, PVoice *pvoice)
{
    audioLinkRemove(&pvoice->link);
    audioLinkInsert(&pvoice->link, &drvr->pLameList);
}

/* Converts microseconds to output samples: the nearest one, then down to a whole block of 16. */
int synthTimeToAlignedSamples(ALSynth *synth, int usecs)
{
    return synthTimeToSamples(synth, usecs) & ~0xf;
}

/* Converts a duration in microseconds to rounded output samples. */
static int synthTimeToSamples(ALSynth *synth, int micros)
{
    float samples = (float)micros * (float)synth->outputRate / 1000000.0 + 0.5;
    return (int)samples;
}
