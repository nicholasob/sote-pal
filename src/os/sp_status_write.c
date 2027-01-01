#include "sp_registers.h"

/* guess: file name. The surrounding alignment separates this function. */

/* Writes clear/set command bits to the signal processor status register. */
void coprocessorSetStatus(unsigned int status)
{
    SP_STATUS_REG = status;
}
