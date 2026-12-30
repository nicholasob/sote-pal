#include "sp_registers.h"

/* guess: file name. The surrounding alignment separates this function. */
#define SP_STATUS_HALT 0x001

int func_800C9E50(unsigned int pc)
{
    register unsigned int status = SP_STATUS_REG;

    if (!(status & SP_STATUS_HALT)) {
        return -1;
    }
    SP_PC_REG = pc;
    return 0;
}
