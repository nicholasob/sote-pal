#include "fx.h"

#define AL_TEMP_0    0x000
#define AL_TEMP_1    0x140
#define AL_TEMP_2    0x280
#define AL_AUX_L_OUT 0x6C0
#define AL_AUX_R_OUT 0x800

#define UNITY_PITCH 32768.0f

#define SWAP(in, out) { short t = out; out = in; in = t; }

extern unsigned int func_800BEBC0(void *vaddr);

/* guess: declaration order. IDO emits the bus helpers before their caller at -O3. */
float func_800CCEC0(ALDelay *d, int count);
Acmd *func_800CCF68(ALLowPass *lp, int buff, int count, Acmd *p);
Acmd *func_800CD020(ALFx *r, short *curr_ptr, int buff, int count, Acmd *p);
Acmd *func_800CD1A8(ALFx *r, short *curr_ptr, int buff, int count, Acmd *p);
Acmd *func_800CD334(ALFx *r, ALDelay *d, int buff, int incount, Acmd *p);

Acmd *func_800CD788(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p)
{
    Acmd *ptr = p;
    ALFx *r = (ALFx *)filter;
    ALFilter *f = r->filter.source;
    short i, buff1, buff2, input, output;
    short *in_ptr, *out_ptr, gain, *prev_out_ptr = 0;
    ALDelay *d, *pd;

    ptr = (*f->handler)(f, outp, outCount, sampleOffset, ptr);

    input = AL_AUX_L_OUT;
    output = AL_AUX_R_OUT;
    buff1 = AL_TEMP_0;
    buff2 = AL_TEMP_1;

    aSetBuffer(ptr++, 0, 0, 0, outCount << 1);
    aMix(ptr++, 0, 0xDA83, AL_AUX_L_OUT, input);
    aMix(ptr++, 0, 0x5A82, AL_AUX_R_OUT, input);

    ptr = func_800CD020(r, r->input, input, outCount, ptr);

    aClearBuffer(ptr++, output, outCount << 1);

    for (i = 0; i < r->section_count; i++) {
        d = &r->delay[i];
        in_ptr = &r->input[-d->input];
        out_ptr = &r->input[-d->output];

        if (in_ptr == prev_out_ptr) {
            SWAP(buff1, buff2);
        } else {
            ptr = func_800CD1A8(r, in_ptr, buff1, outCount, ptr);
        }

        ptr = func_800CD334(r, d, buff2, outCount, ptr);

        if (d->ffcoef) {
            aMix(ptr++, 0, (unsigned short)d->ffcoef, buff1, buff2);
            if (!d->rs && !d->lp) {
                ptr = func_800CD020(r, out_ptr, buff2, outCount, ptr);
            }
        }

        if (d->fbcoef) {
            aMix(ptr++, 0, (unsigned short)d->fbcoef, buff2, buff1);
            ptr = func_800CD020(r, in_ptr, buff1, outCount, ptr);
        }

        if (d->lp) {
            ptr = func_800CCF68(d->lp, buff2, outCount, ptr);
        }

        if (!d->rs) {
            ptr = func_800CD020(r, out_ptr, buff2, outCount, ptr);
        }

        gain = d->gain;
        if (gain) {
            aMix(ptr++, 0, (unsigned short)gain, buff2, output);
        }

        pd = d;
        prev_out_ptr = &r->input[pd->output];
    }

    r->input += outCount;
    if (r->input > r->base + r->length) {
        r->input -= r->length;
    }

    aDMEMMove(ptr++, output, input, outCount << 1);

    return ptr;
}

int func_800CD770(void *filter, int paramID, void *param)
{
    if (paramID == AL_FILTER_SET_SOURCE) {
        ((ALFilter *)filter)->source = (ALFilter *)param;
    }
    return 0;
}

int func_800CD558(void *filter, int paramID, void *param)
{
    ALFx *f = (ALFx *)filter;
    int p = (paramID - 2) % 8;
    int s = (paramID - 2) / 8;
    int val = *(int *)param;

    switch (p) {
        case 0:
            f->delay[s].input = val;
            break;
        case 1:
            f->delay[s].output = val;
            break;
        case 3:
            f->delay[s].ffcoef = val;
            break;
        case 2:
            f->delay[s].fbcoef = val;
            break;
        case 4:
            f->delay[s].gain = val;
            break;
        case 5:
            f->delay[s].rsinc = (float)val / 16777215.0f;
            break;
        case 6: {
            ALDelay *d = &f->delay[s];
            d->rsgain = (d->output - d->input) * ((float)val / 173123.404906676);
            break;
        }
        case 7:
            if (f->delay[s].lp) {
                f->delay[s].lp->fc = val;
            }
            break;
        default:
            break;
    }
    return 0;
}

