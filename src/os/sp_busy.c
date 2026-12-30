#include "sp_registers.h"

/* guess: file name. The surrounding alignment separates this function. */
#define SP_STATUS_BUSY 0x01C

int func_800C9F20(void)
{
    register unsigned int status = SP_STATUS_REG;

    if (status & SP_STATUS_BUSY) {
        return 1;
    }
    return 0;
}
