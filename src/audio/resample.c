#include "fx.h"

#define AL_DECODER_OUT 0x140
#define UNITY_PITCH    32768.0f
#define MAX_RATIO      1.99996

extern unsigned int func_800BEBC0(void *vaddr);

Acmd *func_800C6B7C(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p)
{
    ALResampler *r = (ALResampler *)filter;
    Acmd *ptr = p;
    short inp;
    int inCount;
    ALFilter *f = r->filter.source;
    int incr;
    float finCount;

    inp = AL_DECODER_OUT;

    if (outCount == 0) {
        return ptr;
    }

    if (r->upitch) {
        ptr = (*f->handler)(f, &inp, outCount, sampleOffset, ptr);
        aDMEMMove(ptr++, inp, *outp, outCount << 1);
    } else {
        if (r->ratio > MAX_RATIO) {
            r->ratio = MAX_RATIO;
        }

        r->ratio = (int)(r->ratio * UNITY_PITCH);
        r->ratio = r->ratio / UNITY_PITCH;

        finCount = r->delta + (r->ratio * (float)outCount);
        inCount = (int)finCount;
        r->delta = finCount - (float)inCount;

        ptr = (*f->handler)(f, &inp, inCount, sampleOffset, ptr);

        incr = (int)(r->ratio * UNITY_PITCH);
        aSetBuffer(ptr++, 0, inp, *outp, outCount << 1);
        aResample(ptr++, r->first, incr, func_800BEBC0(r->state));
        r->first = 0;
    }

    return ptr;
}

int func_800C6A90(void *filter, int paramID, void *param)
{
    ALResampler *r = (ALResampler *)filter;
    ALFilter *f = (ALFilter *)filter;

    switch (paramID) {
        case AL_FILTER_SET_SOURCE:
            f->source = (ALFilter *)param;
            break;

        case AL_FILTER_RESET:
            r->delta = 0.0f;
            r->first = 1;
            r->motion = 0;
            r->upitch = 0;
            if (f->source) {
                (*f->source->setParam)(f->source, AL_FILTER_RESET, 0);
            }
            break;

        case AL_FILTER_START:
            r->motion = 1;
            if (f->source) {
                (*f->source->setParam)(f->source, AL_FILTER_START, 0);
            }
            break;

        case AL_FILTER_SET_PITCH: {
            union {
                float f;
                int i;
            } data;
            data.i = (int)param;
            r->ratio = data.f;
            break;
        }

        case AL_FILTER_SET_UNITY_PITCH:
            r->upitch = 1;
            break;

        default:
            if (f->source) {
                (*f->source->setParam)(f->source, paramID, param);
            }
            break;
    }
    return 0;
}
