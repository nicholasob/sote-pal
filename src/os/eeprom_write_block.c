#include "device.h"
#include "eeprom.h"

/* guess: defined here and not in eeprom_read_block.c. The address fits both. */
PifMemory gEepromBuffer;

/* Writes a single 8-byte block to cartridge EEPROM via the serial interface. */
int eepromWriteBlock(OSMesgQueue *queue, unsigned char block, unsigned char *buffer)
{
    int result = 0;
    int i;
    unsigned char *channel = (unsigned char *)&gEepromBuffer;
    EepromFormat format;
    ControllerStatus status;

    if (block > EEPROM_BLOCK_COUNT) {
        return -1;
    }
    serialAccessAcquire();
    result = eepromQueryStatus(queue, &status);
    if (result != 0 || status.type != TYPE_EEPROM) {
        return ERROR_NO_DEVICE;
    }
    while (status.status & SAVE_BUSY) {
        eepromQueryStatus(queue, &status);
    }
    eepromBuildWritePacket(block, buffer);
    result = serialStartDma(DMA_WRITE, &gEepromBuffer);
    messageReceive(queue, 0, QUEUE_WAIT);
    for (i = 0; i < PIF_WORDS; i++) {
        gEepromBuffer.words[i] = PIF_FILL_BYTE;
    }
    gEepromBuffer.packet.control = PIF_CONTROL_NONE;
    result = serialStartDma(DMA_READ, &gEepromBuffer);
    gSerialPacketCommand = COMMAND_WRITE_EEPROM;
    messageReceive(queue, 0, QUEUE_WAIT);
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        channel++;
    }
    format = *(EepromFormat *)channel;
    result = CHANNEL_ERROR(format);
    serialAccessRelease();
    return result;
}

/* Fills gEepromBuffer with a PIF command to write one EEPROM block. */
void eepromBuildWritePacket(unsigned char block, unsigned char *buffer)
{
    unsigned char *channel;
    EepromFormat format;
    int i;

    channel = (unsigned char *)&gEepromBuffer;
    for (i = 0; i < PIF_WORDS; i++) {
        gEepromBuffer.words[i] = PIF_FILL_BYTE;
    }
    gEepromBuffer.packet.control = PIF_CONTROL_EXECUTE;
    format.sendSize = SAVE_WRITE_SEND_BYTES;
    format.receiveSize = SAVE_WRITE_RECV_BYTES;
    format.command = COMMAND_WRITE_EEPROM;
    format.block = block;
    for (i = 0; i < EEPROM_BLOCK_SIZE; i++) {
        format.data[i] = *buffer++;
    }
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        *channel++ = PIF_SKIP_CHANNEL;
    }
    *(EepromFormat *)channel = format;
    channel += sizeof(EepromFormat);
    *channel = COMMAND_END;
}

/* Queries EEPROM channel 4 status through gEepromBuffer and fills status. */
int eepromQueryStatus(OSMesgQueue *queue, ControllerStatus *status)
{
    int result = 0;
    int i;
    unsigned char *channel = (unsigned char *)&gEepromBuffer;
    StatusFormat format;

    for (i = 0; i < PIF_WORDS; i++) {
        gEepromBuffer.words[i] = 0;
    }
    gEepromBuffer.packet.control = PIF_CONTROL_EXECUTE;
    channel = (unsigned char *)&gEepromBuffer;
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        *channel++ = PIF_SKIP_CHANNEL;
    }
    format.align = PIF_FILL_BYTE;
    format.sendSize = STATUS_SEND_BYTES;
    format.receiveSize = STATUS_RECV_BYTES;
    format.command = COMMAND_STATUS;
    format.typeLow = PIF_FILL_BYTE;
    format.typeHigh = PIF_FILL_BYTE;
    format.status = PIF_FILL_BYTE;
    format.pad = PIF_FILL_BYTE;
    *(StatusFormat *)channel = format;
    channel += sizeof(StatusFormat);
    *channel = COMMAND_END;

    result = serialStartDma(DMA_WRITE, &gEepromBuffer);
    messageReceive(queue, 0, QUEUE_WAIT);
    gSerialPacketCommand = COMMAND_WRITE_EEPROM;
    result = serialStartDma(DMA_READ, &gEepromBuffer);
    messageReceive(queue, 0, QUEUE_WAIT);
    if (result != 0) {
        return result;
    }

    channel = (unsigned char *)&gEepromBuffer;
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
