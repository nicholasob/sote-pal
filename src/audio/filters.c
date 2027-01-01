#include "mixer.h"

/* Builds the Q14 one-pole low-pass gain and 8-tap coefficient table from cutoff fc. */
/* guess: declaration order. IDO emits these filters in reverse at -O3. */
void audioLowPassInit(ALLowPass *lowPass)
{
    int i, scaled;
    short coeff;
    double power, scale;

    scaled = lowPass->fc * 0x4000;
    coeff = scaled >> 15;
    lowPass->fgain = 0x4000 - coeff;
    lowPass->first = A_INIT;
    for (i = 0; i < 8; i++) {
        lowPass->fcvec.fccoef[i] = 0;
    }
    lowPass->fcvec.fccoef[i++] = coeff;
    scale = (double)coeff / 16384.0;
    power = scale;
    for (; i < 16; i++) {
        power *= scale;
        lowPass->fcvec.fccoef[i] = (short)(power * 16384.0);
    }
}

/* Initializes an envelope mixer filter and allocates its 80-byte RSP state buffer. */
void envelopeMixerInit(ALEnvMixer *mixer, ALHeap *heap)
{
    audioFilterInit(&mixer->filter, envelopeMixerRender, envelopeMixerSetParameter, AUDIO_FILTER_ENVELOPE);
    mixer->state = audioHeapAllocate(0, 0, heap, 1, ENVMIX_STATE_BYTES);
    mixer->first = 1;
    mixer->motion = AL_STOPPED;
    mixer->volume = 1;
    mixer->ltgt = 1;
    mixer->rtgt = 1;
    mixer->cvolL = 1;
    mixer->cvolR = 1;
    mixer->dryamt = 0;
    mixer->wetamt = 0;
    mixer->lratm = 1;
    mixer->lratl = 0;
    mixer->delta = 0;
    mixer->segEnd = 0;
    mixer->pan = 0;
    mixer->ctrlList = 0;
    mixer->ctrlTail = 0;
    mixer->sources = 0;
}

/* Initializes a wave load/decode filter, allocating decode and loop states and its DMA callback. */
void loadFilterInit(ALLoadFilter *loader, ALDMANew dmaNew, ALHeap *heap)
{
    audioFilterInit(&loader->filter, loadFilterRenderAdpcm, loadFilterSetParameter, AUDIO_FILTER_LOAD);
    loader->state = audioHeapAllocate(0, 0, heap, 1, ADPCM_STATE_BYTES);
    loader->lstate = audioHeapAllocate(0, 0, heap, 1, ADPCM_STATE_BYTES);
    loader->dma = dmaNew(&loader->dmaState);
    loader->lastsam = 0;
    loader->first = A_INIT;
    loader->memin = 0;
}

/* Initializes a pitch resampler filter and allocates its 32-byte RSP state buffer. */
void resamplerInit(ALResampler *resampler, ALHeap *heap)
{
    audioFilterInit(&resampler->filter, resamplerRender, resamplerSetParameter, AUDIO_FILTER_RESAMPLE);
    resampler->state = audioHeapAllocate(0, 0, heap, 1, RESAMPLE_STATE_BYTES);
    resampler->first = A_INIT;
    resampler->motion = AL_STOPPED;
    resampler->upitch = 0;
    resampler->ctrlList = 0;
    resampler->ctrlTail = 0;
    resampler->delta = 0.0f;
    resampler->ratio = 1.0f;
}

/* Initializes an auxiliary effect send bus filter with a source list of maxSources slots. */
void auxiliaryBusInit(ALAuxBus *bus, void *sources, int maxSources)
{
    audioFilterInit(&bus->filter, auxiliaryBusRender, auxiliaryBusSetParameter, AUDIO_FILTER_AUX_BUS);
    bus->sourceCount = 0;
    bus->maxSources = maxSources;
    bus->sources = (ALFilter **)sources;
}

/* Initializes the main stereo output bus filter with a source list of maxSources slots. */
void mainBusInit(ALMainBus *bus, void *sources, int maxSources)
{
    audioFilterInit(&bus->filter, mainBusRender, mainBusSetParameter, AUDIO_FILTER_MAIN_BUS);
    bus->sourceCount = 0;
    bus->maxSources = maxSources;
    bus->sources = (ALFilter **)sources;
}

/* Initializes the final output filter that interleaves and writes stereo samples to memory. */
void audioSaveInit(ALSave *save)
{
    audioFilterInit(&save->filter, audioSaveRender, audioSaveSetParameter, AUDIO_FILTER_SAVE);
    save->dramout = 0;
    save->first = 1;
}
