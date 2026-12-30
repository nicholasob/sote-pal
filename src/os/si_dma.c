#include "processor.h"

/* guess: serial interface (SI) registers. */
#define SI_DRAM_ADDR_REG (*(volatile unsigned int *)0xA4800000)
#define SI_PIF_READ_REG (*(volatile unsigned int *)0xA4800004)
#define SI_PIF_WRITE_REG (*(volatile unsigned int *)0xA4800010)
#define PIF_RAM 0x1FC007C0
#define PIF_RAM_SIZE 64

#define DMA_READ 0
#define DMA_WRITE 1

extern unsigned int func_800BEBC0(void *address);
extern int func_800CEC20(void);

int func_800CA8D0(int direction, void *buffer)
{
    if (func_800CEC20()) {
        return -1;
    }
    if (direction == DMA_WRITE) {
        func_800C2010(buffer, PIF_RAM_SIZE);
    }
    SI_DRAM_ADDR_REG = func_800BEBC0(buffer);
    if (direction == DMA_READ) {
        SI_PIF_READ_REG = PIF_RAM;
    } else {
        SI_PIF_WRITE_REG = PIF_RAM;
    }
    if (direction == DMA_READ) {
        func_800BE520(buffer, PIF_RAM_SIZE);
    }
    return 0;
}
