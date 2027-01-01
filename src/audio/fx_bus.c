#include "fx.h"
#include "os/memory.h"

#define SWAP(in, out) { short temp = out; out = in; in = temp; }

/* guess: declaration order. IDO emits the bus helpers before their caller at -O3. */
float audioEffectModulate(ALDelay *delay, int count);
Acmd *audioEffectApplyLowPass(ALLowPass *lowPass, int dmemBuf, int count, Acmd *cmdList);
Acmd *audioEffectSaveBuffer(ALFx *fx, short *currPtr, int dmemBuf, int count, Acmd *cmdList);
Acmd *audioEffectLoadBuffer(ALFx *fx, short *currPtr, int dmemBuf, int count, Acmd *cmdList);
Acmd *audioEffectLoadOutput(ALFx *fx, ALDelay *delay, int destBuf, int inCount, Acmd *cmdList);

/* Runs all delay, feedback, modulation and low-pass sections on the auxiliary bus signal. */
Acmd *audioEffectRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    ALFx *fx = (ALFx *)filter;
    ALFilter *source = fx->filter.source;
    short i, inBuf, outBuf, input, output;
    short *inPtr, *outPtr, gain, *prevOutPtr = 0;
    ALDelay *delay, *prevDelay;

    cmd = (*source->handler)(source, outp, outCount, sampleOffset, cmd);

    input = AL_AUX_L_OUT;
    output = AL_AUX_R_OUT;
    inBuf = AL_TEMP_0;
    outBuf = AL_TEMP_1;

    /* Mix both channels into the left buffer at about 70.7% each. The left input is already there. */
    aSetBuffer(cmd++, 0, 0, 0, outCount << 1);
    aMix(cmd++, 0, 0xDA83, AL_AUX_L_OUT, input);
    aMix(cmd++, 0, 0x5A82, AL_AUX_R_OUT, input);

    cmd = audioEffectSaveBuffer(fx, fx->input, input, outCount, cmd);

    aClearBuffer(cmd++, output, outCount << 1);

    /* Each section of the delay line: read it at both ends, mix, filter, write it back and add it to the output. */
    for (i = 0; i < fx->section_count; i++) {
        delay = &fx->delay[i];
        inPtr = &fx->input[-delay->input];
        outPtr = &fx->input[-delay->output];

        if (inPtr == prevOutPtr) {
            SWAP(inBuf, outBuf);
        } else {
            cmd = audioEffectLoadBuffer(fx, inPtr, inBuf, outCount, cmd);
        }

        cmd = audioEffectLoadOutput(fx, delay, outBuf, outCount, cmd);

        if (delay->ffcoef) {
            aMix(cmd++, 0, (unsigned short)delay->ffcoef, inBuf, outBuf);
            if (!delay->rs && !delay->lp) {
                cmd = audioEffectSaveBuffer(fx, outPtr, outBuf, outCount, cmd);
            }
        }

        if (delay->fbcoef) {
            aMix(cmd++, 0, (unsigned short)delay->fbcoef, outBuf, inBuf);
            cmd = audioEffectSaveBuffer(fx, inPtr, inBuf, outCount, cmd);
        }

        if (delay->lp) {
            cmd = audioEffectApplyLowPass(delay->lp, outBuf, outCount, cmd);
        }

        if (!delay->rs) {
            cmd = audioEffectSaveBuffer(fx, outPtr, outBuf, outCount, cmd);
        }

        gain = delay->gain;
        if (gain) {
            aMix(cmd++, 0, (unsigned short)gain, outBuf, output);
        }

        /* Original PAL uses +prevDelay->output here rather than -prevDelay->output. */
        prevDelay = delay;
        prevOutPtr = &fx->input[prevDelay->output];
    }

    fx->input += outCount;
    if (fx->input > fx->base + fx->length) {
        fx->input -= fx->length;
    }

    aDMEMMove(cmd++, output, input, outCount << 1);

    return cmd;
}

/* Sets the upstream source filter of an audio effect bus. */
int audioEffectSetParameter(void *filter, int paramID, void *param)
{
    if (paramID == AL_FILTER_SET_SOURCE) {
        ((ALFilter *)filter)->source = (ALFilter *)param;
    }
    return 0;
}

/* Changes one setting of a delay section. Each section has eight of them, and the first starts at FX_PARAM_BASE. */
int audioEffectSetSection(void *filter, int paramID, void *param)
{
    ALFx *fx = (ALFx *)filter;
    int field = (paramID - FX_PARAM_BASE) % FX_SECTION_PARAMS;
    int section = (paramID - FX_PARAM_BASE) / FX_SECTION_PARAMS;
    int value = *(int *)param;

    switch (field) {
        case FX_SECTION_INPUT:
            fx->delay[section].input = value;
            break;
        case FX_SECTION_OUTPUT:
            fx->delay[section].output = value;
            break;
        case FX_SECTION_FEEDFORWARD:
            fx->delay[section].ffcoef = value;
            break;
        case FX_SECTION_FEEDBACK:
            fx->delay[section].fbcoef = value;
            break;
        case FX_SECTION_GAIN:
            fx->delay[section].gain = value;
            break;
        case FX_SECTION_MOD_RATE:
            fx->delay[section].rsinc = (float)value / 16777215.0f;
            break;
        case FX_SECTION_MOD_DEPTH: {
            ALDelay *delay = &fx->delay[section];
            delay->rsgain = (delay->output - delay->input) * ((float)value / 173123.404906676);
            break;
        }
        case FX_SECTION_LOWPASS:
            if (fx->delay[section].lp) {
                fx->delay[section].lp->fc = value;
            }
            break;
        default:
            break;
    }
    return 0;
}

