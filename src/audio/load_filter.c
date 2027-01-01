#include "mixer.h"

/* guess: these four routines form one unit. Both formats use the same load filter. */

/* Each ADPCM frame decodes 16 samples from 9 compressed bytes. */
#define ADPCMFSIZE  16
#define ADPCMFBYTES 9

#define K0_TO_PHYS(x) ((unsigned int)(x) & 0x1FFFFFFF)

/* Emits commands to load uncompressed 16-bit samples, handling loops and zero-padding past end. */
Acmd *loadFilterRenderRaw(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    int nbytes;
    int dramLoc;
    int dramAlign;
    int dmemAlign;
    int overFlow;
    int startZero;
    int nSam;
    int outOffset;
    ALLoadFilter *loader = (ALLoadFilter *)filter;

    if (outCount == 0) {
        return cmd;
    }

    /* Handle loop wraparound by loading the tail to loopEnd, then repeating from loopStart. */
    if (loader->sample + outCount > loader->loopEnd && loader->loopCount != 0) {
        nSam = loader->loopEnd - loader->sample;
        nbytes = nSam << 1;
        if (nSam > 0) {
            dramLoc = (loader->dma)(loader->memin, nbytes, loader->dmaState);
            dramAlign = dramLoc & 7;
            nbytes += dramAlign;
            aSetBuffer(cmd++, 0, *outp, 0, nbytes - (nbytes & 7) + 8);
            aLoadBuffer(cmd++, dramLoc - dramAlign);
        } else {
            dramAlign = 0;
        }
        *outp += dramAlign;
        loader->memin = (int)loader->table->base + (loader->loopStart << 1);
        loader->sample = loader->loopStart;
        outOffset = *outp;

        while (nSam < outCount) {
            outOffset += nSam << 1;
            outCount -= nSam;
            if (loader->loopCount != LOOP_FOREVER && loader->loopCount != 0) {
                loader->loopCount--;
            }
            if (outCount < loader->loopEnd - loader->loopStart) {
                nSam = outCount;
            } else {
                nSam = loader->loopEnd - loader->loopStart;
            }
            nbytes = nSam << 1;
            dramLoc = (loader->dma)(loader->memin, nbytes, loader->dmaState);
            dramAlign = dramLoc & 7;
            nbytes += dramAlign;
            dmemAlign = (outOffset & 7) ? (8 - (outOffset & 7)) : 0;
            aSetBuffer(cmd++, 0, outOffset + dmemAlign, 0, nbytes - (nbytes & 7) + 8);
            aLoadBuffer(cmd++, dramLoc - dramAlign);
            if (dramAlign || dmemAlign) {
                aDMEMMove(cmd++, outOffset + dramAlign + dmemAlign, outOffset, nSam << 1);
            }
        }
        loader->sample += outCount;
        loader->memin += outCount << 1;
        return cmd;
    }

    /* Non-looping load: clamp at the end of the wave table and zero-fill any overrun. */
    nbytes = outCount << 1;
    overFlow = loader->memin + nbytes - (int)loader->table->base - loader->table->len;
    if (overFlow < 0) {
        overFlow = 0;
    }
    if (overFlow > nbytes) {
        overFlow = nbytes;
    }
    if (overFlow < nbytes) {
        if (outCount > 0) {
            nbytes -= overFlow;
            dramLoc = (loader->dma)(loader->memin, nbytes, loader->dmaState);
            dramAlign = dramLoc & 7;
            nbytes += dramAlign;
            aSetBuffer(cmd++, 0, *outp, 0, nbytes - (nbytes & 7) + 8);
            aLoadBuffer(cmd++, dramLoc - dramAlign);
        } else {
            dramAlign = 0;
        }
        *outp += dramAlign;
        loader->sample += outCount;
        loader->memin += outCount << 1;
    } else {
        loader->memin += outCount << 1;
    }

    if (overFlow) {
        startZero = (outCount << 1) - overFlow;
        if (startZero < 0) {
            startZero = 0;
        }
        aClearBuffer(cmd++, *outp + startZero, overFlow);
    }
    return cmd;
}

