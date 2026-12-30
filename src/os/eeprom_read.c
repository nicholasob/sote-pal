#include "eeprom.h"

/* guess: file name. func_800CA250 lies between this unit and eeprom_io.c, with padding on both sides. */

int func_800C9F50(OSMesgQueue *queue, unsigned char block, unsigned char *buffer)
{
    int result = 0;
    int i = 0;
    unsigned char *channel = (unsigned char *)&D_80197C60;
    ControllerStatus status;
    EepromFormat format;

    if (block > EEPROM_BLOCK_COUNT) {
        return -1;
    }
    func_800CA860();
    result = func_800CA5EC(queue, &status);
    if (result != 0 || status.type != TYPE_EEPROM) {
        return ERROR_NO_DEVICE;
    }
    while (status.status & STATUS_BUSY) {
        func_800CA5EC(queue, &status);
    }
    func_800CA140(block);
    result = func_800CA8D0(DMA_WRITE, &D_80197C60);
    func_800BE6E0(queue, 0, 1);
    for (i = 0; i < PIF_WORDS; i++) {
        D_80197C60.words[i] = 0xFF;
    }
    D_80197C60.packet.control = 0;
    result = func_800CA8D0(DMA_READ, &D_80197C60);
    D_80197C10 = COMMAND_READ_EEPROM;
    func_800BE6E0(queue, 0, 1);
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        channel++;
    }
    format = *(EepromFormat *)channel;
    result = CHANNEL_ERROR(format);
    if (result == 0) {
        for (i = 0; i < EEPROM_BLOCK_SIZE; i++) {
            *buffer++ = format.data[i];
        }
    }
    func_800CA8A4();
    return result;
}

void func_800CA140(unsigned char block)
{
    unsigned char *channel;
    EepromFormat format;
    int i;

    channel = (unsigned char *)&D_80197C60;
    for (i = 0; i < PIF_WORDS; i++) {
        D_80197C60.words[i] = 0xFF;
    }
    D_80197C60.packet.control = 1;
    format.sendSize = 2;
    format.receiveSize = EEPROM_BLOCK_SIZE;
    format.command = COMMAND_READ_EEPROM;
    format.block = block;
    for (i = 0; i < EEPROM_BLOCK_SIZE; i++) {
        format.data[i] = 0;
    }
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        *channel++ = 0;
    }
    *(EepromFormat *)channel = format;
    channel += sizeof(EepromFormat);
    *channel = COMMAND_END;
}