/* Loads a delay section output tap into DMEM, applying modulated resampling when enabled. */
Acmd *audioEffectLoadOutput(ALFx *fx, ALDelay *delay, int destBuf, int inCount, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    int ratio;
    int count;
    int resampleBuf = AL_TEMP_2;
    short *outPtr;
    float floatInCount;
    float floatRatio;
    float delta;
    int ramAlign = 0;
    int length;

    if (delay->rs) {
        length = delay->output - delay->input;
        delta = audioEffectModulate(delay, inCount);
        delta /= length;
        delta = (int)(delta * UNITY_PITCH);
        delta = delta / UNITY_PITCH;
        floatRatio = 1.0 - delta;
        floatInCount = delay->rs->delta + (floatRatio * (float)inCount);
        count = (int)floatInCount;
        delay->rs->delta = floatInCount - (float)count;

        outPtr = &fx->input[-(delay->output - delay->rsdelta)];
        ramAlign = ((int)outPtr & 0x7) >> 1;
        cmd = audioEffectLoadBuffer(fx, outPtr - ramAlign, resampleBuf, count + ramAlign, cmd);

        aSetBuffer(cmd++, 0, resampleBuf + (ramAlign << 1), destBuf, inCount << 1);
        ratio = (int)(floatRatio * UNITY_PITCH);
        aResample(cmd++, delay->rs->first, ratio, addressToPhysical(delay->rs->state));
        delay->rs->first = A_CONTINUE;
        delay->rsdelta += count - inCount;
    } else {
        outPtr = &fx->input[-delay->output];
        cmd = audioEffectLoadBuffer(fx, outPtr, destBuf, inCount, cmd);
    }

    return cmd;
}

/* Emits commands to load count samples from the circular delay buffer into DMEM. */
Acmd *audioEffectLoadBuffer(ALFx *fx, short *currPtr, int dmemBuf, int count, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    short *updatedPtr;
    int beforeEnd;
    int afterEnd;
    short *endPtr;

    endPtr = fx->base + fx->length;
    if (currPtr < fx->base) {
        currPtr += fx->length;
    }
    updatedPtr = currPtr + count;
    if (updatedPtr > endPtr) {
        beforeEnd = endPtr - currPtr;
        afterEnd = updatedPtr - endPtr;

        aSetBuffer(cmd++, 0, dmemBuf, 0, beforeEnd << 1);
        aLoadBuffer(cmd++, addressToPhysical(currPtr));
        aSetBuffer(cmd++, 0, dmemBuf + (beforeEnd << 1), 0, afterEnd << 1);
        aLoadBuffer(cmd++, addressToPhysical(fx->base));
    } else {
        aSetBuffer(cmd++, 0, dmemBuf, 0, count << 1);
        aLoadBuffer(cmd++, addressToPhysical(currPtr));
    }
    aSetBuffer(cmd++, 0, 0, 0, count << 1);

    return cmd;
}

/* Emits commands to save count samples from DMEM into the circular delay buffer. */
Acmd *audioEffectSaveBuffer(ALFx *fx, short *currPtr, int dmemBuf, int count, Acmd *cmdList)
{
    Acmd *cmd = cmdList;
    short *updatedPtr;
    int beforeEnd;
    int afterEnd;
    short *endPtr;

    endPtr = fx->base + fx->length;
    if (currPtr < fx->base) {
        currPtr += fx->length;
    }
    updatedPtr = currPtr + count;
    if (updatedPtr > endPtr) {
        beforeEnd = endPtr - currPtr;
        afterEnd = updatedPtr - endPtr;

        aSetBuffer(cmd++, 0, 0, dmemBuf, beforeEnd << 1);
        aSaveBuffer(cmd++, addressToPhysical(currPtr));
        aSetBuffer(cmd++, 0, 0, dmemBuf + (beforeEnd << 1), afterEnd << 1);
        aSaveBuffer(cmd++, addressToPhysical(fx->base));
        aSetBuffer(cmd++, 0, 0, 0, count << 1);
    } else {
        aSetBuffer(cmd++, 0, 0, dmemBuf, count << 1);
        aSaveBuffer(cmd++, addressToPhysical(currPtr));
    }

    return cmd;
}

/* Emits RSP commands to run a one-pole low-pass filter on an effect buffer. */
Acmd *audioEffectApplyLowPass(ALLowPass *lowPass, int dmemBuf, int count, Acmd *cmdList)
{
    Acmd *cmd = cmdList;

    aSetBuffer(cmd++, 0, dmemBuf, dmemBuf, count << 1);
    aLoadADPCM(cmd++, LOWPASS_COEF_BYTES, addressToPhysical(lowPass->fcvec.fccoef));
    aPoleFilter(cmd++, lowPass->first, lowPass->fgain, addressToPhysical(lowPass->fstate));
    lowPass->first = A_CONTINUE;

    return cmd;
}

/* Advances a delay section triangle modulator over count samples and returns its scaled offset. */
float audioEffectModulate(ALDelay *delay, int count)
{
    float phase;

    delay->rsval += delay->rsinc * count;
    delay->rsval = (delay->rsval > 2.0) ? delay->rsval - 4.0 : delay->rsval;
    phase = delay->rsval;
    if (phase < 0.0f) {
        phase = -phase;
    }
    phase -= 1.0;
    return delay->rsgain * phase;
}
