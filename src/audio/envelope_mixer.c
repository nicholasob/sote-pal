#include "mixer.h"
#include "os/memory.h"

/* guess: 8-entry base-2 logarithm table copied onto the stack in envelopeComputeRate. */
typedef struct {
    double values[8];
} EnvelopeLogTable;

/* Pan and dry/wet gain, round(32767 * cos(i * pi / 254)). */
short gEnvelopeCosineGains[128] = {
    32767, 32764, 32757, 32744, 32727, 32704, 32677, 32644,
    32607, 32564, 32517, 32464, 32407, 32344, 32277, 32205,
    32127, 32045, 31958, 31866, 31770, 31668, 31561, 31450,
    31334, 31213, 31087, 30957, 30822, 30682, 30537, 30388,
    30234, 30075, 29912, 29744, 29572, 29395, 29214, 29028,
    28838, 28643, 28444, 28241, 28033, 27821, 27605, 27385,
    27160, 26931, 26698, 26461, 26220, 25975, 25726, 25473,
    25216, 24956, 24691, 24423, 24151, 23875, 23596, 23313,
    23026, 22736, 22442, 22145, 21845, 21541, 21234, 20924,
    20610, 20294, 19974, 19651, 19325, 18997, 18665, 18331,
    17993, 17653, 17310, 16965, 16617, 16266, 15913, 15558,
    15200, 14840, 14477, 14113, 13746, 13377, 13006, 12633,
    12258, 11881, 11503, 11122, 10740, 10357,  9971,  9584,
     9196,  8806,  8415,  8023,  7630,  7235,  6839,  6442,
     6044,  5646,  5246,  4845,  4444,  4042,  3640,  3237,
     2833,  2429,  2025,  1620,  1216,   810,   405,     0,
};

/* log2((i + 8.5) / 16), rounded to six decimal places. */
EnvelopeLogTable gEnvelopeLogValues = { {
    -0.912537, -0.752072, -0.607683, -0.476438,
    -0.356144, -0.245112, -0.142019, -0.045804,
} };

/* At -O3 IDO starts with the last function of the file and puts called functions in front of their callers.
   This order gives the PAL addresses. */
double envelopeSplitMantissa(double value, int *expOut);
double envelopeScalePowerOfTwo(double value, int shift);

/*
 * Works out the factor by which the volume changes every eight samples to go from vol to tgt in count samples.
 * Returns its integer part and stores the fraction in ratel.
 */
static short envelopeComputeRate(double vol, double tgt, int count, unsigned short *ratel)
{
    short rateInt;
    double invCount;
    double ratio;
    double factor;
    double scaledMant;
    double mantissa;
    int fixedInvCount;
    int exponent;
    int index;

    if (count == 0) {
        if (tgt >= vol) {
            *ratel = 0xFFFF;
            return 0x7FFF;
        } else {
            *ratel = 0;
            return 0;
        }
    }

    invCount = 1.0 / (double)count;
    if (tgt < 1.0) {
        tgt = 1.0;
    }
    if (vol <= 0.0) {
        vol = 1;
    }

    {
        EnvelopeLogTable logTable = gEnvelopeLogValues;
        double logVal;
        double scale;
        double step;

        /* Approximate (tgt / vol)^(8 / count) via exp(ln(tgt/vol) / count)^8 in 16.16 fixed point. */
        fixedInvCount = (int)envelopeScalePowerOfTwo(invCount, 30);
        ratio = tgt / vol;
        mantissa = envelopeSplitMantissa(ratio, &exponent);
        scaledMant = envelopeScalePowerOfTwo(mantissa, 4);
        index = (int)scaledMant;
        logVal = (logTable.values[index - 8] + (double)exponent) * 0.6931471805599453;
        scale = envelopeScalePowerOfTwo(1, 30);
        logVal /= scale;
        step = 1.0 + logVal;
        factor = 1.0;

        while (fixedInvCount != 0) {
            if (fixedInvCount & 1) {
                factor *= step;
            }
            fixedInvCount >>= 1;
            step *= step;
        }

        factor = ((factor * factor) * (factor * factor)) * ((factor * factor) * (factor * factor));

        rateInt = (short)(int)factor;
        *ratel = (unsigned short)(int)((factor - (float)rateInt) * 65535.0);
        return rateInt;
    }
}

