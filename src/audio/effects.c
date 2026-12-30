#include "fx.h"

/* guess: inverse-log table layout inferred from the envelope rate calculation. */

typedef struct {
    double v[8];
} InvNTable;

#define AL_STOPPED 0
#define AL_PLAYING 1

#define A_CONTINUE 0x00
#define A_INIT     0x01
#define A_LEFT     0x02
#define A_RIGHT    0x00
#define A_VOL      0x04
#define A_RATE     0x00
#define A_AUX      0x08

#define AL_MAIN_L_OUT 0x440
#define AL_MAIN_R_OUT 0x580
#define AL_AUX_L_OUT  0x6C0
#define AL_AUX_R_OUT  0x800

/* Pan and dry/wet gain, round(32767 * cos(i * pi / 254)). */
short D_800E9CA0[128] = {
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
InvNTable D_800E9DA0 = { {
    -0.912537, -0.752072, -0.607683, -0.476438,
    -0.356144, -0.245112, -0.142019, -0.045804,
} };

extern unsigned int func_800BEBC0(void *vaddr);

/* At -O3 IDO starts with the last function of the file and puts called functions in front of their callers.
   This order gives the PAL addresses. */
double func_800C6DB8(double value, int *eptr);
double func_800C6D90(double d, int i);

static short func_800C6F84(double vol, double tgt, int count, unsigned short *ratel)
{
    short s;
    double invn;
    double ratio;
    double a;
    double fs;
    double mant;
    int i_invn;
    int ex;
    int indx;

    if (count == 0) {
        if (tgt >= vol) {
            *ratel = 0xFFFF;
            return 0x7FFF;
        } else {
            *ratel = 0;
            return 0;
        }
    }

    invn = 1.0 / (double)count;
    if (tgt < 1.0) {
        tgt = 1.0;
    }
    if (vol <= 0.0) {
        vol = 1;
    }

    {
        InvNTable logTable = D_800E9DA0;
        double logVal;
        double scale;
        double x;

        i_invn = (int)func_800C6D90(invn, 30);
        ratio = tgt / vol;
        mant = func_800C6DB8(ratio, &ex);
        fs = func_800C6D90(mant, 4);
        indx = (int)fs;
        logVal = (logTable.v[indx - 8] + (double)ex) * 0.6931471805599453;
        scale = func_800C6D90(1, 30);
        logVal /= scale;
        x = 1.0 + logVal;
        a = 1.0;

        while (i_invn != 0) {
            if (i_invn & 1) {
                a *= x;
            }
            i_invn >>= 1;
            x *= x;
        }

        a = ((a * a) * (a * a)) * ((a * a) * (a * a));

        s = (short)(int)a;
        *ratel = (unsigned short)(int)((a - (float)s) * 65535.0);
        return s;
    }
}

static Acmd *func_800C7154(void *filter, short *inp, short *outp, int outCount, int sampleOffset, Acmd *p)
{
    Acmd *ptr = p;
    ALEnvMixer *e = (ALEnvMixer *)filter;
    ALFilter *source = e->filter.source;

    if (e->motion != AL_PLAYING || !outCount) {
        return ptr;
    }

    ptr = (*source->handler)(source, inp, outCount, sampleOffset, ptr);

    aSetBuffer(ptr++, 0, *inp, *outp + AL_MAIN_L_OUT, outCount << 1);
    aSetBuffer(ptr++, A_AUX, *outp + AL_MAIN_R_OUT, *outp + AL_AUX_L_OUT, *outp + AL_AUX_R_OUT);

    if (e->first) {
        e->first = 0;

        e->ltgt = (D_800E9CA0[e->pan] * e->volume) >> 15;
        e->lratm = func_800C6F84((double)e->cvolL, (double)e->ltgt, e->segEnd, &e->lratl);
        e->rtgt = (D_800E9CA0[127 - e->pan] * e->volume) >> 15;
        e->rratm = func_800C6F84((double)e->cvolR, (double)e->rtgt, e->segEnd, &e->rratl);

        aSetVolume(ptr++, A_VOL | A_LEFT, e->cvolL, 0, 0);
        aSetVolume(ptr++, A_VOL | A_RIGHT, e->cvolR, 0, 0);
        aSetVolume(ptr++, A_RATE | A_LEFT, e->ltgt, e->lratm, e->lratl);
        aSetVolume(ptr++, A_RATE | A_RIGHT, e->rtgt, e->rratm, e->rratl);
        aSetVolume(ptr++, A_AUX, e->dryamt, 0, e->wetamt);
        aEnvMixer(ptr++, A_INIT | A_AUX, func_800BEBC0(e->state));
    } else {
        aEnvMixer(ptr++, A_CONTINUE | A_AUX, func_800BEBC0(e->state));
    }

    *inp += outCount << 1;
    e->delta += outCount;
    return ptr;
}

static float func_800C73EC(float ivol, int samples, short ratem, unsigned short ratel)
{
    float r;
    float a;
    int i;

    samples >>= 3;
    if (samples == 0) {
        return ivol;
    }
    r = ((float)(ratem << 16) + (float)ratel) / 65536.0f;
    a = 1.0f;
    for (i = 0; i < 32; i++) {
        if (samples & 1) {
            a *= r;
        }
        samples >>= 1;
        if (samples == 0) {
            break;
        }
        r *= r;
    }
    return ivol * a;
}

Acmd *func_800C749C(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p)
{
    Acmd *ptr = p;
    ALEnvMixer *e = (ALEnvMixer *)filter;
    short inp;
    ALFilter *f = (ALFilter *)filter;
    int offset;
    int lastOffset;
    short loutp;
    int samples;
    int fVol;
    int volume;
    ALParam *thisUpdate;

    offset = sampleOffset;
    loutp = 0;
    inp = 0;

    while (e->ctrlList != 0) {
        lastOffset = offset;
        offset = e->ctrlList->delta;
        samples = offset - lastOffset;
        if (samples > outCount) {
            break;
        }

        switch (e->ctrlList->type) {
            case AL_FILTER_START_VOICE_ALT: {
                ALParam *u = e->ctrlList;
                if (u->unity) {
                    (*f->setParam)(e, AL_FILTER_SET_UNITY_PITCH, 0);
                }
                (*f->setParam)(e, AL_FILTER_SET_WAVETABLE, u->wave);
                (*f->setParam)(e, AL_FILTER_START, 0);

                e->first = 1;
                e->delta = 0;
                e->segEnd = u->samples;

                fVol = u->moredata.s.volume * u->moredata.s.volume;
                e->volume = fVol >> 15;
                e->pan = u->moredata.s.pan;
                e->dryamt = D_800E9CA0[u->moredata.s.fxMix];
                e->wetamt = D_800E9CA0[127 - u->moredata.s.fxMix];

                if (u->samples) {
                    e->cvolL = 1;
                    e->cvolR = 1;
                } else {
                    e->cvolL = (D_800E9CA0[e->pan] * e->volume) >> 15;
                    e->cvolR = (D_800E9CA0[127 - e->pan] * e->volume) >> 15;
                }

                if (f->source) {
                    union {
                        float f;
                        int i;
                    } data;
                    data.f = u->data.f;
                    (*f->source->setParam)(f->source, AL_FILTER_SET_PITCH, (void *)data.i);
                }
                break;
            }

            case AL_FILTER_SET_FXAMT:
            case AL_FILTER_SET_PAN:
            case AL_FILTER_SET_VOLUME:
                ptr = func_800C7154(e, &inp, &loutp, samples, sampleOffset, ptr);

                if (e->delta >= e->segEnd) {
                    e->ltgt = (D_800E9CA0[e->pan] * e->volume) >> 15;
                    e->rtgt = (D_800E9CA0[127 - e->pan] * e->volume) >> 15;
                    e->delta = e->segEnd;
                    e->cvolL = e->ltgt;
                    e->cvolR = e->rtgt;
                } else {
                    e->cvolL = (short)func_800C73EC((float)e->cvolL, e->delta, e->lratm, e->lratl);
                    e->cvolR = (short)func_800C73EC((float)e->cvolR, e->delta, e->rratm, e->rratl);
                }

                if (e->cvolL == 0) {
                    e->cvolL = 1;
                }
                if (e->cvolR == 0) {
                    e->cvolR = 1;
                }

                if (e->ctrlList->type == AL_FILTER_SET_PAN) {
                    e->pan = (short)e->ctrlList->data.i;
                }
                if (e->ctrlList->type == AL_FILTER_SET_VOLUME) {
                    e->delta = 0;
                    volume = e->ctrlList->data.i;
                    volume *= volume;
                    e->volume = volume >> 15;
                    e->segEnd = e->ctrlList->moredata.i;
                }
                if (e->ctrlList->type == AL_FILTER_SET_FXAMT) {
                    e->dryamt = D_800E9CA0[e->ctrlList->data.i];
                    e->wetamt = D_800E9CA0[127 - e->ctrlList->data.i];
                }
                e->first = 1;
                break;

            case AL_FILTER_START_VOICE: {
                ALParam *u = e->ctrlList;
                if (u->unity) {
                    (*f->setParam)(e, AL_FILTER_SET_UNITY_PITCH, 0);
                }
                (*f->setParam)(e, AL_FILTER_SET_WAVETABLE, u->data.p);
                (*f->setParam)(e, AL_FILTER_START, 0);
                break;
            }

            case AL_FILTER_STOP_VOICE:
                ptr = func_800C7154(e, &inp, &loutp, samples, sampleOffset, ptr);
                (*f->setParam)(e, AL_FILTER_RESET, 0);
                break;

            case AL_FILTER_FREE_VOICE: {
                ALParam *u = e->ctrlList;
                Synth *drvr = &D_800E90D0->drvr;
                ((PVoice *)u->data.p)->offset = 0;
                func_800BECB0(drvr, (PVoice *)u->data.p);
                break;
            }

            default:
                ptr = func_800C7154(e, &inp, &loutp, samples, sampleOffset, ptr);
                (*f->setParam)((Filter *)e, e->ctrlList->type, e->ctrlList->data.p);
                break;
        }

        loutp += samples << 1;
        outCount -= samples;

        thisUpdate = e->ctrlList;
        e->ctrlList = e->ctrlList->next;
        if (e->ctrlList == 0) {
            e->ctrlTail = 0;
        }
        func_800BED48(thisUpdate);
    }

    ptr = func_800C7154(e, &inp, &loutp, outCount, sampleOffset, ptr);

    if (e->delta > e->segEnd) {
        e->delta = e->segEnd;
    }

    return ptr;
}

int func_800C6EA4(void *filter, int paramID, void *param)
{
    ALFilter *f = (ALFilter *)filter;
    ALEnvMixer *e = (ALEnvMixer *)filter;

    switch (paramID) {
        case AL_FILTER_ADD_UPDATE:
            if (e->ctrlTail) {
                e->ctrlTail->next = (ALParam *)param;
            } else {
                e->ctrlList = (ALParam *)param;
            }
            e->ctrlTail = (ALParam *)param;
            break;

        case AL_FILTER_RESET:
            e->first = 1;
            e->motion = AL_STOPPED;
            e->volume = 1;
            if (f->source) {
                (*f->source->setParam)(f->source, AL_FILTER_RESET, param);
            }
            break;

        case AL_FILTER_START:
            e->motion = AL_PLAYING;
            if (f->source) {
                (*f->source->setParam)(f->source, AL_FILTER_START, param);
            }
            break;

        case AL_FILTER_SET_SOURCE:
            f->source = (ALFilter *)param;
            break;

        default:
            if (f->source) {
                (*f->source->setParam)(f->source, paramID, param);
            }
            break;
    }
    return 0;
}

double func_800C6DB8(double value, int *eptr)
{
    double absvalue;

    *eptr = 0;
    if (value == 0.0) {
        return value;
    }

    absvalue = (value > 0.0) ? value : -value;
    while (absvalue >= 1.0) {
        absvalue *= 0.5;
        (*eptr)++;
    }
    while (absvalue < 0.5) {
        absvalue += absvalue;
        (*eptr)--;
    }

    return (value > 0.0) ? absvalue : -absvalue;
}

double func_800C6D90(double d, int i)
{
    if (i) {
        d *= (double)(1 << i);
    }
    return d;
}
