#include "controller.h"

/* guess: one channel of a pad read in the PIF command memory. */
typedef struct {
    unsigned char align;
    unsigned char sendSize;
    unsigned char receiveSize;
    unsigned char command;
    unsigned short buttons;
    signed char stickX;
    signed char stickY;
} ReadFormat;

int func_800C1040(OSMesgQueue *queue)
{
    int result = 0;
    int i;

    func_800CA860();
    if (D_80197C10 != COMMAND_READ) {
        func_800C11AC();
        result = func_800CA8D0(DMA_WRITE, &D_80197BD0);
        func_800BE6E0(queue, 0, 1);
    }
    for (i = 0; i < PIF_WORDS; i++) {
        D_80197BD0.words[i] = 0xFF;
    }
    D_80197BD0.packet.control = 0;
    result = func_800CA8D0(DMA_READ, &D_80197BD0);
    D_80197C10 = COMMAND_READ;
    func_800CA8A4();
    return result;
}

void func_800C1104(ControllerPad *pad)
{
    unsigned char *channel;
    ReadFormat format;
    int i;

    channel = (unsigned char *)&D_80197BD0;
    for (i = 0; i < D_80197C11; i++, channel += sizeof(ReadFormat), pad++) {
        format = *(ReadFormat *)channel;
        pad->error = CHANNEL_ERROR(format);
        if (pad->error == 0) {
            pad->buttons = format.buttons;
            pad->stickX = format.stickX;
            pad->stickY = format.stickY;
        }
    }
}

void func_800C11AC(void)
{
    unsigned char *channel;
    ReadFormat format;
    int i;

    channel = (unsigned char *)&D_80197BD0;
    for (i = 0; i < PIF_WORDS; i++) {
        D_80197BD0.words[i] = 0;
    }
    D_80197BD0.packet.control = 1;
    format.align = 0xFF;
    format.sendSize = 1;
    format.receiveSize = 4;
    format.command = COMMAND_READ;
    format.buttons = 0xFFFF;
    format.stickX = -1;
    format.stickY = -1;
    for (i = 0; i < D_80197C11; i++) {
        *(ReadFormat *)channel = format;
        channel += sizeof(ReadFormat);
    }
    *channel = COMMAND_END;
}
