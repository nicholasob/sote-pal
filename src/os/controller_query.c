/* guess: file name. PAL has padding on both sides of these two functions and none between them. */
#include "controller.h"
#include "device.h"

/* Starts an asynchronous PIF DMA query of controller types and pak status. */
int controllerStartQuery(OSMesgQueue *queue)
{
    int result = 0;

    serialAccessAcquire();
    if (gSerialPacketCommand != COMMAND_STATUS) {
        controllerBuildStatusPacket(COMMAND_STATUS);
        result = serialStartDma(DMA_WRITE, &gControllerBuffer);
        messageReceive(queue, 0, QUEUE_WAIT);
    }
    result = serialStartDma(DMA_READ, &gControllerBuffer);
    gSerialPacketCommand = COMMAND_STATUS;
    serialAccessRelease();
    return result;
}

/* Unpacks the latest controller status replies from gControllerBuffer into status. */
void controllerGetStatus(ControllerStatus *status)
{
    unsigned char present;

    controllerParseStatus(&present, status);
}
