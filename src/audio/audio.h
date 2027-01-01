#ifndef SOTE_AUDIO_H
#define SOTE_AUDIO_H

#include "command.h"

/* guess: core audio driver, synth, player, voice and filter layouts
 * inferred from PAL offsets, allocation sizes and callers. */

typedef struct {
    unsigned char *base;        /* 0x00 */
    unsigned char *cur;         /* 0x04 */
    int len;                    /* 0x08 */
    int count;                  /* 0x0C */
} ALHeap;

typedef struct Link {
    struct Link *next;          /* 0x00 */
    struct Link *prev;          /* 0x04 */
} Link;

typedef int (*ALDMAproc)(int addr, int len, void *state);
typedef ALDMAproc (*ALDMANew)(void **state);

typedef int (*ALVoiceHandler)(void *node);

typedef struct ALPlayer_s {
    struct ALPlayer_s *next;    /* 0x00 */
    void *clientData;           /* 0x04 */
    ALVoiceHandler handler;     /* 0x08 */
    int callTime;               /* 0x0C: guess: unused in PAL main audio path */
    int nextSample;             /* 0x10, sample at which the handler is called again */
} ALPlayer;
typedef ALPlayer Player;

typedef Acmd *(*ALCmdHandler)(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p);
typedef int (*ALSetParam)(void *filter, int paramID, void *param);

/* Filter kind tags stored in ALFilter.type. */
#define AUDIO_FILTER_LOAD     0
#define AUDIO_FILTER_RESAMPLE 1
#define AUDIO_FILTER_SAVE     3
#define AUDIO_FILTER_ENVELOPE 4
#define AUDIO_FILTER_EFFECT   5
#define AUDIO_FILTER_AUX_BUS  6
#define AUDIO_FILTER_MAIN_BUS 7

typedef struct ALFilter_s {
    struct ALFilter_s *source;  /* 0x00 */
    ALCmdHandler handler;       /* 0x04 */
    ALSetParam setParam;        /* 0x08 */
    short inp;                  /* 0x0C */
    short outp;                 /* 0x0E */
    int type;                   /* 0x10 */
} ALFilter;
typedef ALFilter Filter;

/* 0x1C-byte update record allocated by synthInit and pooled by synthAllocateUpdate and synthFreeUpdate. */
typedef struct ALParam_s {
    struct ALParam_s *next;     /* 0x00 */
    int sampleTime;             /* 0x04, sample from which the change holds */
    short type;                 /* 0x08 */
    short unity;                /* 0x0A */
    union {
        float f;
        int i;
        void *p;
    } data;                     /* 0x0C */
    union {
        struct {
            short volume;
            unsigned char pan;
            unsigned char fxMix;
        } s;
        int i;
    } moredata;                 /* 0x10 */
    int samples;                /* 0x14 */
    void *wave;                 /* 0x18 */
} ALParam;
typedef ALParam Param;

/* guess: wave table and ADPCM/raw loop metadata shared by bank.c and load_filter.c. */
typedef struct {
    unsigned int start;         /* 0x00 */
    unsigned int end;           /* 0x04 */
    unsigned int count;         /* 0x08 */
    short state[16];            /* 0x0C..0x2B */
} ALADPCMloop;

typedef struct {
    int order;                  /* 0x00 */
    int npredictors;            /* 0x04 */
    short book[1];              /* 0x08 */
} ALADPCMBook;

typedef struct {
    unsigned int start;         /* 0x00 */
    unsigned int end;           /* 0x04 */
    unsigned int count;         /* 0x08 */
} ALRawLoop;

typedef struct {
    ALADPCMloop *loop;          /* 0x00 */
    ALADPCMBook *book;          /* 0x04 */
} ALADPCMWaveInfo;

typedef struct {
    ALRawLoop *loop;            /* 0x00 */
} ALRAWWaveInfo;

/* Sample encoding tags stored in ALWaveTable.type. */
#define AL_ADPCM_WAVE 0
#define AL_RAW16_WAVE 1

/* Flag set in ALWaveTable, ALSound, ALInstrument and ALBank once file offsets are relocated. */
#define BANK_PATCHED 1

