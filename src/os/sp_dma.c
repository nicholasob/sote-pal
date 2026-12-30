#include "sp_registers.h"

/* guess: file name. The surrounding alignment separates this function. */

extern unsigned int func_800BEBC0(void *address);

int func_800C9E90(int direction, unsigned int spAddress, void *dramAddress, unsigned int size)
{
    if (func_800C9F20()) {
        return -1;
    }
    SP_MEM_ADDR_REG = spAddress;
    SP_DRAM_ADDR_REG = func_800BEBC0(dramAddress);
    if (direction == 0) {
        SP_WR_LEN_REG = size - 1;
    } else {
        SP_RD_LEN_REG = size - 1;
    }
    return 0;
}
