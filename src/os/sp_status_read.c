#include "sp_registers.h"

/* guess: file name. The surrounding alignment separates this function. */

/* Reads the signal processor status register at 0xA4040010. */
unsigned int coprocessorGetStatus(void)
{
    return SP_STATUS_REG;
}