/* Pulls one sub-segment from source and emits envelope volume, pan, effect send and mixer commands. */
static Acmd *envelopeMixerEmit(void *filter, short *inp, short *outp, int outCount, int sampleOffset, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    ALEnvMixer *mixer = (ALEnvMixer *)filter;
    ALFilter *source = mixer->filter.source;

    if (mixer->motion != AL_PLAYING || !outCount) {
        return cmd;
    }

    cmd = (*source->handler)(source, inp, outCount, sampleOffset, cmd);

    aSetBuffer(cmd++, 0, *inp, *outp + AL_MAIN_L_OUT, outCount << 1);
    aSetBuffer(cmd++, A_AUX, *outp + AL_MAIN_R_OUT, *outp + AL_AUX_L_OUT, *outp + AL_AUX_R_OUT);

    if (mixer->first) {
        mixer->first = 0;

        mixer->ltgt = (gEnvelopeCosineGains[mixer->pan] * mixer->volume) >> 15;
        mixer->lratm = envelopeComputeRate((double)mixer->cvolL, (double)mixer->ltgt, mixer->segEnd, &mixer->lratl);
        mixer->rtgt = (gEnvelopeCosineGains[127 - mixer->pan] * mixer->volume) >> 15;
        mixer->rratm = envelopeComputeRate((double)mixer->cvolR, (double)mixer->rtgt, mixer->segEnd, &mixer->rratl);

        aSetVolume(cmd++, A_VOL | A_LEFT, mixer->cvolL, 0, 0);
        aSetVolume(cmd++, A_VOL | A_RIGHT, mixer->cvolR, 0, 0);
        aSetVolume(cmd++, A_RATE | A_LEFT, mixer->ltgt, mixer->lratm, mixer->lratl);
        aSetVolume(cmd++, A_RATE | A_RIGHT, mixer->rtgt, mixer->rratm, mixer->rratl);
        aSetVolume(cmd++, A_AUX, mixer->dryamt, 0, mixer->wetamt);
        aEnvMixer(cmd++, A_INIT | A_AUX, addressToPhysical(mixer->state));
    } else {
        aEnvMixer(cmd++, A_CONTINUE | A_AUX, addressToPhysical(mixer->state));
    }

    *inp += outCount << 1;
    mixer->delta += outCount;
    return cmd;
}

/* The volume after this many samples of the ramp (ratem, ratel), which takes one step every eight samples. */
static float envelopeEvaluateVolume(float ivol, int samples, short ratem, unsigned short ratel)
{
    float rate;
    float scale;
    int i;

    samples >>= 3;
    if (samples == 0) {
        return ivol;
    }
    rate = ((float)(ratem << 16) + (float)ratel) / 65536.0f;
    scale = 1.0f;
    for (i = 0; i < 32; i++) {
        if (samples & 1) {
            scale *= rate;
        }
        samples >>= 1;
        if (samples == 0) {
            break;
        }
        rate *= rate;
    }
    return ivol * scale;
}