/* Loads aligned ADPCM bytes via DMA, sets loop state if requested, and emits a decode command. */
static Acmd *adpcmDecode(Acmd *cmd, ALLoadFilter *loader, int totalSamples, int nbytes,
                         short outp, short inp, unsigned int flags)
{
    int dramAlign;
    int dramLoc;

    if (nbytes > 0) {
        dramLoc = (loader->dma)(loader->memin, nbytes, loader->dmaState);
        dramAlign = dramLoc & 7;
        nbytes += dramAlign;
        aSetBuffer(cmd++, 0, inp, 0, nbytes - (nbytes & 7) + 8);
        aLoadBuffer(cmd++, dramLoc - dramAlign);
    } else {
        dramAlign = 0;
    }

    if (flags & A_LOOP) {
        aSetLoop(cmd++, K0_TO_PHYS(loader->lstate));
    }

    aSetBuffer(cmd++, 0, inp + dramAlign, outp, totalSamples << 1);
    aADPCMdec(cmd++, flags, K0_TO_PHYS(loader->state));
    loader->first = A_CONTINUE;
    return cmd;
}

/* Emits commands to load the ADPCM codebook and decode compressed frames with looping. */
Acmd *loadFilterRenderAdpcm(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    short inp;
    int totalSamples;
    int nframes;
    int nbytes;
    int overFlow;
    int startZero;
    int nOver;
    int nSam;
    int decodeOffset;
    int nLeft;
    int outEnd;
    int decoded = 0;
    int looped = 0;
    ALLoadFilter *loader = (ALLoadFilter *)filter;

    if (outCount == 0) {
        return cmd;
    }

    inp = 0;
    aLoadADPCM(cmd++, loader->bookSize, K0_TO_PHYS(loader->table->waveInfo.adpcmWave.book->book));

    /* Count the frames needed for this request (or up to the loop end), minus samples left from the last frame. */
    looped = (outCount + loader->sample > loader->loopEnd) && (loader->loopCount != 0);
    if (looped) {
        nSam = loader->loopEnd - loader->sample;
    } else {
        nSam = outCount;
    }

    if (loader->lastsam) {
        nLeft = ADPCMFSIZE - loader->lastsam;
    } else {
        nLeft = 0;
    }
    totalSamples = nSam - nLeft;
    if (totalSamples < 0) {
        totalSamples = 0;
    }

    nframes = (totalSamples + ADPCMFSIZE - 1) >> 4;
    nbytes = nframes * ADPCMFBYTES;

    /* Decode the tail before restarting from the saved loop state. */
    if (looped) {
        cmd = adpcmDecode(cmd, loader, totalSamples, nbytes, *outp, inp, loader->first);
        if (loader->lastsam) {
            *outp += loader->lastsam << 1;
        } else {
            *outp += ADPCMFSIZE << 1;
        }
        loader->lastsam = loader->loopStart & 0xF;
        loader->memin = (int)loader->table->base + ADPCMFBYTES * ((int)(loader->loopStart >> 4) + 1);
        loader->sample = loader->loopStart;
        outEnd = *outp;

        /* Decode each repeat separately and append just the requested samples. */
        while (outCount > nSam) {
            outCount -= nSam;
            decodeOffset = (outEnd + ((nframes + 1) << 5)) & ~0x1F;
            outEnd += nSam << 1;
            if (loader->loopCount != LOOP_FOREVER && loader->loopCount != 0) {
                loader->loopCount--;
            }
            if (outCount < loader->loopEnd - loader->loopStart) {
                nSam = outCount;
            } else {
                nSam = loader->loopEnd - loader->loopStart;
            }
            totalSamples = nSam - ADPCMFSIZE + loader->lastsam;
            if (totalSamples < 0) {
                totalSamples = 0;
            }
            nframes = (totalSamples + ADPCMFSIZE - 1) >> 4;
            nbytes = nframes * ADPCMFBYTES;
            cmd = adpcmDecode(cmd, loader, totalSamples, nbytes, decodeOffset, inp, loader->first | A_LOOP);
            aDMEMMove(cmd++, decodeOffset + (loader->lastsam << 1), outEnd, nSam << 1);
        }
        loader->lastsam = (outCount + loader->lastsam) & 0xF;
        loader->sample += outCount;
        loader->memin += ADPCMFBYTES * nframes;
        return cmd;
    }

    /* Limit the compressed input to the bytes left in the wave table. */
    overFlow = loader->memin + nbytes - (int)loader->table->base - loader->table->len;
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
        cmd = adpcmDecode(cmd, loader, nSam - nOver, nbytes, *outp, inp, loader->first);
        if (loader->lastsam) {
            *outp += loader->lastsam << 1;
        } else {
            *outp += ADPCMFSIZE << 1;
        }
        loader->lastsam = (outCount + loader->lastsam) & 0xF;
        loader->sample += outCount;
        loader->memin += ADPCMFBYTES * nframes;
    } else {
        loader->lastsam = 0;
        loader->memin += ADPCMFBYTES * nframes;
    }

    /* Fill any missing samples with silence. */
    if (nOver) {
        loader->lastsam = 0;
        if (decoded) {
            startZero = (nLeft + nSam - nOver) << 1;
        } else {
            startZero = 0;
        }
        aClearBuffer(cmd++, startZero + *outp, nOver << 1);
    }
    return cmd;
}

