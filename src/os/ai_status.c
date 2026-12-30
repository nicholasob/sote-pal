/* guess: file and register name. PAL has padding behind this function. In front there is none, so it
 * could also end initialize.c, but it shares nothing with that file. */
#include "task.h"

#define AI_STATUS_REG (*(volatile unsigned int *)0xA450000C)

unsigned int func_800C08C0(void)
{
    return AI_STATUS_REG;
}
