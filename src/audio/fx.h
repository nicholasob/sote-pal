#ifndef SOTE_AUDIO_FX_H
#define SOTE_AUDIO_FX_H

#include "audio.h"

/* guess: effect bus types, field names and DSP command macros inferred from assembly. */

/* Byte sizes of the one-pole low-pass RSP state and 16-entry coefficient vector. */
#define LOWPASS_STATE_BYTES 8
#define LOWPASS_COEF_BYTES  32

typedef struct {
    short fc;                   /* 0x00 */
    short fgain;                /* 0x02 */
    union {
        short fccoef[16];
        long long align;
    } fcvec;                    /* 0x08..0x27 (8-byte alignment) */
    void *fstate;               /* 0x28 */
    int first;                  /* 0x2C */
} ALLowPass;

/* Parameter layout for audioEffectSetSection: 2 header ints, then 8 fields per delay section. */
#define FX_PARAM_BASE          2
#define FX_SECTION_PARAMS      8
#define FX_SECTION_INPUT       0
#define FX_SECTION_OUTPUT      1
#define FX_SECTION_FEEDBACK    2
#define FX_SECTION_FEEDFORWARD 3
#define FX_SECTION_GAIN        4
#define FX_SECTION_MOD_RATE    5
#define FX_SECTION_MOD_DEPTH   6
#define FX_SECTION_LOWPASS     7

typedef struct {
    unsigned int input;         /* 0x00 */
    unsigned int output;        /* 0x04 */
    short ffcoef;               /* 0x08 */
    short fbcoef;               /* 0x0A */
    short gain;                 /* 0x0C */
    float rsinc;                /* 0x10 */
    float rsval;                /* 0x14 */
    int rsdelta;                /* 0x18 */
    float rsgain;               /* 0x1C */
    ALLowPass *lp;              /* 0x20 */
    ALResampler *rs;            /* 0x24 */
} ALDelay;

typedef struct {
    ALFilter filter;            /* 0x00 */
    short *base;                /* 0x14 */
    short *input;               /* 0x18 */
    unsigned int length;        /* 0x1C */
    ALDelay *delay;             /* 0x20 */
    unsigned char section_count;/* 0x24 */
    int (*paramHdl)(void *, int, void *); /* 0x28 */
} ALFx;

/* Effect presets in ALSynConfig.fxType. guess: room sizes and modulation effects from the delay settings. */
#define AL_FX_NONE      0
#define AL_FX_SMALLROOM 1
#define AL_FX_BIGROOM   2
#define AL_FX_CHORUS    3
#define AL_FX_FLANGE    4
#define AL_FX_ECHO      5
#define AL_FX_CUSTOM    6

/* RSP audio microcode opcodes encoded in the top byte of Acmd.words.w0. */
#define A_ADPCM      1
#define A_CLEARBUFF  2
#define A_ENVMIXER   3
#define A_LOADBUFF   4
#define A_RESAMPLE   5
#define A_SAVEBUFF   6
#define A_SEGMENT    7
#define A_SETBUFF    8
#define A_SETVOL     9
#define A_DMEMMOVE   10
#define A_LOADADPCM  11
#define A_MIXER      12
#define A_INTERLEAVE 13
#define A_POLEF      14
#define A_SETLOOP    15

/* Flag bits passed to RSP audio commands (aADPCMdec, aResample, aPoleFilter, aSetBuffer, aSetVolume, aEnvMixer). */
#define A_CONTINUE 0x00
#define A_INIT     0x01
#define A_LOOP     0x02
#define A_LEFT     0x02
#define A_RIGHT    0x00
#define A_VOL      0x04
#define A_RATE     0x00
#define A_AUX      0x08

/* RSP DMEM byte offsets for scratch and stereo bus buffers (160 samples = 0x140 bytes each). */
#define AL_TEMP_0      0x000
#define AL_TEMP_1      0x140
#define AL_DECODER_OUT 0x140
#define AL_TEMP_2      0x280
#define AL_MAIN_L_OUT  0x440
#define AL_MAIN_R_OUT  0x580
#define AL_AUX_L_OUT   0x6C0
#define AL_AUX_R_OUT   0x800

