#include "memory.h"
#include "sp_registers.h"

/* guess: file name. The surrounding alignment separates this function. */

/* Starts a DMA transfer between DRAM and signal processor memory if not busy. */
int coprocessorStartDma(int direction, unsigned int spAddress, void *dramAddress, unsigned int size)
{
    if (coprocessorIsBusy()) {
        return -1;
    }
    SP_MEM_ADDR_REG = spAddress;
    SP_DRAM_ADDR_REG = addressToPhysical(dramAddress);
    if (direction == DMA_FROM_SP) {
        SP_WR_LEN_REG = size - 1;
    } else {
        SP_RD_LEN_REG = size - 1;
    }
    return 0;
}
