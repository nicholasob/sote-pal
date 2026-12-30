#ifndef SOTE_SOUND_TASK_H
#define SOTE_SOUND_TASK_H

#include "audio/audio.h"
#include "audio/command.h"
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

/* guess: shared frame state accessed by the command builder and driver. */
typedef struct {
    short *data;
    short samples;
} AudioInfo;

typedef struct {
    Acmd *commands[COMMAND_LISTS];
    AudioInfo *info[OUTPUT_BUFFERS];
    ALGlobals globals;          /* 0x10..0x5B (0x4C bytes including maxOutSamples at +0x48) */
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
extern ALSndPlayer *D_800D11B8;
extern int D_800D11BC;
extern int D_800D11C0;
extern int D_800D11C4;
extern int D_800D11C8;
extern ALSndPlayer D_800F0060;
extern ALSndpConfig D_800F00B8;
extern ALBank *D_800F00C4;
extern ALBankFile *D_800F00C8;

/* sound_driver.c */
extern SpTask D_800D11D0;
extern AudioManager D_800F00D8;
extern DmaState D_800F0138;
extern DmaBuffer D_800F0140[];
extern unsigned int D_800F0500;
extern int D_800F0504;
extern int D_800F0508;
extern int D_800F050C;
extern OSIoMesg D_800F0510[];
extern OSMesgQueue D_800F0A10;
extern OSMesg D_800F0A28[];
extern unsigned char D_800F0B28[];
extern unsigned char *D_80112290;
extern ALHeap D_80112298;

/* guess: local names for the control variables and buffers. */
#define soundPlayer       D_800D11B8
#define audioDisabled     D_800D11BC
#define pendingDmas       D_800D11C4
#define playerConfig      D_800F00B8
#define soundBank         D_800F00C4
#define bankFile          D_800F00C8
#define dmaState          D_800F0138
#define dmaBuffers        D_800F0140
#define audioFrame        D_800F0500
#define maxSamples        D_800F050C
#define dmaRequests       D_800F0510
#define dmaQueue          D_800F0A10
#define dmaMessages       D_800F0A28
#define heapStorage       D_800F0B28
#define heapBase          D_80112290
#define audioHeap         D_80112298
#define commandListIndex  D_800D11C8
#define audioTask         D_800D11D0
#define audioManager      D_800F00D8
#define minSamples        D_800F0504
#define frameSamples      D_800F0508

void func_80005D80(unsigned int devAddr, void *dramAddr, int size);
void func_80005DFC(void);
void *func_80005E04(const char *label, ALHeap *heap, int count, int size);
void func_80006268(AudioInfo *info);
int func_80006364(int addr, int len, void *state);
ALDMAproc func_800064E0(void **state);
void func_800064F8(int count);

#endif
