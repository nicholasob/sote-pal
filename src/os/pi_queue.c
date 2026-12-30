/* guess: file name. This function lies far behind pi.c and only reads its manager. */
#include "device.h"

extern DeviceManager D_800E91E0;

OSMesgQueue *func_800C4A60(void)
{
    if (!D_800E91E0.active) {
        return 0;
    }
    return D_800E91E0.commandQueue;
}
