#include "os/processor.h"
#include "sound_driver.h"
#include "scheduler.h"
#include "sound_task.h"

/*
 * guess: the end of this file. Between the settings and the task record in sound_driver.c lie
 * four bytes that the type of the record does not need, as at the end of an object. The only
 * later function of the driver at which another object can begin is func_800064E0.
 */

ALSndPlayer *D_800D11B8 = &D_800F0060;
int D_800D11BC = 0;
int D_800D11C0 = 0;
int D_800D11C4 = 0;
int D_800D11C8 = 0;

/* guess: the player, configuration and bank share an object with the settings. */
ALSndPlayer D_800F0060;
ALSndpConfig D_800F00B8;
ALBank *D_800F00C4;
ALBankFile *D_800F00C8;

extern unsigned char D_800CEE60[];
extern unsigned char D_800CEF30[];
extern unsigned char D_800F0B28[HEAP_SIZE + 64]; /* func_80006038 clears all of it */
extern OSMesgQueue D_8013E330;

extern int func_800BE5D0(OSIoMesg *request, int priority, int direction, unsigned int devAddr,
                         void *dramAddr, unsigned int size, OSMesgQueue *returnQueue);
extern void func_800BE90C(ALGlobals *g, ALSynConfig *c);
extern void func_800BE970(ALHeap *hp, unsigned char *base, int len);
extern int func_800BE9B0(unsigned int frequency);
extern int func_800BEB10(void *data, unsigned int size);
extern unsigned int func_800BEBC0(void *address);
extern unsigned int func_800BEC40(void);

void func_80005D80(unsigned int devAddr, void *dramAddr, int size)
{
    OSIoMesg request;
    OSMesg message;

    func_800BE520(dramAddr, size);
    func_800BE5D0(&request, 0, 0, devAddr, dramAddr, size, &D_8013E330);
    func_800BE6E0(&D_8013E330, &message, 1);
}

/* Empty in PAL, called after allocating from the heap. */
void func_80005DF4(void)
{
}

/* Empty in PAL, called before preparing the command list. */
void func_80005DFC(void)
{
}

void *func_80005E04(const char *label, ALHeap *heap, int count, int size)
{
    void *ptr = func_800BE820(0, 0, heap, count, size);

    func_80005DF4();
    return ptr;
}

void func_80005E54(ALSynConfig *config)
{
    int i;
    float samples;

    samples = (float)config->outputRate * 3.0f / 60.0f;
    frameSamples = (int)samples;
    if (frameSamples < samples) {
        frameSamples++;
    }
    if (frameSamples & 15) {
        frameSamples = (frameSamples & ~15) + 16;
    }
    minSamples = frameSamples - 16;
    maxSamples = frameSamples + EXTRA_SAMPLES;
    func_800BE90C(&audioManager.globals, config);

    for (i = 0; i < COMMAND_LISTS; i++) {
        audioManager.commands[i] =
            func_80005E04("ACMDList", config->heap, 1, MAX_COMMANDS * sizeof(Acmd));
    }
    for (i = 0; i < OUTPUT_BUFFERS; i++) {
        audioManager.info[i] = func_80005E04("AudioInfo", config->heap, 1, sizeof(AudioInfo));
        audioManager.info[i]->data = func_80005E04("AudioInfoData", config->heap, 1, maxSamples * 4);
        audioManager.info[i]->samples = 0;
        audioTask.bootCodeSize = (unsigned int)D_800CEF30 - (unsigned int)D_800CEE60;
    }
    func_800BE940(&dmaQueue, dmaMessages, DMA_REQUESTS);
    audioManager.index = 0;
}

