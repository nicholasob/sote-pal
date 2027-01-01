#include "main_init.h"
#include "scheduler.h"
#include "sound_driver.h"
#include "sound_task.h"
#include "audio/fx.h"
#include "os/memory.h"
#include "os/processor.h"

/*
 * Starts the sound and makes a piece of it each time audioRunWhenDue in scheduler.c finds that one is due.
 *
 * guess: the end of this file. Between the settings and the task record in sound_driver.c lie four bytes that the
 * type of the record does not need, as at the end of an object. The only later function of the driver at which
 * another object can begin is audioBindFetcher.
 */

ALSndPlayer *gSoundPlayer = &gSoundPlayerState;
int gAudioDisabled = 0;         /* nonzero disables audio updates; stays zero in PAL */
int gMusicDisabled = 0;         /* nonzero suppresses new requests from musicUpdate */
int gAudioPendingTransfers = 0; /* number of audio sample transfers queued in the current frame */
int gAudioCommandListIndex = 0; /* current index into the audio command list array */

/* guess: the player, configuration and bank share an object with the settings. */
ALSndPlayer gSoundPlayerState;
ALSndpConfig gSoundPlayerSettings;
ALBank *gSoundBank;
ALBankFile *gSoundBankFile;

extern unsigned char gBootMicrocode[];
extern unsigned char gAudioBootCodeEnd[];       /* the same place as gBootMicrocodeEnd */

/* Reads audio bank bytes from the cartridge synchronously. */
void audioReadCartridge(unsigned int devAddr, void *dramAddr, int size)
{
    OSIoMesg request;
    OSMesg message;

    cacheInvalidateData(dramAddr, size);
    cartStartDma(&request, REQUEST_PRIORITY_NORMAL, DMA_READ, devAddr, dramAddr, size,
                 &gCartridgeQueue);
    messageReceive(&gCartridgeQueue, &message, QUEUE_WAIT);
}

/* Empty in PAL, called after allocating from the heap. */
void audioAfterAllocate(void)
{
}

/* Empty in PAL, called before preparing the command list. */
void audioBeforeTask(void)
{
}

/* Allocates memory from the audio heap and invokes the post-allocation hook. */
void *audioAllocate(const char *label, ALHeap *heap, int count, int size)
{
    void *ptr = audioHeapAllocate(0, 0, heap, count, size);

    audioAfterAllocate();
    return ptr;
}

/* Sets per-frame sample counts, initializes the synthesizer and allocates audio frame buffers. */
void audioManagerInit(ALSynConfig *config)
{
    int i;
    float samples;

    samples = (float)config->outputRate * 3.0f / 60.0f;
    gAudioFrameSamples = (int)samples;
    if (gAudioFrameSamples < samples) {
        gAudioFrameSamples++;
    }
    if (gAudioFrameSamples & 15) {
        gAudioFrameSamples = (gAudioFrameSamples & ~15) + 16;
    }
    gAudioMinSamples = gAudioFrameSamples - 16;
    gAudioMaxSamples = gAudioFrameSamples + EXTRA_SAMPLES;
    audioOpen(&gAudioManager.globals, config);

    for (i = 0; i < COMMAND_LISTS; i++) {
        gAudioManager.commands[i] =
            audioAllocate("ACMDList", config->heap, 1, MAX_COMMANDS * sizeof(Acmd));
    }
    for (i = 0; i < OUTPUT_BUFFERS; i++) {
        gAudioManager.info[i] = audioAllocate("AudioInfo", config->heap, 1, sizeof(AudioInfo));
        gAudioManager.info[i]->data = audioAllocate("AudioInfoData", config->heap, 1, gAudioMaxSamples * 4);
        gAudioManager.info[i]->samples = 0;
        gAudioTask.bootCodeSize = (unsigned int)gAudioBootCodeEnd - (unsigned int)gBootMicrocode;
    }
    messageQueueInit(&gAudioTransferQueue, gAudioTransferMessages, DMA_REQUESTS);
    gAudioManager.index = 0;
}