/* Fixed-point scales for RSP pitch resampling (1.0 in Q15) and unity bus mixing (Q15). */
#define UNITY_PITCH    32768.0f
#define MIX_UNITY_GAIN 0x7FFF

#define _SHIFTL(v, s, w) (((unsigned int)(v) & ((1U << (w)) - 1)) << (s))

#define aClearBuffer(pkt, d, c)                          \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_CLEARBUFF, 24, 8) | _SHIFTL(d, 0, 24); \
    _a->words.w1 = (unsigned int)(c);                    \
}

#define aSetBuffer(pkt, f, i, o, c)                      \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_SETBUFF, 24, 8) | _SHIFTL(f, 16, 8) | _SHIFTL(i, 0, 16); \
    _a->words.w1 = _SHIFTL(o, 16, 16) | _SHIFTL(c, 0, 16); \
}

#define aLoadBuffer(pkt, s)                              \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_LOADBUFF, 24, 8);           \
    _a->words.w1 = (unsigned int)(s);                    \
}

#define aSaveBuffer(pkt, s)                              \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_SAVEBUFF, 24, 8);           \
    _a->words.w1 = (unsigned int)(s);                    \
}

#define aDMEMMove(pkt, i, o, c)                          \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_DMEMMOVE, 24, 8) | _SHIFTL(i, 0, 24); \
    _a->words.w1 = _SHIFTL(o, 16, 16) | _SHIFTL(c, 0, 16); \
}

#define aLoadADPCM(pkt, c, d)                            \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_LOADADPCM, 24, 8) | _SHIFTL(c, 0, 24); \
    _a->words.w1 = (unsigned int)(d);                    \
}

#define aMix(pkt, f, g, i, o)                            \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_MIXER, 24, 8) | _SHIFTL(f, 16, 8) | _SHIFTL(g, 0, 16); \
    _a->words.w1 = _SHIFTL(i, 16, 16) | _SHIFTL(o, 0, 16); \
}

#define aResample(pkt, f, p, s)                          \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_RESAMPLE, 24, 8) | _SHIFTL(f, 16, 8) | _SHIFTL(p, 0, 16); \
    _a->words.w1 = (unsigned int)(s);                    \
}

#define aPoleFilter(pkt, f, g, s)                        \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_POLEF, 24, 8) | _SHIFTL(f, 16, 8) | _SHIFTL(g, 0, 16); \
    _a->words.w1 = (unsigned int)(s);                    \
}

#define aInterleave(pkt, l, r)                           \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_INTERLEAVE, 24, 8);         \
    _a->words.w1 = _SHIFTL(l, 16, 16) | _SHIFTL(r, 0, 16); \
}

#define aSetVolume(pkt, f, v, t, r)                      \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_SETVOL, 24, 8) | _SHIFTL(f, 16, 8) | _SHIFTL(v, 0, 16); \
    _a->words.w1 = _SHIFTL(t, 16, 16) | _SHIFTL(r, 0, 16); \
}

#define aEnvMixer(pkt, f, s)                             \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_ENVMIXER, 24, 8) | _SHIFTL(f, 16, 8); \
    _a->words.w1 = (unsigned int)(s);                    \
}

#define aSetLoop(pkt, a)                                 \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_SETLOOP, 24, 8);            \
    _a->words.w1 = (unsigned int)(a);                    \
}

#define aADPCMdec(pkt, f, s)                             \
{                                                        \
    Acmd *_a = (Acmd *)(pkt);                            \
    _a->words.w0 = _SHIFTL(A_ADPCM, 24, 8) | _SHIFTL(f, 16, 8); \
    _a->words.w1 = (unsigned int)(s);                    \
}

extern void audioLowPassInit(ALLowPass *lowPass);
extern void audioEffectInit(ALFx *fx, ALSynConfig *config, ALHeap *heap);
extern int audioEffectSetSection(void *filter, int paramID, void *param);
extern int audioEffectSetParameter(void *filter, int paramID, void *param);
extern Acmd *audioEffectRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList);

#endif
