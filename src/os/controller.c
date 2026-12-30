#include "controller.h"
#include "timer.h"

#define POWER_UP_USEC 500000

PifMemory D_80197BD0;
unsigned char D_80197C10;
unsigned char D_80197C11;
OSTimer D_80197C18;
OSMesgQueue D_80197C38;
OSMesg D_80197C50[1];

int D_800E9200 = 0; /* guess: controllers were initialized */

int func_800C2100(OSMesgQueue *queue, unsigned char *present, ControllerStatus *status)
{
    OSMesg message;
    int result = 0;
    unsigned long long now;
    OSTimer timer;
    OSMesgQueue timerQueue;

    if (D_800E9200) {
        return 0;
    }
    D_800E9200 = 1;

    now = func_800CB6A0();
    if (now < USEC_TO_CYCLES(POWER_UP_USEC)) {
        func_800BE940(&timerQueue, &message, 1);
        func_800CA250(&timer, USEC_TO_CYCLES(POWER_UP_USEC) - now, 0, &timerQueue, &message);
        func_800BE6E0(&timerQueue, &message, 1);
    }

    D_80197C11 = MAX_CONTROLLERS;
    func_800C23CC(COMMAND_RESET);
    result = func_800CA8D0(DMA_WRITE, &D_80197BD0);
    func_800BE6E0(queue, &message, 1);
    result = func_800CA8D0(DMA_READ, &D_80197BD0);
    func_800BE6E0(queue, &message, 1);
    func_800C22FC(present, status);
    D_80197C10 = COMMAND_RESET;
    func_800CA810();
    func_800BE940(&D_80197C38, D_80197C50, 1);
    return result;
}

void func_800C22FC(unsigned char *present, ControllerStatus *status)
{
    unsigned char *channel;
    StatusFormat format;
    int i;
    unsigned char bits;

    bits = 0;
    channel = (unsigned char *)&D_80197BD0;
    for (i = 0; i < D_80197C11; i++, channel += sizeof(StatusFormat), status++) {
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

void func_800C23CC(unsigned char command)
{
    unsigned char *channel;
    StatusFormat format;
    int i;

    for (i = 0; i < PIF_WORDS; i++) {
        D_80197BD0.words[i] = 0;
    }
    D_80197BD0.packet.control = 1;
    channel = (unsigned char *)&D_80197BD0;
    format.align = 0xFF;
    format.sendSize = 1;
    format.receiveSize = 3;
    format.command = command;
    format.typeLow = 0xFF;
    format.typeHigh = 0xFF;
    format.status = 0xFF;
    format.pad = 0xFF;
    for (i = 0; i < D_80197C11; i++) {
        *(StatusFormat *)channel = format;
        channel += sizeof(StatusFormat);
    }
    *channel = COMMAND_END;
}
