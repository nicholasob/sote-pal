/* guess: the file name. PAL has this function far from audioSetFrequency. */
#include "device.h"

/* Returns 1 if the audio DMA queue is full, otherwise 0. */
int audioQueueIsFull(void)
{
    register unsigned int status = AUDIO_STATUS_REG;

    if (status & AUDIO_STATUS_FULL) {
        return 1;
    } else {
        return 0;
    }
}
