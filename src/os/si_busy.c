#include "controller.h"

/* guess: separate SI busy check following the floating point formatter. */
#define SI_STATUS_REG (*(volatile unsigned int *)0xA4800018)
#define SERIAL_BUSY 3                   /* DMA busy (bit 0) | I/O busy (bit 1) */

/* Returns 1 if the serial interface DMA or I/O is busy, otherwise 0. */
int serialIsBusy(void)
{
    register unsigned int status = SI_STATUS_REG;

    if (status & SERIAL_BUSY) {
        return 1;
    }
    return 0;
}
