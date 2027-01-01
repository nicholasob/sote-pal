#include "fx.h"

/* Each preset starts with the section count and delay buffer length.
 * The eight integers per section follow the read order in audioEffectInit. */
#define FX_SECTION(in, out, fb, ff, gain, rsinc, rsgain, fc) \
    (in), (out), (fb), (ff), (gain), (rsinc), (rsgain), (fc)

int gEffectSmallRoomParameters[26] = {
    3, 4000,
    FX_SECTION(   0, 2160,  9830, -9830,     0,    0,   0,     0),
    FX_SECTION( 760, 1520,  3276, -3276, 16383,    0,   0,     0),
    FX_SECTION(   0, 2400,  5000,     0,     0,    0,   0, 20480),
};
int gEffectBigRoomParameters[34] = {
    4, 4000,
    FX_SECTION(   0, 2640,  9830, -9830,     0,    0,   0,     0),
    FX_SECTION( 880, 2160,  3276, -3276, 16383,    0,   0,     0),
    FX_SECTION(2640, 3640,  3276, -3276, 16383,    0,   0,     0),
    FX_SECTION(   0, 3760,  8000,     0,     0,    0,   0, 20480),
};
int gEffectEchoParameters[10] = {
    1, 8000,
    FX_SECTION(   0, 7160, 12000,     0, 32767,    0,   0,     0),
};
int gEffectChorusParameters[10] = {
    1, 800,
    FX_SECTION(   0,  200, 16384,     0, 32767, 7600, 700,     0),
};
int gEffectFlangeParameters[10] = {
    1, 800,
    FX_SECTION(   0,  200,     0, 24575, 32767,  380, 500,     0),
};
/* The default reads just the header. */
int gEffectEmptyParameters[2] = { 0, 0 };

#undef FX_SECTION

/* Initializes an audio effect filter, allocating its delay line, sections, modulators and low-pass filters. */
void audioEffectInit(ALFx *fx, ALSynConfig *config, ALHeap *heap)
{
    unsigned short i;
    unsigned short j;
    unsigned short paramIndex;
    int *params = 0;
    ALFilter *filter = (ALFilter *)fx;

    audioFilterInit(filter, 0, audioEffectSetParameter, AUDIO_FILTER_EFFECT);
    filter->handler = audioEffectRender;
    fx->paramHdl = audioEffectSetSection;

    switch (config->fxType) {
        case AL_FX_SMALLROOM:
            params = gEffectSmallRoomParameters;
            break;
        case AL_FX_BIGROOM:
            params = gEffectBigRoomParameters;
            break;
        case AL_FX_ECHO:
            params = gEffectEchoParameters;
            break;
        case AL_FX_CHORUS:
            params = gEffectChorusParameters;
            break;
        case AL_FX_FLANGE:
            params = gEffectFlangeParameters;
            break;
        case AL_FX_CUSTOM:
            params = config->params;
            break;
        default:
            params = gEffectEmptyParameters;
            break;
    }

    paramIndex = 0;
    fx->section_count = params[paramIndex++];
    fx->length = params[paramIndex++];

    fx->delay = audioHeapAllocate(0, 0, heap, fx->section_count, sizeof(ALDelay));
    fx->base = audioHeapAllocate(0, 0, heap, fx->length, sizeof(short));
    fx->input = fx->base;

    for (j = 0; j < fx->length; j++) {
        fx->base[j] = 0;
    }

    /* Configure each delay section and allocate optional modulator and low-pass state. */
    for (i = 0; i < fx->section_count; i++) {
        ALDelay *delay = &fx->delay[i];
        delay->input = params[paramIndex++];
        delay->output = params[paramIndex++];
        delay->fbcoef = params[paramIndex++];
        delay->ffcoef = params[paramIndex++];
        delay->gain = params[paramIndex++];

        if (params[paramIndex]) {
            delay->rsinc = (float)params[paramIndex++] / 16777215.0f;
            delay->rsgain = ((float)params[paramIndex++] / 173123.404906676) * (delay->output - delay->input);
            delay->rsval = 1.0f;
            delay->rsdelta = 0;
            delay->rs = audioHeapAllocate(0, 0, heap, 1, sizeof(ALResampler));
            delay->rs->state = audioHeapAllocate(0, 0, heap, 1, RESAMPLE_STATE_BYTES);
            delay->rs->delta = 0.0f;
            delay->rs->first = A_INIT;
        } else {
            delay->rs = 0;
            paramIndex++;
            paramIndex++;
        }

        if (params[paramIndex]) {
            delay->lp = audioHeapAllocate(0, 0, heap, 1, sizeof(ALLowPass));
            delay->lp->fstate = audioHeapAllocate(0, 0, heap, 1, LOWPASS_STATE_BYTES);
            delay->lp->fc = params[paramIndex++];
            audioLowPassInit(delay->lp);
        } else {
            delay->lp = 0;
            paramIndex++;
        }
    }
}
