#ifndef SOTE_SOUND_TASK_H
#define SOTE_SOUND_TASK_H

#include "audio/sound.h"
#include "os/device.h"
#include "os/task.h"

#define COMMAND_LISTS  1
#define MAX_COMMANDS   3000
#define OUTPUT_BUFFERS 3
#define EXTRA_SAMPLES  96
#define HEAP_SIZE      0x21728
#define DMA_BUFFERS    48
#define DMA_BYTES      1024
#define DMA_REQUESTS   64

/* Each output sample contains two 16-bit channels. */
typedef struct {
    short *data;
    short samples;
} AudioInfo;

typedef struct {
    Acmd *commands[COMMAND_LISTS];
    AudioInfo *info[OUTPUT_BUFFERS];
    ALGlobals globals;          /* 0x10..0x5B, with maxOutSamples at 0x48 relative to globals */
    short index;                /* 0x5C */
} AudioManager;

/* guess: driver DMA buffer list layouts from the init and frame routines. */
typedef struct {
    Link link;
    unsigned int address;
    unsigned int lastUsed;
    unsigned char *data;
} DmaBuffer;

typedef struct {
    DmaBuffer *used;
    DmaBuffer *free;
} DmaState;

/* sound_task.c */
extern ALSndPlayer *gSoundPlayer;
extern int gAudioDisabled;
extern int gMusicDisabled;
extern int gAudioPendingTransfers;
extern int gAudioCommandListIndex;
extern ALSndPlayer gSoundPlayerState;
extern ALSndpConfig gSoundPlayerSettings;
extern ALBank *gSoundBank;
extern ALBankFile *gSoundBankFile;

/* sound_driver.c */
extern SpTask gAudioTask;
extern AudioManager gAudioManager;
extern DmaState gAudioSampleLists;
extern DmaBuffer gAudioSampleBuffers[];
extern unsigned int gAudioFrame;
extern int gAudioMinSamples;
extern int gAudioFrameSamples;
extern int gAudioMaxSamples;
extern OSIoMesg gAudioTransferRequests[];
extern OSMesgQueue gAudioTransferQueue;
extern OSMesg gAudioTransferMessages[];
extern unsigned char gAudioHeapMemory[HEAP_SIZE + 64];
extern unsigned char *gAudioHeapBase;
extern ALHeap gAudioHeap;

void audioReadCartridge(unsigned int devAddr, void *dramAddr, int size);
void audioBeforeTask(void);
void *audioAllocate(const char *label, ALHeap *heap, int count, int size);
void audioRunTask(AudioInfo *info);
int audioFetchSamples(int addr, int len, void *state);
ALDMAproc audioBindFetcher(void **state);
void audioFinishTransfers(int count);
void audioInit(void);

#endif