/* Sets the wave table and selects ADPCM or raw 16-bit loading, or resets playback position. */
int loadFilterSetParameter(void *filter, int paramID, void *param)
{
    ALLoadFilter *loader = (ALLoadFilter *)filter;
    ALFilter *baseFilter = (ALFilter *)filter;

    switch (paramID) {
        case AL_FILTER_SET_WAVETABLE:
            loader->table = (ALWaveTable *)param;
            loader->memin = (int)loader->table->base;
            loader->sample = 0;
            switch (loader->table->type) {
                case AL_ADPCM_WAVE:
                    baseFilter->handler = loadFilterRenderAdpcm;
                    loader->table->len = (loader->table->len / ADPCMFBYTES) * ADPCMFBYTES;
                    loader->bookSize = 2 * loader->table->waveInfo.adpcmWave.book->order *
                                       loader->table->waveInfo.adpcmWave.book->npredictors * 8;
                    if (loader->table->waveInfo.adpcmWave.loop) {
                        loader->loopStart = loader->table->waveInfo.adpcmWave.loop->start;
                        loader->loopEnd = loader->table->waveInfo.adpcmWave.loop->end;
                        loader->loopCount = loader->table->waveInfo.adpcmWave.loop->count;
                        audioCopyBytes(loader->table->waveInfo.adpcmWave.loop->state,
                                       loader->lstate, ADPCM_STATE_BYTES);
                    } else {
                        loader->loopStart = loader->loopEnd = loader->loopCount = 0;
                    }
                    break;
                case AL_RAW16_WAVE:
                    baseFilter->handler = loadFilterRenderRaw;
                    if (loader->table->waveInfo.rawWave.loop) {
                        loader->loopStart = loader->table->waveInfo.rawWave.loop->start;
                        loader->loopEnd = loader->table->waveInfo.rawWave.loop->end;
                        loader->loopCount = loader->table->waveInfo.rawWave.loop->count;
                    } else {
                        loader->loopStart = loader->loopEnd = loader->loopCount = 0;
                    }
                    break;
                default:
                    break;
            }
            break;
        case AL_FILTER_RESET:
            loader->lastsam = 0;
            loader->first = A_INIT;
            loader->sample = 0;
            if (loader->table) {
                loader->memin = (int)loader->table->base;
                if (loader->table->type == AL_ADPCM_WAVE) {
                    if (loader->table->waveInfo.adpcmWave.loop) {
                        loader->loopCount = loader->table->waveInfo.adpcmWave.loop->count;
                    }
                } else if (loader->table->type == AL_RAW16_WAVE) {
                    if (loader->table->waveInfo.rawWave.loop) {
                        loader->loopCount = loader->table->waveInfo.rawWave.loop->count;
                    }
                }
            }
            break;
        default:
            break;
    }
    /* Original PAL omits a return value here. */
}
