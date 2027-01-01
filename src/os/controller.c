#include "controller.h"
#include "device.h"
#include "eeprom.h"

#define POWER_UP_USEC 500000

PifMemory gControllerBuffer;    /* 64-byte PIF command and response buffer for controller queries and reads */
unsigned char gSerialPacketCommand; /* COMMAND_READ or COMMAND_STATUS: still in the PIF, can be used again */
unsigned char gControllerPortCount; /* number of controller ports polled per serial packet (up to 4) */
OSTimer gSerialDelayTimer;          /* timer used to wait 12 ms between consecutive EEPROM block transfers */
OSMesgQueue gSerialDelayQueue;      /* message queue waited on by EEPROM transfers for timer completion */
OSMesg gSerialDelayMessages[1];

int gControllersInitialized = 0; /* nonzero after controllerInit has run once */

/* Waits for power-up, probes all controller ports and initializes serial bus queues. */
int controllerInit(OSMesgQueue *queue, unsigned char *present, ControllerStatus *status)
{
    OSMesg message;
    int result = 0;
    unsigned long long now;
    OSTimer timer;
    OSMesgQueue timerQueue;

    if (gControllersInitialized) {
        return 0;
    }
    gControllersInitialized = 1;

    now = timerGetTime();
    if (now < USEC_TO_CYCLES(POWER_UP_USEC)) {
        messageQueueInit(&timerQueue, &message, 1);
        timerStart(&timer, USEC_TO_CYCLES(POWER_UP_USEC) - now, 0, &timerQueue, &message);
        messageReceive(&timerQueue, &message, QUEUE_WAIT);
    }

    gControllerPortCount = MAX_CONTROLLERS;
    controllerBuildStatusPacket(COMMAND_RESET);
    result = serialStartDma(DMA_WRITE, &gControllerBuffer);
    messageReceive(queue, &message, QUEUE_WAIT);
    result = serialStartDma(DMA_READ, &gControllerBuffer);
    messageReceive(queue, &message, QUEUE_WAIT);
    controllerParseStatus(present, status);
    gSerialPacketCommand = COMMAND_RESET;
    serialAccessInit();
    messageQueueInit(&gSerialDelayQueue, gSerialDelayMessages, 1);
    return result;
}

/* Unpacks controller status replies from gControllerBuffer and sets the present bitmask. */
void controllerParseStatus(unsigned char *present, ControllerStatus *status)
{
    unsigned char *channel;
    StatusFormat format;
    int i;
    unsigned char bits;

    bits = 0;
    channel = (unsigned char *)&gControllerBuffer;
    for (i = 0; i < gControllerPortCount; i++, channel += sizeof(StatusFormat), status++) {
        format = *(StatusFormat *)channel;
        status->error = CHANNEL_ERROR(format);
        if (status->error == 0) {
            /* The low byte of the type comes first on the wire. */
            status->type = (format.typeHigh << 8) | format.typeLow;
            status->status = format.status;
            bits |= 1 << i;
        }
    }
    *present = bits;
}

/* Fills gControllerBuffer with a PIF status or reset command for each polled port. */
void controllerBuildStatusPacket(unsigned char command)
{
    unsigned char *channel;
    StatusFormat format;
    int i;

    for (i = 0; i < PIF_WORDS; i++) {
        gControllerBuffer.words[i] = 0;
    }
    gControllerBuffer.packet.control = PIF_CONTROL_EXECUTE;
    channel = (unsigned char *)&gControllerBuffer;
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
