#include "eeprom.h"

/* guess: defined here and not in eeprom_read.c. The address fits both. */
PifMemory D_80197C60;

int func_800CA330(OSMesgQueue *queue, unsigned char block, unsigned char *buffer)
{
    int result = 0;
    int i;
    unsigned char *channel = (unsigned char *)&D_80197C60;
    EepromFormat format;
    ControllerStatus status;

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
    func_800CA4E0(block, buffer);
    result = func_800CA8D0(DMA_WRITE, &D_80197C60);
    func_800BE6E0(queue, 0, 1);
    for (i = 0; i < PIF_WORDS; i++) {
        D_80197C60.words[i] = 0xFF;
    }
    D_80197C60.packet.control = 0;
    result = func_800CA8D0(DMA_READ, &D_80197C60);
    D_80197C10 = COMMAND_WRITE_EEPROM;
    func_800BE6E0(queue, 0, 1);
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        channel++;
    }
    format = *(EepromFormat *)channel;
    result = CHANNEL_ERROR(format);
    func_800CA8A4();
    return result;
}

void func_800CA4E0(unsigned char block, unsigned char *buffer)
{
    unsigned char *channel;
    EepromFormat format;
    int i;

    channel = (unsigned char *)&D_80197C60;
    for (i = 0; i < PIF_WORDS; i++) {
        D_80197C60.words[i] = 0xFF;
    }
    D_80197C60.packet.control = 1;
    format.sendSize = 2 + EEPROM_BLOCK_SIZE;
    format.receiveSize = 1;
    format.command = COMMAND_WRITE_EEPROM;
    format.block = block;
    for (i = 0; i < EEPROM_BLOCK_SIZE; i++) {
        format.data[i] = *buffer++;
    }
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        *channel++ = 0;
    }
    *(EepromFormat *)channel = format;
    channel += sizeof(EepromFormat);
    *channel = COMMAND_END;
}

int func_800CA5EC(OSMesgQueue *queue, ControllerStatus *status)
{
    int result = 0;
    int i;
    unsigned char *channel = (unsigned char *)&D_80197C60;
    StatusFormat format;

    for (i = 0; i < PIF_WORDS; i++) {
        D_80197C60.words[i] = 0;
    }
    D_80197C60.packet.control = 1;
    channel = (unsigned char *)&D_80197C60;
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        *channel++ = 0;
    }
    format.align = 0xFF;
    format.sendSize = 1;
    format.receiveSize = 3;
    format.command = COMMAND_STATUS;
    format.typeLow = 0xFF;
    format.typeHigh = 0xFF;
    format.status = 0xFF;
    format.pad = 0xFF;
    *(StatusFormat *)channel = format;
    channel += sizeof(StatusFormat);
    *channel = COMMAND_END;

    result = func_800CA8D0(DMA_WRITE, &D_80197C60);
    func_800BE6E0(queue, 0, 1);
    D_80197C10 = COMMAND_WRITE_EEPROM;
    result = func_800CA8D0(DMA_READ, &D_80197C60);
    func_800BE6E0(queue, 0, 1);
    if (result != 0) {
        return result;
    }

    channel = (unsigned char *)&D_80197C60;
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        *channel++ = 0;
    }
    format = *(StatusFormat *)channel;
    status->error = CHANNEL_ERROR(format);
    status->type = (format.typeHigh << 8) | format.typeLow;
    status->status = format.status;
    if (status->error != 0) {
        return status->error;
    }
    return 0;
}
