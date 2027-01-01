#include "device.h"
#include "video.h"

#define AUDIO_MIN_DAC_RATE 132
#define AUDIO_BIT_RATE_DIVISOR 66
#define AUDIO_MAX_BIT_RATE 16

/* Programs audio hardware clock dividers for frequency Hz and returns the actual rate. */
int audioSetFrequency(unsigned int frequency)
{
    register unsigned int dacRate;
    register unsigned char bitRate;
    register float divider;

    divider = (float)gVideoClock / (float)frequency + 0.5f;
    dacRate = (unsigned int)divider;
    if (dacRate < AUDIO_MIN_DAC_RATE) {
        return -1;
    }

    bitRate = dacRate / AUDIO_BIT_RATE_DIVISOR;
    if (bitRate > AUDIO_MAX_BIT_RATE) {
        bitRate = AUDIO_MAX_BIT_RATE;
    }

    AUDIO_DAC_RATE_REG = dacRate - 1;
    AUDIO_BIT_RATE_REG = bitRate - 1;
    AUDIO_CONTROL_REG = AUDIO_DMA_ENABLE;

    return gVideoClock / (int)dacRate;
}