/* Applies queued voice updates at their sample offsets and renders each intervening segment. */
Acmd *envelopeMixerRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    ALEnvMixer *mixer = (ALEnvMixer *)filter;
    short inp;
    ALFilter *baseFilter = (ALFilter *)filter;
    int offset;
    int lastOffset;
    short outOffset;
    int samples;
    int scaledVol;
    int volume;
    ALParam *thisUpdate;

    offset = sampleOffset;
    outOffset = 0;
    inp = 0;

    /* Leave updates beyond this block for the next call. */
    while (mixer->ctrlList != 0) {
        lastOffset = offset;
        offset = mixer->ctrlList->sampleTime;
        samples = offset - lastOffset;
        if (samples > outCount) {
            break;
        }

        switch (mixer->ctrlList->type) {
            case AL_FILTER_START_VOICE_ALT: {
                ALParam *update = mixer->ctrlList;
                /* Start the sample and set its initial stereo levels, effect send and pitch. */
                if (update->unity) {
                    (*baseFilter->setParam)(mixer, AL_FILTER_SET_UNITY_PITCH, 0);
                }
                (*baseFilter->setParam)(mixer, AL_FILTER_SET_WAVETABLE, update->wave);
                (*baseFilter->setParam)(mixer, AL_FILTER_START, 0);

                mixer->first = 1;
                mixer->delta = 0;
                mixer->segEnd = update->samples;

                scaledVol = update->moredata.s.volume * update->moredata.s.volume;
                mixer->volume = scaledVol >> 15;
                mixer->pan = update->moredata.s.pan;
                mixer->dryamt = gEnvelopeCosineGains[update->moredata.s.fxMix];
                mixer->wetamt = gEnvelopeCosineGains[127 - update->moredata.s.fxMix];

                if (update->samples) {
                    mixer->cvolL = 1;
                    mixer->cvolR = 1;
                } else {
                    mixer->cvolL = (gEnvelopeCosineGains[mixer->pan] * mixer->volume) >> 15;
                    mixer->cvolR = (gEnvelopeCosineGains[127 - mixer->pan] * mixer->volume) >> 15;
                }

                if (baseFilter->source) {
                    union {
                        float f;
                        int i;
                    } data;
                    data.f = update->data.f;
                    (*baseFilter->source->setParam)(baseFilter->source, AL_FILTER_SET_PITCH, (void *)data.i);
                }
                break;
            }

            case AL_FILTER_SET_FXAMT:
            case AL_FILTER_SET_PAN:
            case AL_FILTER_SET_VOLUME:
                /* Finish the old ramp up to this change and recover the volume on each side. */
                cmd = envelopeMixerEmit(mixer, &inp, &outOffset, samples, sampleOffset, cmd);

                if (mixer->delta >= mixer->segEnd) {
                    mixer->ltgt = (gEnvelopeCosineGains[mixer->pan] * mixer->volume) >> 15;
                    mixer->rtgt = (gEnvelopeCosineGains[127 - mixer->pan] * mixer->volume) >> 15;
                    mixer->delta = mixer->segEnd;
                    mixer->cvolL = mixer->ltgt;
                    mixer->cvolR = mixer->rtgt;
                } else {
                    mixer->cvolL = (short)envelopeEvaluateVolume((float)mixer->cvolL, mixer->delta,
                                                                 mixer->lratm, mixer->lratl);
                    mixer->cvolR = (short)envelopeEvaluateVolume((float)mixer->cvolR, mixer->delta,
                                                                 mixer->rratm, mixer->rratl);
                }

                if (mixer->cvolL == 0) {
                    mixer->cvolL = 1;
                }
                if (mixer->cvolR == 0) {
                    mixer->cvolR = 1;
                }

                /* Start the new mix from those levels. Only a volume change resets the ramp length. */
                if (mixer->ctrlList->type == AL_FILTER_SET_PAN) {
                    mixer->pan = (short)mixer->ctrlList->data.i;
                }
                if (mixer->ctrlList->type == AL_FILTER_SET_VOLUME) {
                    mixer->delta = 0;
                    volume = mixer->ctrlList->data.i;
                    volume *= volume;
                    mixer->volume = volume >> 15;
                    mixer->segEnd = mixer->ctrlList->moredata.i;
                }
                if (mixer->ctrlList->type == AL_FILTER_SET_FXAMT) {
                    mixer->dryamt = gEnvelopeCosineGains[mixer->ctrlList->data.i];
                    mixer->wetamt = gEnvelopeCosineGains[127 - mixer->ctrlList->data.i];
                }
                mixer->first = 1;
                break;

            case AL_FILTER_START_VOICE: {
                ALParam *update = mixer->ctrlList;
                if (update->unity) {
                    (*baseFilter->setParam)(mixer, AL_FILTER_SET_UNITY_PITCH, 0);
                }
                (*baseFilter->setParam)(mixer, AL_FILTER_SET_WAVETABLE, update->data.p);
                (*baseFilter->setParam)(mixer, AL_FILTER_START, 0);
                break;
            }

            case AL_FILTER_STOP_VOICE:
                cmd = envelopeMixerEmit(mixer, &inp, &outOffset, samples, sampleOffset, cmd);
                (*baseFilter->setParam)(mixer, AL_FILTER_RESET, 0);
                break;

            case AL_FILTER_FREE_VOICE: {
                ALParam *update = mixer->ctrlList;
                Synth *drvr = &gAudioGlobals->drvr;
                ((PVoice *)update->data.p)->offset = 0;
                synthRetireVoice(drvr, (PVoice *)update->data.p);
                break;
            }

            default:
                cmd = envelopeMixerEmit(mixer, &inp, &outOffset, samples, sampleOffset, cmd);
                (*baseFilter->setParam)((Filter *)mixer, mixer->ctrlList->type, mixer->ctrlList->data.p);
                break;
        }

        /* Advance past this segment and return the used update to the pool. */
        outOffset += samples << 1;
        outCount -= samples;

        thisUpdate = mixer->ctrlList;
        mixer->ctrlList = mixer->ctrlList->next;
        if (mixer->ctrlList == 0) {
            mixer->ctrlTail = 0;
        }
        synthFreeUpdate(thisUpdate);
    }

    /* Render the rest of the block with the last settings. */
    cmd = envelopeMixerEmit(mixer, &inp, &outOffset, outCount, sampleOffset, cmd);

    if (mixer->delta > mixer->segEnd) {
        mixer->delta = mixer->segEnd;
    }

    return cmd;
}