Acmd *func_800CD334(ALFx *r, ALDelay *d, int buff, int incount, Acmd *p)
{
    Acmd *ptr = p;
    int ratio;
    int count;
    int rbuff = AL_TEMP_2;
    short *out_ptr;
    float fincount;
    float fratio;
    float delta;
    int ramalign = 0;
    int length;

    if (d->rs) {
        length = d->output - d->input;
        delta = func_800CCEC0(d, incount);
        delta /= length;
        delta = (int)(delta * UNITY_PITCH);
        delta = delta / UNITY_PITCH;
        fratio = 1.0 - delta;
        fincount = d->rs->delta + (fratio * (float)incount);
        count = (int)fincount;
        d->rs->delta = fincount - (float)count;

        out_ptr = &r->input[-(d->output - d->rsdelta)];
        ramalign = ((int)out_ptr & 0x7) >> 1;
        ptr = func_800CD1A8(r, out_ptr - ramalign, rbuff, count + ramalign, ptr);

        aSetBuffer(ptr++, 0, rbuff + (ramalign << 1), buff, incount << 1);
        ratio = (int)(fratio * UNITY_PITCH);
        aResample(ptr++, d->rs->first, ratio, func_800BEBC0(d->rs->state));
        d->rs->first = 0;
        d->rsdelta += count - incount;
    } else {
        out_ptr = &r->input[-d->output];
        ptr = func_800CD1A8(r, out_ptr, buff, incount, ptr);
    }

    return ptr;
}

Acmd *func_800CD1A8(ALFx *r, short *curr_ptr, int buff, int count, Acmd *p)
{
    Acmd *ptr = p;
    short *updated_ptr;
    int before_end;
    int after_end;
    short *end_ptr;

    end_ptr = r->base + r->length;
    if (curr_ptr < r->base) {
        curr_ptr += r->length;
    }
    updated_ptr = curr_ptr + count;
    if (updated_ptr > end_ptr) {
        before_end = end_ptr - curr_ptr;
        after_end = updated_ptr - end_ptr;

        aSetBuffer(ptr++, 0, buff, 0, before_end << 1);
        aLoadBuffer(ptr++, func_800BEBC0(curr_ptr));
        aSetBuffer(ptr++, 0, buff + (before_end << 1), 0, after_end << 1);
        aLoadBuffer(ptr++, func_800BEBC0(r->base));
    } else {
        aSetBuffer(ptr++, 0, buff, 0, count << 1);
        aLoadBuffer(ptr++, func_800BEBC0(curr_ptr));
    }
    aSetBuffer(ptr++, 0, 0, 0, count << 1);

    return ptr;
}

Acmd *func_800CD020(ALFx *r, short *curr_ptr, int buff, int count, Acmd *p)
{
    Acmd *ptr = p;
    short *updated_ptr;
    int before_end;
    int after_end;
    short *end_ptr;

    end_ptr = r->base + r->length;
    if (curr_ptr < r->base) {
        curr_ptr += r->length;
    }
    updated_ptr = curr_ptr + count;
    if (updated_ptr > end_ptr) {
        before_end = end_ptr - curr_ptr;
        after_end = updated_ptr - end_ptr;

        aSetBuffer(ptr++, 0, 0, buff, before_end << 1);
        aSaveBuffer(ptr++, func_800BEBC0(curr_ptr));
        aSetBuffer(ptr++, 0, 0, buff + (before_end << 1), after_end << 1);
        aSaveBuffer(ptr++, func_800BEBC0(r->base));
        aSetBuffer(ptr++, 0, 0, 0, count << 1);
    } else {
        aSetBuffer(ptr++, 0, 0, buff, count << 1);
        aSaveBuffer(ptr++, func_800BEBC0(curr_ptr));
    }

    return ptr;
}

Acmd *func_800CCF68(ALLowPass *lp, int buff, int count, Acmd *p)
{
    Acmd *ptr = p;

    aSetBuffer(ptr++, 0, buff, buff, count << 1);
    aLoadADPCM(ptr++, 32, func_800BEBC0(lp->fcvec.fccoef));
    aPoleFilter(ptr++, lp->first, lp->fgain, func_800BEBC0(lp->fstate));
    lp->first = 0;

    return ptr;
}

float func_800CCEC0(ALDelay *d, int count)
{
    float val;

    d->rsval += d->rsinc * count;
    d->rsval = (d->rsval > 2.0) ? d->rsval - 4.0 : d->rsval;
    val = d->rsval;
    if (val < 0.0f) {
        val = -val;
    }
    val -= 1.0;
    return d->rsgain * val;
}
