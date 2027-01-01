#include "controller.h"

/* guess: file name. Serial interface (SI) access of the OS library. Both functions could also be units of their own. */
/* Maps a physical address into the uncached direct-mapped segment. */
#define UNCACHED(address) (*(volatile unsigned int *)((address) | 0xA0000000))

/* Reads one 32-bit word from the serial address space if the interface is idle. */
int serialReadWordRaw(unsigned int address, unsigned int *data)
{
    if (serialIsBusy()) {
        return -1;
    }
    *data = UNCACHED(address);
    return 0;
}

/* Writes one 32-bit word to the serial address space if the interface is idle. */
int serialWriteWordRaw(unsigned int address, unsigned int data)
{
    if (serialIsBusy()) {
        return -1;
    }
    UNCACHED(address) = data;
    return 0;
}