typedef struct {
    unsigned char *base;        /* 0x00 */
    int len;                    /* 0x04 */
    unsigned char type;         /* 0x08 */
    unsigned char flags;        /* 0x09 */
    union {
        ALADPCMWaveInfo adpcmWave;
        ALRAWWaveInfo rawWave;
    } waveInfo;                 /* 0x0C */
} ALWaveTable;

/* Sentinel in ALLoadFilter.loopCount for an infinite loop. */
#define LOOP_FOREVER (-1)

/* RSP state buffer sizes in bytes for decoder, resampler and envelope mixer filters. */
#define ADPCM_STATE_BYTES    0x20
#define RESAMPLE_STATE_BYTES 0x20
#define ENVMIX_STATE_BYTES   0x50

/* Run state stored in ALResampler.motion and ALEnvMixer.motion. */
#define AL_STOPPED 0
#define AL_PLAYING 1

/* 0x48-byte decoder filter embedded at PVoice +0x10. */
typedef struct {
    ALFilter filter;            /* 0x00 */
    void *state;                /* 0x14 */
    void *lstate;               /* 0x18 */
    unsigned int loopStart;     /* 0x1C */
    unsigned int loopEnd;       /* 0x20 */
    int loopCount;              /* 0x24 */
    ALWaveTable *table;         /* 0x28 */
    int bookSize;               /* 0x2C */
    ALDMAproc dma;              /* 0x30 */
    void *dmaState;             /* 0x34 */
    int sample;                 /* 0x38 */
    int lastsam;                /* 0x3C */
    int first;                  /* 0x40 */
    int memin;                  /* 0x44 */
} ALLoadFilter;

/* 0x34-byte resampler filter embedded at PVoice +0x58 and allocated by fx_init.c. */
typedef struct {
    ALFilter filter;            /* 0x00 */
    void *state;                /* 0x14 */
    float ratio;                /* 0x18 */
    int upitch;                 /* 0x1C */
    float delta;                /* 0x20 */
    int first;                  /* 0x24 */
    void *ctrlList;             /* 0x28: guess: unused list head zeroed in resamplerInit */
    void *ctrlTail;             /* 0x2C: guess: unused list tail zeroed in resamplerInit */
    int motion;                 /* 0x30 */
} ALResampler;

/* 0x4C-byte envelope mixer filter embedded at PVoice +0x8C. */
typedef struct {
    ALFilter filter;            /* 0x00 */
    void *state;                /* 0x14 */
    short pan;                  /* 0x18 */
    short volume;               /* 0x1A */
    short cvolL;                /* 0x1C */
    short cvolR;                /* 0x1E */
    short dryamt;               /* 0x20 */
    short wetamt;               /* 0x22 */
    unsigned short lratl;       /* 0x24 */
    short lratm;                /* 0x26 */
    short ltgt;                 /* 0x28 */
    unsigned short rratl;       /* 0x2A */
    short rratm;                /* 0x2C */
    short rtgt;                 /* 0x2E */
    int delta;                  /* 0x30 */
    int segEnd;                 /* 0x34 */
    int first;                  /* 0x38 */
    ALParam *ctrlList;          /* 0x3C */
    ALParam *ctrlTail;          /* 0x40 */
    ALFilter **sources;         /* 0x44: guess: zeroed in envelopeMixerInit */
    int motion;                 /* 0x48 */
} ALEnvMixer;

struct Voice;

/* 0xDC-byte physical voice allocated by synthInit. */
typedef struct PVoice {
    Link link;                  /* 0x00 */
    struct Voice *vvoice;       /* 0x08 */
    ALFilter *channelKnob;      /* 0x0C */
    ALLoadFilter decoder;       /* 0x10..0x57 */
    ALResampler resampler;      /* 0x58..0x8B */
    ALEnvMixer envmixer;        /* 0x8C..0xD7 */
    int offset;                 /* 0xD8 */
} PVoice;

typedef struct Voice {
    Link link;                  /* 0x00 */
    PVoice *pvoice;             /* 0x08 */
    void *table;                /* 0x0C */
    int unk10;                  /* 0x10: guess: unread padding/state in PAL */
    short state;                /* 0x14 */
    short priority;             /* 0x16 */
    short fxBus;                /* 0x18 */
    short unityPitch;           /* 0x1A */
} Voice;

typedef struct VoiceConfig {
    short priority;             /* 0x00 */
    short fxBus;                /* 0x02 */
    unsigned char unityPitch;   /* 0x04 */
} VoiceConfig;

