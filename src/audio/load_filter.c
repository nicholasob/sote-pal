#include "fx.h"

/* guess: these four routines form one unit. Both formats use the same load filter. */

#define AL_ADPCM_WAVE 0
#define AL_RAW16_WAVE 1

#define A_LOOP    0x02

#define ADPCMFSIZE  16
#define ADPCMFBYTES 9

#define K0_TO_PHYS(x) ((unsigned int)(x) & 0x1FFFFFFF)

extern void func_800CDAD0(void *src, void *dst, int len);

Acmd *func_800C6114(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p)
{
    Acmd *ptr = p;
    int nbytes;
    int dramLoc;
    int dramAlign;
    int dmemAlign;
    int overFlow;
    int startZero;
    int nSam;
    int op;
    ALLoadFilter *f = (ALLoadFilter *)filter;

    if (outCount == 0) {
        return ptr;
    }

    if (f->sample + outCount > f->loopEnd && f->loopCount != 0) {
        nSam = f->loopEnd - f->sample;
        nbytes = nSam << 1;
        if (nSam > 0) {
            dramLoc = (f->dma)(f->memin, nbytes, f->dmaState);
            dramAlign = dramLoc & 7;
            nbytes += dramAlign;
            aSetBuffer(ptr++, 0, *outp, 0, nbytes - (nbytes & 7) + 8);
            aLoadBuffer(ptr++, dramLoc - dramAlign);
        } else {
            dramAlign = 0;
        }
        *outp += dramAlign;
        f->memin = (int)f->table->base + (f->loopStart << 1);
        f->sample = f->loopStart;
        op = *outp;

        while (nSam < outCount) {
            op += nSam << 1;
            outCount -= nSam;
            if (f->loopCount != -1 && f->loopCount != 0) {
                f->loopCount--;
            }
            if (outCount < f->loopEnd - f->loopStart) {
                nSam = outCount;
            } else {
                nSam = f->loopEnd - f->loopStart;
            }
            nbytes = nSam << 1;
            dramLoc = (f->dma)(f->memin, nbytes, f->dmaState);
            dramAlign = dramLoc & 7;
            nbytes += dramAlign;
            dmemAlign = (op & 7) ? (8 - (op & 7)) : 0;
            aSetBuffer(ptr++, 0, op + dmemAlign, 0, nbytes - (nbytes & 7) + 8);
            aLoadBuffer(ptr++, dramLoc - dramAlign);
            if (dramAlign || dmemAlign) {
                aDMEMMove(ptr++, op + dramAlign + dmemAlign, op, nSam << 1);
            }
        }
        f->sample += outCount;
        f->memin += outCount << 1;
        return ptr;
    }

    nbytes = outCount << 1;
    overFlow = f->memin + nbytes - (int)f->table->base - f->table->len;
    if (overFlow < 0) {
        overFlow = 0;
    }
    if (overFlow > nbytes) {
        overFlow = nbytes;
    }
    if (overFlow < nbytes) {
        if (outCount > 0) {
            nbytes -= overFlow;
            dramLoc = (f->dma)(f->memin, nbytes, f->dmaState);
            dramAlign = dramLoc & 7;
            nbytes += dramAlign;
            aSetBuffer(ptr++, 0, *outp, 0, nbytes - (nbytes & 7) + 8);
            aLoadBuffer(ptr++, dramLoc - dramAlign);
        } else {
            dramAlign = 0;
        }
        *outp += dramAlign;
        f->sample += outCount;
        f->memin += outCount << 1;
    } else {
        f->memin += outCount << 1;
    }

    if (overFlow) {
        startZero = (outCount << 1) - overFlow;
        if (startZero < 0) {
            startZero = 0;
        }
        aClearBuffer(ptr++, *outp + startZero, overFlow);
    }
    return ptr;
}

static Acmd *func_800C64C0(Acmd *ptr, ALLoadFilter *f, int tSam, int nbytes, short outp, short inp, unsigned int flags)
{
    int dramAlign;
    int dramLoc;

    if (nbytes > 0) {
        dramLoc = (f->dma)(f->memin, nbytes, f->dmaState);
        dramAlign = dramLoc & 7;
        nbytes += dramAlign;
        aSetBuffer(ptr++, 0, inp, 0, nbytes - (nbytes & 7) + 8);
        aLoadBuffer(ptr++, dramLoc - dramAlign);
    } else {
        dramAlign = 0;
    }

    if (flags & A_LOOP) {
        aSetLoop(ptr++, K0_TO_PHYS(f->lstate));
    }

    aSetBuffer(ptr++, 0, inp + dramAlign, outp, tSam << 1);
    aADPCMdec(ptr++, flags, K0_TO_PHYS(f->state));
    f->first = 0;
    return ptr;
}

