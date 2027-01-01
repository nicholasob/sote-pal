#include "device.h"
#include "pak.h"

/* Shared command buffer for Controller Pak transfers. */
PifMemory gPakBuffer;

/* guess: this query shares a unit with both routines for the command buffer. */
/* Asks the first gControllerPortCount ports and sets a bit in present for each one with a Controller Pak. */
int pakQueryPresent(OSMesgQueue *queue, unsigned char *present)
{
    int result;
    OSMesg message;
    unsigned char connected;
    unsigned char bits = 0;
    ControllerStatus status[MAX_CONTROLLERS];
    int i;
    int retries = 3;

    serialAccessAcquire();
    do {
        pakBuildStatusPacket(COMMAND_STATUS);
        result = serialStartDma(DMA_WRITE, &gPakBuffer);
        messageReceive(queue, &message, QUEUE_WAIT);
        result = serialStartDma(DMA_READ, &gPakBuffer);
        messageReceive(queue, &message, QUEUE_WAIT);
        pakParseStatus(&connected, status);
        for (i = 0; i < gControllerPortCount; i++) {
            if (!(status[i].status & STATUS_PAK_ERROR)) {
                retries--;
                break;
            }
        }
        if (i == gControllerPortCount) {
            retries = 0;
        }
    } while (retries > 0);
    for (i = 0; i < gControllerPortCount; i++) {
        if (status[i].error == 0 && (status[i].status & STATUS_PAK_PRESENT)) {
            bits |= 1 << i;
        }
    }
    serialAccessRelease();
    gSerialPacketCommand = COMMAND_RESET;
    *present = bits;
    return result;
}

/* Fills gPakBuffer with a PIF status or reset command for each polled controller port. */
void pakBuildStatusPacket(unsigned char command)
{
    unsigned char *channel;
    StatusFormat format;
    int i;

    for (i = 0; i < PIF_WORDS; i++) {
        gPakBuffer.words[i] = 0;
    }
    gPakBuffer.packet.control = PIF_CONTROL_EXECUTE;
    channel = (unsigned char *)&gPakBuffer;
    format.align = PIF_FILL_BYTE;
    format.sendSize = STATUS_SEND_BYTES;
    format.receiveSize = STATUS_RECV_BYTES;
    format.command = command;
    format.typeLow = PIF_FILL_BYTE;
    format.typeHigh = PIF_FILL_BYTE;
    format.status = PIF_FILL_BYTE;
    format.pad = PIF_FILL_BYTE;
    for (i = 0; i < gControllerPortCount; i++) {
        *(StatusFormat *)channel = format;
        channel += sizeof(StatusFormat);
    }
    *channel = COMMAND_END;
}

/* Unpacks the status replies in gPakBuffer and marks every port that answered, even without a Pak. */
void pakParseStatus(unsigned char *responding, ControllerStatus *status)
{
    unsigned char *channel;
    StatusFormat format;
    int i;
    unsigned char bits;

    bits = 0;
    channel = (unsigned char *)&gPakBuffer;
    for (i = 0; i < gControllerPortCount; i++, channel += sizeof(StatusFormat), status++) {
        format = *(StatusFormat *)channel;
        status->error = CHANNEL_ERROR(format);
        if (status->error == 0) {
            status->type = (format.typeHigh << 8) | format.typeLow;
            status->status = format.status;
            bits |= 1 << i;
        }
    }
    *responding = bits;
}
