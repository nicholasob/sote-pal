#include "os/processor.h"
#include "sound_driver.h"
#include "boot.h"
#include "sound_task.h"

extern unsigned char D_800CEE60[];
extern unsigned char D_800D0360[];
extern unsigned char D_800EFA40[];
extern unsigned char D_80195320[0x400]; /* paired yield buffers in yield_buffers.c */

/* The driver sets the boot size at startup and the command list each frame. */
SpTask D_800D11D0 = {
    2, TASK_DP_WAIT,
    D_800CEE60, 0,
    D_800D0360, 0x1000,
    D_800EFA40, 0x800,
    0, 0,
    0, 0,
    0, 0,
    D_80195320, sizeof(D_80195320)
};

/* guess: 8 unreferenced bytes from the 16-byte BSS origin at 0x800F00D0 after
 * sound_task.c (0x800F0060..0x800F00CC, padded to 0x800F00D0) to AudioManager
 * at 0x800F00D8. One 8-byte scalar/struct, two 4-byte scalars/pointers, or a
 * 1..4-byte object followed by IDO 8-byte alignment before AudioManager fit. */
unsigned char D_800F00D0[8];
AudioManager D_800F00D8;
DmaState D_800F0138;
DmaBuffer D_800F0140[DMA_BUFFERS];
unsigned int D_800F0500;
int D_800F0504;
int D_800F0508;
int D_800F050C;
/* guess: one I/O message per DMA queue slot. */
OSIoMesg D_800F0510[DMA_REQUESTS];
OSMesgQueue D_800F0A10;
OSMesg D_800F0A28[DMA_REQUESTS];
unsigned char D_800F0B28[HEAP_SIZE + 64];
unsigned char *D_80112290;
ALHeap D_80112298;

/* guess: the heap descriptor ends at 0x801122A8. Two more sets of eight
 * channels would occupy this space, but there is no evidence for a type. */
unsigned char D_801122A8[0x200];

/* guess: both arrays belong to the driver. Only it uses the first one. */
SoundChannel D_801124A8[SFX_CHANNELS];
SoundChannel D_801125A8[SFX_CHANNELS];

extern double D_80190068;
extern int D_80190080;

#define frameTime         D_80190068
#define gameFrame         D_80190080

extern void func_800BF924(ALSndPlayer *player, ALSndpConfig *config);
extern void func_800BFB64(ALBankFile *file, unsigned char *table);
extern short func_800BFCB0(ALSndPlayer *player, ALSound *sound);
extern void func_800BFD50(ALSndPlayer *player, short id);
extern int func_800BFD70(ALSndPlayer *player);
extern void func_800BFD90(ALSndPlayer *player, short id);
extern void func_800BFDE0(ALSndPlayer *player);
extern void func_800BFE30(ALSndPlayer *player, short id, unsigned char priority);
extern void func_800BFE60(ALSndPlayer *player, short volume);
extern void func_800BFEC0(ALSndPlayer *player, float pitch);
extern void func_800BFF20(ALSndPlayer *player, unsigned char pan);
extern void func_800BFF80(ALSndPlayer *player);

/*
 * This label remains in the PAL constant pool without a direct code reference.
 * guess: it is the first constant of this file, because the next one is off a multiple of 16.
 */
static const char D_800E9FA0[] = "audio";

ALDMAproc func_800064E0(void **state)
{
    *state = &dmaState;
    return func_80006364;
}

void func_800064F8(int count)
{
    int i;
    OSMesg message;
    DmaBuffer *buffer;
    DmaBuffer *next;

    /* Even an empty queue consumes one of the nonblocking polls. */
    for (i = 0; i < count; i++) {
        if (func_800BE6E0(&dmaQueue, &message, 0) == -1) {
            continue;
        }
    }

    /* Keep buffers used in this frame or the preceding one. */
    buffer = dmaState.used;
    while (buffer) {
        next = (DmaBuffer *)buffer->link.next;
        if (buffer->lastUsed + 1 < audioFrame) {
            if (buffer == dmaState.used) {
                dmaState.used = (DmaBuffer *)buffer->link.next;
            }
            func_800BE880(&buffer->link);
            if (dmaState.free) {
                func_800BE8B0(&buffer->link, &dmaState.free->link);
            } else {
                dmaState.free = buffer;
                buffer->link.next = 0;
                buffer->link.prev = 0;
            }
        }
        buffer = next;
    }
}

void func_800065E8(void)
{
    int i;

    for (i = 0; i < SFX_CHANNELS; i++) {
        requestedChannels[i].volume = 0;
    }
}

void func_80006618(void)
{
    int i;
    BootHeader *segments = &D_80001270;
    int size;

    size = segments->bankEnd - segments->bankStart;
    bankFile = func_80005E04("sfxBankPtr", &audioHeap, 1, size);
    func_80005D80(segments->bankStart, bankFile, size);

    playerConfig.maxSounds = 16;
    playerConfig.maxEvents = 32;
    playerConfig.heap = &audioHeap;
    func_800BF924(soundPlayer, &playerConfig);
    func_800BFB64(bankFile, segments->table);
    soundBank = bankFile->bankArray[0];

    /* The initial settings leave both volume fields alone. */
    for (i = 0; i < SFX_CHANNELS; i++) {
        activeChannels[i].id = -1;
        activeChannels[i].sound = -1;
        activeChannels[i].continuous = 0;
        activeChannels[i].lastFrame = -1;
        activeChannels[i].priority = 0;
        activeChannels[i].pitch = 1.0f;
        activeChannels[i].pan = 64;

        requestedChannels[i].id = -1;
        requestedChannels[i].sound = -1;
        requestedChannels[i].continuous = 0;
        requestedChannels[i].lastFrame = -1;
        requestedChannels[i].priority = 0;
        requestedChannels[i].pitch = 1.0f;
        requestedChannels[i].pan = 64;
    }
}