Acmd *func_800C65EC(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p)
{
    Acmd *ptr = p;
    short inp;
    int tsam;
    int nframes;
    int nbytes;
    int overFlow;
    int startZero;
    int nOver;
    int nSam;
    int op;
    int nLeft;
    int bEnd;
    int decoded = 0;
    int looped = 0;
    ALLoadFilter *f = (ALLoadFilter *)filter;

    if (outCount == 0) {
        return ptr;
    }

    inp = 0;
    aLoadADPCM(ptr++, f->bookSize, K0_TO_PHYS(f->table->waveInfo.adpcmWave.book->book));

    looped = (outCount + f->sample > f->loopEnd) && (f->loopCount != 0);
    if (looped) {
        nSam = f->loopEnd - f->sample;
    } else {
        nSam = outCount;
    }

    if (f->lastsam) {
        nLeft = ADPCMFSIZE - f->lastsam;
    } else {
        nLeft = 0;
    }
    tsam = nSam - nLeft;
    if (tsam < 0) {
        tsam = 0;
    }

    nframes = (tsam + ADPCMFSIZE - 1) >> 4;
    nbytes = nframes * ADPCMFBYTES;

    if (looped) {
        ptr = func_800C64C0(ptr, f, tsam, nbytes, *outp, inp, f->first);
        if (f->lastsam) {
            *outp += f->lastsam << 1;
        } else {
            *outp += ADPCMFSIZE << 1;
        }
        f->lastsam = f->loopStart & 0xF;
        f->memin = (int)f->table->base + ADPCMFBYTES * ((int)(f->loopStart >> 4) + 1);
        f->sample = f->loopStart;
        bEnd = *outp;

        while (outCount > nSam) {
            outCount -= nSam;
            op = (bEnd + ((nframes + 1) << 5)) & ~0x1F;
            bEnd += nSam << 1;
            if (f->loopCount != -1 && f->loopCount != 0) {
                f->loopCount--;
            }
            if (outCount < f->loopEnd - f->loopStart) {
                nSam = outCount;
            } else {
                nSam = f->loopEnd - f->loopStart;
            }
            tsam = nSam - ADPCMFSIZE + f->lastsam;
            if (tsam < 0) {
                tsam = 0;
            }
            nframes = (tsam + ADPCMFSIZE - 1) >> 4;
            nbytes = nframes * ADPCMFBYTES;
            ptr = func_800C64C0(ptr, f, tsam, nbytes, op, inp, f->first | A_LOOP);
            aDMEMMove(ptr++, op + (f->lastsam << 1), bEnd, nSam << 1);
        }
        f->lastsam = (outCount + f->lastsam) & 0xF;
        f->sample += outCount;
        f->memin += ADPCMFBYTES * nframes;
        return ptr;
    }

    overFlow = f->memin + nbytes - (int)f->table->base - f->table->len;
    if (overFlow < 0) {
        overFlow = 0;
    }
    nOver = (overFlow / ADPCMFBYTES) << 4;
    nSam = nframes << 4;
    if (nOver > nSam + nLeft) {
        nOver = nSam + nLeft;
    }

    nbytes -= overFlow;
    if (nOver - (nOver & 0xF) < outCount) {
        decoded = 1;
        ptr = func_800C64C0(ptr, f, nSam - nOver, nbytes, *outp, inp, f->first);
        if (f->lastsam) {
            *outp += f->lastsam << 1;
        } else {
            *outp += ADPCMFSIZE << 1;
        }
        f->lastsam = (outCount + f->lastsam) & 0xF;
        f->sample += outCount;
        f->memin += ADPCMFBYTES * nframes;
    } else {
        f->lastsam = 0;
        f->memin += ADPCMFBYTES * nframes;
    }

    if (nOver) {
        f->lastsam = 0;
        if (decoded) {
            startZero = (nLeft + nSam - nOver) << 1;
        } else {
            startZero = 0;
        }
        aClearBuffer(ptr++, startZero + *outp, nOver << 1);
    }
    return ptr;
}

int func_800C5F40(void *filter, int paramID, void *param)
{
    ALLoadFilter *a = (ALLoadFilter *)filter;
    ALFilter *f = (ALFilter *)filter;

    switch (paramID) {
        case AL_FILTER_SET_WAVETABLE:
            a->table = (ALWaveTable *)param;
            a->memin = (int)a->table->base;
            a->sample = 0;
            switch (a->table->type) {
                case AL_ADPCM_WAVE:
                    f->handler = func_800C65EC;
                    a->table->len = (a->table->len / 9) * 9;
                    a->bookSize = 2 * a->table->waveInfo.adpcmWave.book->order *
                                  a->table->waveInfo.adpcmWave.book->npredictors * 8;
                    if (a->table->waveInfo.adpcmWave.loop) {
                        a->loopStart = a->table->waveInfo.adpcmWave.loop->start;
                        a->loopEnd = a->table->waveInfo.adpcmWave.loop->end;
                        a->loopCount = a->table->waveInfo.adpcmWave.loop->count;
                        func_800CDAD0(a->table->waveInfo.adpcmWave.loop->state, a->lstate, 0x20);
                    } else {
                        a->loopStart = a->loopEnd = a->loopCount = 0;
                    }
                    break;
                case AL_RAW16_WAVE:
                    f->handler = func_800C6114;
                    if (a->table->waveInfo.rawWave.loop) {
                        a->loopStart = a->table->waveInfo.rawWave.loop->start;
                        a->loopEnd = a->table->waveInfo.rawWave.loop->end;
                        a->loopCount = a->table->waveInfo.rawWave.loop->count;
                    } else {
                        a->loopStart = a->loopEnd = a->loopCount = 0;
                    }
                    break;
                default:
                    break;
            }
            break;
        case AL_FILTER_RESET:
            a->lastsam = 0;
            a->first = 1;
            a->sample = 0;
            if (a->table) {
                a->memin = (int)a->table->base;
                if (a->table->type == AL_ADPCM_WAVE) {
                    if (a->table->waveInfo.adpcmWave.loop) {
                        a->loopCount = a->table->waveInfo.adpcmWave.loop->count;
                    }
                } else if (a->table->type == AL_RAW16_WAVE) {
                    if (a->table->waveInfo.rawWave.loop) {
                        a->loopCount = a->table->waveInfo.rawWave.loop->count;
                    }
                }
            }
            break;
        default:
            break;
    }
}
