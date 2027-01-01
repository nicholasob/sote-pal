/* guess: file name. PAL has padding behind this function. In front there is none, so it
 * could also end system_init.c, but it shares nothing with that file. */
#include "device.h"

/* Reads the hardware audio interface status register at 0xA450000C. */
unsigned int audioGetStatus(void)
{
    return AUDIO_STATUS_REG;
}