void func_80006038(void)
{
    int i;
    ALHeap *heap = &audioHeap;
    ALSynConfig config;
    unsigned char *aligned;

    for (i = 0; i < sizeof(heapStorage);) {
        heapStorage[i++] = 0;
    }
    aligned = (unsigned char *)(((unsigned int)heapStorage + 63) & ~63);
    heapBase = aligned;
    func_800BE970(heap, heapBase, HEAP_SIZE);

    func_800BE880(&dmaBuffers[0].link);
    for (i = 0; i < DMA_BUFFERS; i++) {
        if (i < DMA_BUFFERS - 1) {
            func_800BE8B0(&dmaBuffers[i + 1].link, &dmaBuffers[i].link);
        }
        dmaBuffers[i].data = func_80005E04("dmaBuff", heap, 1, DMA_BYTES);
    }
    dmaState.used = 0;
    dmaState.free = dmaBuffers;

    config.maxVVoices = 16;
    config.maxPVoices = 16;
    config.maxUpdates = 64;
    config.dmaproc = func_800064E0;
    config.fxType = 1;
    config.outputRate = func_800BE9B0(22050);
    config.heap = heap;
    func_80005E54(&config);
    func_80006618();
}

/* The scheduler yields the graphics task around the audio task. */
void func_80006198(void)
{
    AudioInfo *info;

    if (!audioDisabled) {
        func_80006898();
        func_800064F8(pendingDmas);
        pendingDmas = 0;

        info = audioManager.info[audioManager.index];
        func_8001391C();
        func_80006268(info);
        func_800139B8();
        func_800BEB10(info->data, info->samples * 4);

        audioManager.index = (audioManager.index + 1) % OUTPUT_BUFFERS;
        commandListIndex = (commandListIndex + 1) % COMMAND_LISTS;
        audioFrame++;
        func_80006C1C();
    }
}

/* Empty in PAL, no direct callers in the export. */
void func_80006268(AudioInfo *info)
{
    Acmd *end;
    short *output;
    short samplesLeft;
    int count;
    Acmd *start;
    int bytes;

    func_80005DFC();
    output = (short *)func_800BEBC0(info->data);
    samplesLeft = func_800BEC40() >> 2;
    info->samples = (frameSamples - samplesLeft + EXTRA_SAMPLES) & ~15;
    if (info->samples < minSamples) {
        info->samples = minSamples;
    }

    end = func_800BED98(audioManager.commands[commandListIndex], &count, output, info->samples);
    /* The PAL driver halts on a command list overflow. */
    if (count > MAX_COMMANDS) {
        for (;;) {
        }
    }

    start = audioManager.commands[commandListIndex];
    bytes = (end - start) * sizeof(Acmd);
    audioTask.inputSize = bytes;
    audioTask.input = start;
    func_800BF320();
    func_800138B4(&audioTask);
}

void func_8000635C(void)
{
}

/* Keep the active DMA buffers in device address order. */
int func_80006364(int addr, int len, void *state)
{
    DmaBuffer *buffer;
    int offset;
    int addrEnd;
    int end;
    unsigned char *data;
    DmaBuffer *previous = 0;

    for (buffer = dmaState.used; buffer; buffer = (DmaBuffer *)buffer->link.next) {
        end = buffer->address + DMA_BYTES;
        addrEnd = (unsigned int)addr + len;
        /* PAL compares the starts unsigned and the ends signed. */
        if ((unsigned int)addr < buffer->address) {
            break;
        }
        if (addrEnd <= end) {
            buffer->lastUsed = audioFrame;
            data = buffer->data + (addr - buffer->address);
            return func_800BEBC0(data);
        }
        previous = buffer;
    }

    buffer = dmaState.free;
    dmaState.free = (DmaBuffer *)buffer->link.next;
    func_800BE880(&buffer->link);
    if (previous) {
        func_800BE8B0(&buffer->link, &previous->link);
    } else if (dmaState.used) {
        previous = dmaState.used;

        dmaState.used = buffer;
        buffer->link.next = &previous->link;
        buffer->link.prev = 0;
        previous->link.prev = &buffer->link;
    } else {
        dmaState.used = buffer;
        buffer->link.next = 0;
        buffer->link.prev = 0;
    }

    data = buffer->data;
    offset = addr & 1;
    addr -= offset;
    buffer->address = addr;
    buffer->lastUsed = audioFrame;
    func_800BE5D0(&dmaRequests[pendingDmas++], 0, 0, addr, data, DMA_BYTES, &dmaQueue);
    return func_800BEBC0(data) + offset;
}
