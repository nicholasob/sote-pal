/* guess: file name. Cartridge (PI) access of the OS library. PAL has padding on both sides. */
#define PI_STATUS_REG (*(volatile unsigned int *)0xA4600010)
#define UNCACHED(address) (*(volatile unsigned int *)((address) | 0xA0000000))

/* guess: DMA and I/O busy bits. */
#define STATUS_BUSY 3

extern unsigned int D_80000308; /* guess: base address of the cartridge */

int func_800C99E0(unsigned int address, unsigned int *data)
{
    register unsigned int status = PI_STATUS_REG;

    while (status & STATUS_BUSY) {
        status = PI_STATUS_REG;
    }
    *data = UNCACHED(D_80000308 | address);
    return 0;
}
