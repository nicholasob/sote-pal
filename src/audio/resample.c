#include "mixer.h"
#include "os/memory.h"

#define MAX_RATIO 1.99996

/* Pulls decoded samples and either copies them at unity pitch or resamples by ratio. */
Acmd *resamplerRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList)
{
    ALResampler *resampler = (ALResampler *)filter;
    Acmd *cmd = cmdList;
    short inp;
    int inCount;
    ALFilter *source = resampler->filter.source;
    int incr;
    float finCount;

    inp = AL_DECODER_OUT;

    if (outCount == 0) {
        return cmd;
    }

    if (resampler->upitch) {
        cmd = (*source->handler)(source, &inp, outCount, sampleOffset, cmd);
        aDMEMMove(cmd++, inp, *outp, outCount << 1);
    } else {
        if (resampler->ratio > MAX_RATIO) {
            resampler->ratio = MAX_RATIO;
        }

        resampler->ratio = (int)(resampler->ratio * UNITY_PITCH);
        resampler->ratio = resampler->ratio / UNITY_PITCH;

        finCount = resampler->delta + (resampler->ratio * (float)outCount);
        inCount = (int)finCount;
        resampler->delta = finCount - (float)inCount;

        cmd = (*source->handler)(source, &inp, inCount, sampleOffset, cmd);

        incr = (int)(resampler->ratio * UNITY_PITCH);
        aSetBuffer(cmd++, 0, inp, *outp, outCount << 1);
        aResample(cmd++, resampler->first, incr, addressToPhysical(resampler->state));
        resampler->first = A_CONTINUE;
    }

    return cmd;
}

/* Configures resampler pitch, unity bypass or playback state, forwarding other settings upstream. */
int resamplerSetParameter(void *filter, int paramID, void *param)
{
    ALResampler *resampler = (ALResampler *)filter;
    ALFilter *baseFilter = (ALFilter *)filter;

    switch (paramID) {
        case AL_FILTER_SET_SOURCE:
            baseFilter->source = (ALFilter *)param;
            break;

        case AL_FILTER_RESET:
            resampler->delta = 0.0f;
            resampler->first = A_INIT;
            resampler->motion = AL_STOPPED;
            resampler->upitch = 0;
            if (baseFilter->source) {
                (*baseFilter->source->setParam)(baseFilter->source, AL_FILTER_RESET, 0);
            }
            break;

        case AL_FILTER_START:
            resampler->motion = AL_PLAYING;
            if (baseFilter->source) {
                (*baseFilter->source->setParam)(baseFilter->source, AL_FILTER_START, 0);
            }
            break;

        case AL_FILTER_SET_PITCH: {
            union {
                float f;
                int i;
            } data;
            data.i = (int)param;
            resampler->ratio = data.f;
            break;
        }

        case AL_FILTER_SET_UNITY_PITCH:
            resampler->upitch = 1;
            break;

        default:
            if (baseFilter->source) {
                (*baseFilter->source->setParam)(baseFilter->source, paramID, param);
            }
            break;
    }
    return 0;
}
