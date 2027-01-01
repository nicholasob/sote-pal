#include "controller.h"
#include "device.h"
#include "memory.h"
#include "processor.h"

/* guess: serial interface (SI) registers. */
#define SI_DRAM_ADDR_REG (*(volatile unsigned int *)0xA4800000)
#define SI_PIF_READ_REG (*(volatile unsigned int *)0xA4800004)
#define SI_PIF_WRITE_REG (*(volatile unsigned int *)0xA4800010)
#define PIF_RAM 0x1FC007C0
#define PIF_RAM_SIZE 64

/* Starts a 64-byte DMA transfer between DRAM and PIF RAM, managing data cache. */
int serialStartDma(int direction, void *buffer)
{
    if (serialIsBusy()) {
        return -1;
    }
    if (direction == DMA_WRITE) {
        cacheWriteBackData(buffer, PIF_RAM_SIZE);
    }
    SI_DRAM_ADDR_REG = addressToPhysical(buffer);
    if (direction == DMA_READ) {
        SI_PIF_READ_REG = PIF_RAM;
    } else {
        SI_PIF_WRITE_REG = PIF_RAM;
    }
    if (direction == DMA_READ) {
        cacheInvalidateData(buffer, PIF_RAM_SIZE);
    }
    return 0;
}
