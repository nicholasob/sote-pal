#ifndef SOTE_SOUND_H
#define SOTE_SOUND_H

#include "audio.h"

/* Sentinel in ALEnvelope.decayTime for an indefinite sustain. */
#define ENVELOPE_SUSTAIN (-1)

/* guess: event, envelope, player and bank layouts from dispatch, event and bank routines. */
typedef struct {
    int attackTime;             /* 0x00 */
    int decayTime;              /* 0x04 */
    int releaseTime;            /* 0x08 */
    unsigned char attackVolume; /* 0x0C */
    unsigned char decayVolume;  /* 0x0D */
} ALEnvelope;

typedef struct {
    ALEnvelope *envelope;       /* 0x00 */
    void *keyMap;               /* 0x04 */
    ALWaveTable *wavetable;     /* 0x08 */
    unsigned char samplePan;    /* 0x0C */
    unsigned char sampleVolume; /* 0x0D */
    unsigned char flags;        /* 0x0E */
} ALSound;

/* Playback state of a sound slot (ALSoundState.state). */
#define PLAYBACK_STOPPED   0
#define PLAYBACK_PLAYING   1
#define PLAYBACK_RELEASING 2

typedef struct {
    Voice voice;                /* 0x00 */
    ALSound *sound;             /* 0x1C */
    short priority;             /* 0x20 */
    float pitch;                /* 0x24 */
    int state;                  /* 0x28 */
    short vol;                  /* 0x2C */
    unsigned char pan;          /* 0x2E */
    unsigned char fxMix;        /* 0x2F */
} ALSoundState;

/* Event kinds stored in ALEvent.type. */
#define AUDIO_EVENT_NONE   (-1) /* event queue was empty */
#define AUDIO_EVENT_PLAY   0
#define AUDIO_EVENT_STOP   1
#define AUDIO_EVENT_PAN    2
#define AUDIO_EVENT_VOLUME 3
#define AUDIO_EVENT_PITCH  4
#define AUDIO_EVENT_TICK   5    /* periodic player heartbeat */
#define AUDIO_EVENT_DECAY  6    /* start envelope decay after attack */
#define AUDIO_EVENT_END    7    /* stop and free voice after release */
#define AUDIO_EVENT_FX_MIX 8

typedef struct {
    short type;                 /* 0x00 */
    union {
        struct {
            ALSoundState *snd;
            int data;
            int data2;
        } generic;
        struct {
            ALSoundState *snd;
            short vol;
        } vol;
        struct {
            ALSoundState *snd;
            float pitch;
        } pitch;
        struct {
            ALSoundState *snd;
            unsigned char pan;
        } pan;
        struct {
            ALSoundState *snd;
            unsigned char mix;
        } fx;
    } msg;                      /* 0x04 */
} ALEvent;

typedef struct {
    Link node;                  /* 0x00 */
    int delta;                  /* 0x08 */
    ALEvent evt;                /* 0x0C */
} ALEventListItem;

typedef struct {
    Link freeList;              /* 0x00 */
    Link allocList;             /* 0x08 */
    int eventCount;             /* 0x10 */
} ALEventQueue;

/* Sentinel in ALSndPlayer.target and soundPlayerAllocate when no sound slot is selected. */
#define NO_SOUND_SLOT (-1)

typedef struct {
    ALPlayer node;              /* 0x00 */
    ALEventQueue evtq;          /* 0x14 */
    ALEvent nextEvent;          /* 0x28 */
    ALSynth *drvr;              /* 0x38 */
    int maxStates;              /* 0x3C */
    int target;                 /* 0x40 */
    ALSoundState *sndState;     /* 0x44 */
    int maxSounds;              /* 0x48 */
    int frameTime;              /* 0x4C */
    int nextDelta;              /* 0x50 */
    int curTime;                /* 0x54 */
} ALSndPlayer;

typedef struct {
    unsigned int maxSounds;     /* 0x00 */
    unsigned int maxEvents;     /* 0x04 */
    ALHeap *heap;               /* 0x08 */
} ALSndpConfig;

/* guess: instrument and bank metadata identified by their patch loops. */
typedef struct {
    unsigned char volume;       /* 0x00 */
    unsigned char pan;          /* 0x01 */
    unsigned char priority;     /* 0x02 */
    unsigned char flags;        /* 0x03 */
    unsigned char tremType;     /* 0x04 */
    unsigned char tremRate;     /* 0x05 */
    unsigned char tremDepth;    /* 0x06 */
    unsigned char tremDelay;    /* 0x07 */
    unsigned char vibType;      /* 0x08 */
    unsigned char vibRate;      /* 0x09 */
    unsigned char vibDepth;     /* 0x0A */
    unsigned char vibDelay;     /* 0x0B */
    short bendRange;            /* 0x0C */
    short soundCount;           /* 0x0E */
    ALSound *soundArray[1];     /* 0x10 */
} ALInstrument;

typedef struct {
    short instCount;            /* 0x00 */
    unsigned char flags;        /* 0x02 */
    unsigned char pad;          /* 0x03 */
    int sampleRate;             /* 0x04 */
    ALInstrument *percussion;   /* 0x08 */
    ALInstrument *instArray[1]; /* 0x0C */
} ALBank;

/* Expected revision tag ('B1') in ALBankFile.revision. */
#define BANK_REVISION_B1 0x4231

typedef struct {
    short revision;             /* 0x00 */
    short bankCount;            /* 0x02 */
    ALBank *bankArray[1];       /* 0x04 */
} ALBankFile;

extern void audioEventQueuePost(ALEventQueue *evtq, ALEvent *evt, int delta);
void soundBankFilePatch(ALBankFile *file, unsigned char *table);
void soundPlayerInit(ALSndPlayer *player, ALSndpConfig *config);
void soundPlayerSelect(ALSndPlayer *player, short id);
short soundPlayerAllocate(ALSndPlayer *player, ALSound *sound);
void soundPlayerSetPan(ALSndPlayer *player, unsigned char pan);
void soundPlayerSetPitch(ALSndPlayer *player, float pitch);
void soundPlayerPlay(ALSndPlayer *player);
void soundPlayerFree(ALSndPlayer *player, short id);
int soundPlayerGetState(ALSndPlayer *player);
void soundPlayerStop(ALSndPlayer *player);
void soundPlayerSetPriority(ALSndPlayer *player, short id, unsigned char priority);
void soundPlayerSetVolume(ALSndPlayer *player, short volume);
void audioEventQueueInit(ALEventQueue *evtq, ALEventListItem *items, int itemCount);
int audioEventQueueNext(ALEventQueue *evtq, ALEvent *evt);

#endif
