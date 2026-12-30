#include "fx.h"

/* Each preset starts with the section count and delay buffer length.
 * The eight integers per section follow the read order in func_800C5930. */
#define FX_SECTION(in, out, fb, ff, gain, rsinc, rsgain, fc) \
    (in), (out), (fb), (ff), (gain), (rsinc), (rsgain), (fc)

int D_800E9B10[26] = {
    3, 4000,
    FX_SECTION(   0, 2160,  9830, -9830,     0,    0,   0,     0),
    FX_SECTION( 760, 1520,  3276, -3276, 16383,    0,   0,     0),
    FX_SECTION(   0, 2400,  5000,     0,     0,    0,   0, 20480),
};
int D_800E9B78[34] = {
    4, 4000,
    FX_SECTION(   0, 2640,  9830, -9830,     0,    0,   0,     0),
    FX_SECTION( 880, 2160,  3276, -3276, 16383,    0,   0,     0),
    FX_SECTION(2640, 3640,  3276, -3276, 16383,    0,   0,     0),
    FX_SECTION(   0, 3760,  8000,     0,     0,    0,   0, 20480),
};
int D_800E9C00[10] = {
    1, 8000,
    FX_SECTION(   0, 7160, 12000,     0, 32767,    0,   0,     0),
};
int D_800E9C28[10] = {
    1, 800,
    FX_SECTION(   0,  200, 16384,     0, 32767, 7600, 700,     0),
};
int D_800E9C50[10] = {
    1, 800,
    FX_SECTION(   0,  200,     0, 24575, 32767,  380, 500,     0),
};
/* The default reads just the header. */
int D_800E9C78[2] = { 0, 0 };

#undef FX_SECTION

void func_800C5930(ALFx *r, ALSynConfig *c, ALHeap *hp)
{
    unsigned short i;
    unsigned short j;
    unsigned short p;
    int *param = 0;
    ALFilter *f = (ALFilter *)r;

    func_800CCEA0(f, 0, func_800CD770, 5);
    f->handler = func_800CD788;
    r->paramHdl = func_800CD558;

    switch (c->fxType) {
        case AL_FX_SMALLROOM:
            param = D_800E9B10;
            break;
        case AL_FX_BIGROOM:
            param = D_800E9B78;
            break;
        case AL_FX_ECHO:
            param = D_800E9C00;
            break;
        case AL_FX_CHORUS:
            param = D_800E9C28;
            break;
        case AL_FX_FLANGE:
            param = D_800E9C50;
            break;
        case AL_FX_CUSTOM:
            param = c->params;
            break;
        default:
            param = D_800E9C78;
            break;
    }

    p = 0;
    r->section_count = param[p++];
    r->length = param[p++];

    r->delay = func_800BE820(0, 0, hp, r->section_count, sizeof(ALDelay));
    r->base = func_800BE820(0, 0, hp, r->length, sizeof(short));
    r->input = r->base;

    for (j = 0; j < r->length; j++) {
        r->base[j] = 0;
    }

    for (i = 0; i < r->section_count; i++) {
        ALDelay *d = &r->delay[i];
        d->input = param[p++];
        d->output = param[p++];
        d->fbcoef = param[p++];
        d->ffcoef = param[p++];
        d->gain = param[p++];

        if (param[p]) {
            d->rsinc = (float)param[p++] / 16777215.0f;
            d->rsgain = ((float)param[p++] / 173123.404906676) * (d->output - d->input);
            d->rsval = 1.0f;
            d->rsdelta = 0;
            d->rs = func_800BE820(0, 0, hp, 1, sizeof(ALResampler));
            d->rs->state = func_800BE820(0, 0, hp, 1, 0x20);
            d->rs->delta = 0.0f;
            d->rs->first = 1;
        } else {
            d->rs = 0;
            p++;
            p++;
        }

        if (param[p]) {
            d->lp = func_800BE820(0, 0, hp, 1, sizeof(ALLowPass));
            d->lp->fstate = func_800BE820(0, 0, hp, 1, 8);
            d->lp->fc = param[p++];
            func_800C5890(d->lp);
        } else {
            d->lp = 0;
            p++;
        }
    }
}
