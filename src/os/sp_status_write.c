#include "sp_registers.h"

/* guess: file name. The surrounding alignment separates this function. */

void func_800C9E40(unsigned int status)
{
    SP_STATUS_REG = status;
}