typedef struct ALSave_s ALSave;
typedef struct ALMainBus_s ALMainBus;
typedef struct ALAuxBus_s ALAuxBus;

typedef struct ALSynConfig_s {
    int maxVVoices;             /* 0x00 */
    int maxPVoices;             /* 0x04 */
    int maxUpdates;             /* 0x08 */
    int maxFXBusses;            /* 0x0C */
    ALDMANew dmaproc;           /* 0x10 */
    ALHeap *heap;               /* 0x14 */
    int outputRate;             /* 0x18 */
    unsigned char fxType;       /* 0x1C */
    int *params;                /* 0x20 */
} ALSynConfig;

/* Output slice limit stored in ALSynth.maxOutSamples (matches 0x140-byte DMEM buffers). */
#define SYNTH_MAX_OUT_SAMPLES 160

/* synthInit installs the output filter and both buses. */
typedef struct ALSynth_s {
    ALPlayer *head;             /* 0x00 */
    Link pFreeList;             /* 0x04 */
    Link pAllocList;            /* 0x0C */
    Link pLameList;             /* 0x14 */
    int paramSamples;           /* 0x1C */
    int curSamples;             /* 0x20 */
    ALDMANew dma;               /* 0x24 */
    ALHeap *heap;               /* 0x28 */
    ALParam *paramList;         /* 0x2C */
    ALMainBus *mainBus;         /* 0x30 */
    ALAuxBus *auxBus;           /* 0x34 */
    ALFilter *outputFilter;     /* 0x38 */
    int numPVoices;             /* 0x3C */
    int maxAuxBusses;           /* 0x40 */
    int outputRate;             /* 0x44 */
    int maxOutSamples;          /* 0x48 */
} ALSynth;
typedef ALSynth Synth;

typedef struct {
    ALSynth drvr;               /* 0x00..0x4B */
} ALGlobals;

/* ALParam.type and ALFilter.setParam use the same command numbers in their switch cases. */
#define AL_FILTER_FREE_VOICE      0
#define AL_FILTER_SET_SOURCE      1
#define AL_FILTER_ADD_SOURCE      2
#define AL_FILTER_ADD_UPDATE      3
#define AL_FILTER_RESET           4
#define AL_FILTER_SET_WAVETABLE   5
#define AL_FILTER_SET_DRAM        6
#define AL_FILTER_SET_PITCH       7
#define AL_FILTER_SET_UNITY_PITCH 8
#define AL_FILTER_START           9
#define AL_FILTER_SET_VOLUME      11
#define AL_FILTER_SET_PAN         12
#define AL_FILTER_START_VOICE_ALT 13
#define AL_FILTER_START_VOICE     14
#define AL_FILTER_STOP_VOICE      15
#define AL_FILTER_SET_FXAMT       16

extern ALGlobals *gAudioGlobals;

extern void audioLinkRemove(Link *ln);
extern void audioLinkInsert(Link *ln, Link *to);
void *audioHeapAllocate(unsigned char *file, int line, ALHeap *heap, int num, int size);

int synthTimeToAlignedSamples(ALSynth *synth, int micros);
void synthRetireVoice(ALSynth *synth, PVoice *pvoice);
void synthReclaimVoices(ALSynth *drvr);
void synthFreeUpdate(ALParam *param);
ALParam *synthAllocateUpdate(void);
void audioFilterInit(ALFilter *filter, ALCmdHandler handler, ALSetParam setParam, int type);

extern void audioCopyBytes(void *src, void *dst, int len);
void audioOpen(ALGlobals *g, ALSynConfig *c);
void audioHeapInit(ALHeap *hp, unsigned char *base, int len);
unsigned int audioOutputBytesLeft(void);
void synthClose(Synth *drvr);
void synthVoiceFree(Synth *drvr, Voice *voice);
void synthVoiceSetEffectMix(Synth *drvr, Voice *voice, unsigned char fxmix);
void synthVoiceSetPan(Synth *drvr, Voice *voice, unsigned char pan);
void synthVoiceSetPitch(Synth *drvr, Voice *voice, float pitch);
void synthVoiceStart(Synth *drvr, Voice *voice, void *table);
void synthVoiceStop(Synth *drvr, Voice *voice);

#endif