int func_800067EC(int sound)
{
    ALInstrument *inst = soundBank->instArray[0];
    int id = -1;

    if (sound >= 0 && sound < inst->soundCount) {
        ALSound *entry = inst->soundArray[sound];

        id = func_800BFCB0(soundPlayer, entry);
    }
    return id;
}

int func_80006844(ALSndPlayer *player, int id)
{
    ALSoundState *states = player->sndState;
    PVoice *pvoice = states[id].voice.pvoice;

    if (pvoice && (unsigned int)pvoice->decoder.table->base + pvoice->decoder.table->len < (unsigned int)pvoice->decoder.memin) {
        return 1;
    }
    return 0;
}

const double D_800E9FB8[] = { 0.05 };     /* minimum pitch */
const double D_800E9FC0[] = { 64000.0 };  /* volume units per second */

void func_80006898(void)
{
    int i;
    float pitch;
    double minPitch;

    for (i = 0, minPitch = D_800E9FB8[0]; i < SFX_CHANNELS; i++) {
        if (requestedChannels[i].continuous && gameFrame != requestedChannels[i].lastFrame &&
            gameFrame != requestedChannels[i].lastFrame + 1) {
            double fadeStep = D_800E9FC0[0] * frameTime;

            requestedChannels[i].volume -= fadeStep;
            if (requestedChannels[i].volume <= 0.0) {
                requestedChannels[i].volume = 0;
                requestedChannels[i].id = -1;
                requestedChannels[i].continuous = 0;
                requestedChannels[i].lastFrame = -1;
            }
        }

        /* Release a finished channel or stop it if its input is past the end. */
        if (activeChannels[i].id != -1) {
            func_800BFD50(soundPlayer, activeChannels[i].id);
            if (func_800BFD70(soundPlayer) == 2 || func_800BFD70(soundPlayer) == 0) {
                if (requestedChannels[i].id == activeChannels[i].id) {
                    requestedChannels[i].id = -1;
                }
                func_800BFD90(soundPlayer, activeChannels[i].id);
                activeChannels[i].id = -1;
                activeChannels[i].sound = -1;
            } else if (func_80006844(soundPlayer, activeChannels[i].id)) {
                func_800BFD50(soundPlayer, activeChannels[i].id);
                func_800BFDE0(soundPlayer);
                func_800BFE30(soundPlayer, activeChannels[i].id, 0);
                activeChannels[i].priority = 0;
            }
        }

        /* Change a playing sound in place. A replacement waits for a free channel. */
        if (requestedChannels[i].id == activeChannels[i].id) {
            if (activeChannels[i].id >= 0) {
                func_800BFD50(soundPlayer, activeChannels[i].id);
                if (activeChannels[i].volume != requestedChannels[i].volume) {
                    func_800BFE60(soundPlayer, requestedChannels[i].volume);
                    activeChannels[i].volume = requestedChannels[i].volume;
                }
                if (activeChannels[i].pitch != requestedChannels[i].pitch) {
                    pitch = requestedChannels[i].pitch < minPitch ?
                            minPitch : requestedChannels[i].pitch;
                    func_800BFEC0(soundPlayer, pitch);
                    activeChannels[i].pitch = requestedChannels[i].pitch;
                }
                if (activeChannels[i].pan != requestedChannels[i].pan) {
                    func_800BFF20(soundPlayer, requestedChannels[i].pan);
                    activeChannels[i].pan = requestedChannels[i].pan;
                }
            }
        } else if (activeChannels[i].id != -1) {
            if (activeChannels[i].priority) {
                func_800BFD50(soundPlayer, activeChannels[i].id);
                func_800BFDE0(soundPlayer);
                func_800BFE30(soundPlayer, activeChannels[i].id, 0);
                activeChannels[i].priority = 0;
            }
        } else if (requestedChannels[i].sound != -1) {
            requestedChannels[i].id = func_800067EC(requestedChannels[i].sound);
            if (requestedChannels[i].id == -1) {
                continue;
            }
            func_800BFD50(soundPlayer, requestedChannels[i].id);
            pitch = requestedChannels[i].pitch < minPitch ? minPitch : requestedChannels[i].pitch;
            func_800BFEC0(soundPlayer, pitch);
            func_800BFE30(soundPlayer, requestedChannels[i].id, requestedChannels[i].priority);
            func_800BFE60(soundPlayer, requestedChannels[i].volume);
            func_800BFF20(soundPlayer, requestedChannels[i].pan);
            func_800BFF80(soundPlayer);
            activeChannels[i] = requestedChannels[i];
        }
    }
}

/* Empty in PAL, called after each frame. */
void func_80006C1C(void)
{
}