/* Queues a parameter update or sets state/source on the envelope mixer, forwarding others upstream. */
int envelopeMixerSetParameter(void *filter, int paramID, void *param)
{
    ALFilter *baseFilter = (ALFilter *)filter;
    ALEnvMixer *mixer = (ALEnvMixer *)filter;

    switch (paramID) {
        case AL_FILTER_ADD_UPDATE:
            if (mixer->ctrlTail) {
                mixer->ctrlTail->next = (ALParam *)param;
            } else {
                mixer->ctrlList = (ALParam *)param;
            }
            mixer->ctrlTail = (ALParam *)param;
            break;

        case AL_FILTER_RESET:
            mixer->first = 1;
            mixer->motion = AL_STOPPED;
            mixer->volume = 1;
            if (baseFilter->source) {
                (*baseFilter->source->setParam)(baseFilter->source, AL_FILTER_RESET, param);
            }
            break;

        case AL_FILTER_START:
            mixer->motion = AL_PLAYING;
            if (baseFilter->source) {
                (*baseFilter->source->setParam)(baseFilter->source, AL_FILTER_START, param);
            }
            break;

        case AL_FILTER_SET_SOURCE:
            baseFilter->source = (ALFilter *)param;
            break;

        default:
            if (baseFilter->source) {
                (*baseFilter->source->setParam)(baseFilter->source, paramID, param);
            }
            break;
    }
    return 0;
}

/* Splits a double into a signed fraction of magnitude 0.5 to 1 and its base-2 exponent in expOut. Zero stays zero. */
double envelopeSplitMantissa(double value, int *expOut)
{
    double absvalue;

    *expOut = 0;
    if (value == 0.0) {
        return value;
    }

    absvalue = (value > 0.0) ? value : -value;
    while (absvalue >= 1.0) {
        absvalue *= 0.5;
        (*expOut)++;
    }
    while (absvalue < 0.5) {
        absvalue += absvalue;
        (*expOut)--;
    }

    return (value > 0.0) ? absvalue : -absvalue;
}

/* Scales a double by 2 to the power of non-negative integer shift. */
double envelopeScalePowerOfTwo(double value, int shift)
{
    if (shift) {
        value *= (double)(1 << shift);
    }
    return value;
}
