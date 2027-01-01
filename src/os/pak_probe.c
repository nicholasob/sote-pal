#include "device.h"
#include "pak.h"

/* Probes a Controller Pak on channel, loads its header, checks files and initializes state. */
int pakInit(OSMesgQueue *queue, PakState *pfs, int channel)
{
    int result;

    serialAccessAcquire();
    result = pakCheckChannel(queue, channel);
    gSerialPacketCommand = COMMAND_RESET;
    serialAccessRelease();
    if (result != 0) {
        return result;
    }

    pfs->queue = queue;
    pfs->channel = channel;
    pfs->status = 0;
    result = pakLoadId(pfs);
    if (result != 0) {
        return result;
    }
    result = pakRepairFilesystem(pfs);
    pfs->status |= PAK_INITIALIZED;
    return result;
}

/* Sends the reset command to the controllers and checks whether a Pak is present on channel, or a new one. */
int pakCheckChannel(OSMesgQueue *queue, int channel)
{
    int result;
    OSMesg message;
    unsigned char responding;
    ControllerStatus status[MAX_CONTROLLERS];

    pakBuildStatusPacket(COMMAND_RESET);
    result = serialStartDma(DMA_WRITE, &gPakBuffer);
    messageReceive(queue, &message, QUEUE_WAIT);
    result = serialStartDma(DMA_READ, &gPakBuffer);
    messageReceive(queue, &message, QUEUE_WAIT);
    pakParseStatus(&responding, status);

    if ((status[channel].status & STATUS_PAK_PRESENT) &&
        (status[channel].status & STATUS_PAK_CHANGED)) {
        return ERROR_NEW_PACK;
    }
    if (status[channel].error || !(status[channel].status & STATUS_PAK_PRESENT)) {
        return ERROR_NO_PAK;
    }
    if (status[channel].status & STATUS_PAK_ERROR) {
        return ERROR_TRANSFER;
    }
    return result;
}
