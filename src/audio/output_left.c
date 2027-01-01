#include "audio.h"

/* Audio interface DMA length register. */
#define AUDIO_DMA_LENGTH_REG (*(volatile unsigned int *)0xA4500004)

/* Reads the audio interface register for remaining output DMA bytes. */
unsigned int audioOutputBytesLeft(void)
{
    return AUDIO_DMA_LENGTH_REG;
}
