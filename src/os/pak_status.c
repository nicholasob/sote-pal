#include "pak.h"

/* guess: shared 64-byte PIF command buffer for Controller Pak transfers. */
PifMemory D_80197D20;

/* guess: this query shares a unit with both routines for the command buffer. */
int func_800CC1A0(OSMesgQueue *queue, unsigned char *present)
{
    int result;
    OSMesg message;
    unsigned char connected;
    unsigned char bits = 0;
    ControllerStatus status[MAX_CONTROLLERS];
    int i;
    int retries = 3;

    func_800CA860();
    do {
        func_800CC33C(COMMAND_STATUS);
        result = func_800CA8D0(DMA_WRITE, &D_80197D20);
        func_800BE6E0(queue, &message, 1);
        result = func_800CA8D0(DMA_READ, &D_80197D20);
        func_800BE6E0(queue, &message, 1);
        func_800CC414(&connected, status);
        for (i = 0; i < D_80197C11; i++) {
            if (!(status[i].status & STATUS_PAK_ERROR)) {
                retries--;
                break;
            }
        }
        if (i == D_80197C11) {
            retries = 0;
        }
    } while (retries > 0);
    for (i = 0; i < D_80197C11; i++) {
        if (status[i].error == 0 && (status[i].status & STATUS_PAK_PRESENT)) {
            bits |= 1 << i;
        }
    }
    func_800CA8A4();
    D_80197C10 = COMMAND_RESET;
    *present = bits;
    return result;
}

void func_800CC33C(unsigned char command)
{
    unsigned char *channel;
    StatusFormat format;
    int i;

    for (i = 0; i < PIF_WORDS; i++) {
        D_80197D20.words[i] = 0;
    }
    D_80197D20.packet.control = 1;
    channel = (unsigned char *)&D_80197D20;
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

void func_800CC414(unsigned char *present, ControllerStatus *status)
{
    unsigned char *channel;
    StatusFormat format;
    int i;
    unsigned char bits;

    bits = 0;
    channel = (unsigned char *)&D_80197D20;
    for (i = 0; i < D_80197C11; i++, channel += sizeof(StatusFormat), status++) {
        format = *(StatusFormat *)channel;
        status->error = CHANNEL_ERROR(format);
        if (status->error == 0) {
            status->type = (format.typeHigh << 8) | format.typeLow;
            status->status = format.status;
            bits |= 1 << i;
        }
    }
    *present = bits;
}
