#include "controller.h"

/* guess: the controller count setter occupies the interval before initialization. */
/* Sets how many controller ports are polled per packet, clamped to MAX_CONTROLLERS. */
int controllerSetCount(unsigned char count)
{
    int result = 0;

    serialAccessAcquire();
    if (count > MAX_CONTROLLERS) {
        gControllerPortCount = MAX_CONTROLLERS;
    } else {
        gControllerPortCount = count;
    }
    /* Invalidate the cached command so the next transfer rebuilds the PIF packet. */
    gSerialPacketCommand = COMMAND_END;
    serialAccessRelease();
    return result;
}
