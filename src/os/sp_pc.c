#include "sp_registers.h"

/* guess: file name. The surrounding alignment separates this function. */
#define SP_STATUS_HALT 0x001

/* Sets the signal processor program counter while halted, returning -1 if running. */
int coprocessorSetProgramCounter(unsigned int pc)
{
    register unsigned int status = SP_STATUS_REG;

    if (!(status & SP_STATUS_HALT)) {
        return -1;
    }
    SP_PC_REG = pc;
    return 0;
}