/* Initializes the audio heap, sample transfer buffers, synthesizer and sound player. */
void audioInit(void)
{
    int i;
    ALHeap *heap = &gAudioHeap;
    ALSynConfig config;
    unsigned char *aligned;

    for (i = 0; i < sizeof(gAudioHeapMemory);) {
        gAudioHeapMemory[i++] = 0;
    }
    aligned = (unsigned char *)(((unsigned int)gAudioHeapMemory + 63) & ~63);
    gAudioHeapBase = aligned;
    audioHeapInit(heap, gAudioHeapBase, HEAP_SIZE);

    audioLinkRemove(&gAudioSampleBuffers[0].link);
    for (i = 0; i < DMA_BUFFERS; i++) {
        if (i < DMA_BUFFERS - 1) {
            audioLinkInsert(&gAudioSampleBuffers[i + 1].link, &gAudioSampleBuffers[i].link);
        }
        gAudioSampleBuffers[i].data = audioAllocate("dmaBuff", heap, 1, DMA_BYTES);
    }
    gAudioSampleLists.used = 0;
    gAudioSampleLists.free = gAudioSampleBuffers;

    config.maxVVoices = 16;
    config.maxPVoices = 16;
    config.maxUpdates = 64;
    config.dmaproc = audioBindFetcher;
    config.fxType = AL_FX_SMALLROOM;
    config.outputRate = audioSetFrequency(22050);
    config.heap = heap;
    audioManagerInit(&config);
    soundInit();
}

/* The scheduler may interrupt a graphics task to run this audio task. */
void audioRunFrame(void)
{
    AudioInfo *info;

    if (!gAudioDisabled) {
        soundUpdate();
        audioFinishTransfers(gAudioPendingTransfers);
        gAudioPendingTransfers = 0;

        info = gAudioManager.info[gAudioManager.index];
        schedulerBeginAudio();
        audioRunTask(info);
        schedulerEndAudio();
        audioSubmitBuffer(info->data, info->samples * 4);

        gAudioManager.index = (gAudioManager.index + 1) % OUTPUT_BUFFERS;
        gAudioCommandListIndex = (gAudioCommandListIndex + 1) % COMMAND_LISTS;
        gAudioFrame++;
        audioAfterFrame();
    }
}

/* Synthesizes one audio command list for info and runs it on the signal processor. */
void audioRunTask(AudioInfo *info)
{
    Acmd *end;
    short *output;
    short samplesLeft;
    int count;
    Acmd *start;
    int bytes;

    audioBeforeTask();
    output = (short *)addressToPhysical(info->data);
    samplesLeft = audioOutputBytesLeft() >> 2;
    info->samples = (gAudioFrameSamples - samplesLeft + EXTRA_SAMPLES) & ~15;
    if (info->samples < gAudioMinSamples) {
        info->samples = gAudioMinSamples;
    }

    end = synthRenderFrame(gAudioManager.commands[gAudioCommandListIndex], &count, output, info->samples);
    /* The PAL driver halts on a command list overflow. */
    if (count > MAX_COMMANDS) {
        for (;;) {
        }
    }

    start = gAudioManager.commands[gAudioCommandListIndex];
    bytes = (end - start) * sizeof(Acmd);
    gAudioTask.inputSize = bytes;
    gAudioTask.input = start;
    cacheWriteBackAllData();
    schedulerRunAudio(&gAudioTask);
}

/* Empty in PAL, no direct callers in the export. */
void func_8000635C(void)
{
}

/* Return a physical sample address. On a miss, queue a transfer and keep buffers sorted by cartridge address. */
int audioFetchSamples(int addr, int len, void *state)
{
    DmaBuffer *buffer;
    int offset;
    int addrEnd;
    int end;
    unsigned char *data;
    DmaBuffer *previous = 0;

    for (buffer = gAudioSampleLists.used; buffer; buffer = (DmaBuffer *)buffer->link.next) {
        end = buffer->address + DMA_BYTES;
        addrEnd = (unsigned int)addr + len;
        /* PAL compares the starts unsigned and the ends signed. */
        if ((unsigned int)addr < buffer->address) {
            break;
        }
        if (addrEnd <= end) {
            buffer->lastUsed = gAudioFrame;
            data = buffer->data + (addr - buffer->address);
            return addressToPhysical(data);
        }
        previous = buffer;
    }

    buffer = gAudioSampleLists.free;
    gAudioSampleLists.free = (DmaBuffer *)buffer->link.next;
    audioLinkRemove(&buffer->link);
    if (previous) {
        audioLinkInsert(&buffer->link, &previous->link);
    } else if (gAudioSampleLists.used) {
        previous = gAudioSampleLists.used;

        gAudioSampleLists.used = buffer;
        buffer->link.next = &previous->link;
        buffer->link.prev = 0;
        previous->link.prev = &buffer->link;
    } else {
        gAudioSampleLists.used = buffer;
        buffer->link.next = 0;
        buffer->link.prev = 0;
    }

    data = buffer->data;
    offset = addr & 1;
    addr -= offset;
    buffer->address = addr;
    buffer->lastUsed = gAudioFrame;
    cartStartDma(&gAudioTransferRequests[gAudioPendingTransfers++], REQUEST_PRIORITY_NORMAL, DMA_READ,
                 addr, data, DMA_BYTES, &gAudioTransferQueue);
    return addressToPhysical(data) + offset;
}
