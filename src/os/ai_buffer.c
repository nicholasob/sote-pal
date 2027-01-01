#include "device.h"
#include "memory.h"

/* Hardware quirk: ending a transfer on an odd 8 KB boundary requires shifting the next buffer back 8 KB. */
#define AUDIO_PAGE_BOUNDARY 0x2000
#define AUDIO_PAGE_MASK 0x3FFF

/* guess: the file name and the type of the flag. */
unsigned char gAudioShiftNextBuffer = 0;

/* Submits an audio buffer to DMA, compensating for the 8 KB boundary hardware quirk. */
int audioSubmitBuffer(void *buffer, unsigned int size)
{
    unsigned char *dmaAddr = buffer;

    if (gAudioShiftNextBuffer) {
        dmaAddr -= AUDIO_PAGE_BOUNDARY;
    }

    if ((((unsigned int)buffer + size) & AUDIO_PAGE_MASK) == AUDIO_PAGE_BOUNDARY) {
        gAudioShiftNextBuffer = 1;
    } else {
        gAudioShiftNextBuffer = 0;
    }

    if (audioQueueIsFull()) {
        return -1;
    }

    AUDIO_DRAM_ADDR_REG = addressToPhysical(dmaAddr);
    AUDIO_LENGTH_REG = size;
    return 0;
}
