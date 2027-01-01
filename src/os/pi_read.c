#include "device.h"

/* guess: the locked cartridge read forms a separate unit. */

/* Acquires the cartridge bus lock and reads one 32-bit word from the cartridge. */
int cartReadWord(unsigned int address, unsigned int *data)
{
    register int result;

    cartAccessAcquire();
    result = cartReadWordRaw(address, data);
    cartAccessRelease();
    return result;
}
