/* guess: file name. This function lies far behind pi_manager.c and only reads its manager. */
#include "device.h"

/* Returns the cartridge manager command queue, or null if the manager is inactive. */
OSMesgQueue *cartGetCommandQueue(void)
{
    if (!gCartManager.active) {
        return 0;
    }
    return gCartManager.commandQueue;
}
