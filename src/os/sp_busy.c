#include "sp_registers.h"

/* guess: file name. The surrounding alignment separates this function. */
#define SP_STATUS_BUSY 0x01C            /* DMA busy (0x04) | DMA full (0x08) | I/O busy (0x10) */

/* Returns 1 if signal processor DMA or I/O is busy, otherwise 0. */
int coprocessorIsBusy(void)
{
    register unsigned int status = SP_STATUS_REG;

    if (status & SP_STATUS_BUSY) {
        return 1;
    }
    return 0;
}
