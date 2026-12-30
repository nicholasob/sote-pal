#include "video.h"

int func_800BE9B0(unsigned int frequency)
{
    register unsigned int dacRate;
    register unsigned char bitRate;
    register float f;

    f = (float)D_800E916C / (float)frequency + 0.5f;
    dacRate = (unsigned int)f;
    if (dacRate < 132) {
        return -1;
    }

    bitRate = dacRate / 66;
    if (bitRate > 16) {
        bitRate = 16;
    }

    *(volatile unsigned int *)0xA4500010 = dacRate - 1;
    *(volatile unsigned int *)0xA4500014 = bitRate - 1;
    *(volatile unsigned int *)0xA4500008 = 1;

    return D_800E916C / (int)dacRate;
}
