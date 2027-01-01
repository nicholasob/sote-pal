/* guess: file name. Cartridge (PI) access of the OS library. PAL has padding on both sides. */
#include "device.h"

/* Maps a physical address into the uncached direct-mapped segment. */
#define UNCACHED(address) (*(volatile unsigned int *)((address) | 0xA0000000))

extern unsigned int gCartBaseAddress; /* guess: base address of the cartridge */

/* Waits for the cartridge bus to be idle and reads one word without locking. */
int cartReadWordRaw(unsigned int address, unsigned int *data)
{
    register unsigned int status = PI_STATUS_REG;

    while (status & CART_BUSY) {
        status = PI_STATUS_REG;
    }
    *data = UNCACHED(gCartBaseAddress | address);
    return 0;
}
