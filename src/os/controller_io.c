#include "controller.h"
#include "device.h"

/* One command and reply per controller port. */
typedef struct {
    unsigned char align;
    unsigned char sendSize;
    unsigned char receiveSize;
    unsigned char command;
    unsigned short buttons;
    signed char stickX;
    signed char stickY;
} ReadFormat;

/* Starts an asynchronous PIF DMA read of controller buttons and stick positions. */
int controllerStartRead(OSMesgQueue *queue)
{
    int result = 0;
    int i;

    serialAccessAcquire();
    if (gSerialPacketCommand != COMMAND_READ) {
        controllerBuildReadPacket();
        result = serialStartDma(DMA_WRITE, &gControllerBuffer);
        messageReceive(queue, 0, QUEUE_WAIT);
    }
    for (i = 0; i < PIF_WORDS; i++) {
        gControllerBuffer.words[i] = PIF_FILL_BYTE;
    }
    gControllerBuffer.packet.control = PIF_CONTROL_NONE;
    result = serialStartDma(DMA_READ, &gControllerBuffer);
    gSerialPacketCommand = COMMAND_READ;
    serialAccessRelease();
    return result;
}

/* Unpacks button states and stick axes from gControllerBuffer into pad. */
void controllerGetPads(ControllerPad *pad)
{
    unsigned char *channel;
    ReadFormat format;
    int i;

    channel = (unsigned char *)&gControllerBuffer;
    for (i = 0; i < gControllerPortCount; i++, channel += sizeof(ReadFormat), pad++) {
        format = *(ReadFormat *)channel;
        pad->error = CHANNEL_ERROR(format);
        if (pad->error == 0) {
            pad->buttons = format.buttons;
            pad->stickX = format.stickX;
            pad->stickY = format.stickY;
        }
    }
}

/* Fills gControllerBuffer with a PIF pad-read command for each polled port. */
void controllerBuildReadPacket(void)
{
    unsigned char *channel;
    ReadFormat format;
    int i;

    channel = (unsigned char *)&gControllerBuffer;
    for (i = 0; i < PIF_WORDS; i++) {
        gControllerBuffer.words[i] = 0;
    }
    gControllerBuffer.packet.control = PIF_CONTROL_EXECUTE;
    format.align = PIF_FILL_BYTE;
    format.sendSize = PAD_READ_SEND_BYTES;
    format.receiveSize = PAD_READ_RECV_BYTES;
    format.command = COMMAND_READ;
    format.buttons = 0xFFFF;
    format.stickX = -1;
    format.stickY = -1;
    for (i = 0; i < gControllerPortCount; i++) {
        *(ReadFormat *)channel = format;
        channel += sizeof(ReadFormat);
    }
    *channel = COMMAND_END;
}
