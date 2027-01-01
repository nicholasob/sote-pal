#include "device.h"
#include "eeprom.h"

/* guess: file name. timerStart lies between this unit and eeprom_write_block.c, with padding on both sides. */

/* Reads a single 8-byte block from cartridge EEPROM via the serial interface. */
int eepromReadBlock(OSMesgQueue *queue, unsigned char block, unsigned char *buffer)
{
    int result = 0;
    int i = 0;
    unsigned char *channel = (unsigned char *)&gEepromBuffer;
    ControllerStatus status;
    EepromFormat format;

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
    eepromBuildReadPacket(block);
    result = serialStartDma(DMA_WRITE, &gEepromBuffer);
    messageReceive(queue, 0, QUEUE_WAIT);
    for (i = 0; i < PIF_WORDS; i++) {
        gEepromBuffer.words[i] = PIF_FILL_BYTE;
    }
    gEepromBuffer.packet.control = PIF_CONTROL_NONE;
    result = serialStartDma(DMA_READ, &gEepromBuffer);
    gSerialPacketCommand = COMMAND_READ_EEPROM;
    messageReceive(queue, 0, QUEUE_WAIT);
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
    serialAccessRelease();
    return result;
}

/* Fills gEepromBuffer with a PIF command to read one EEPROM block. */
void eepromBuildReadPacket(unsigned char block)
{
    unsigned char *channel;
    EepromFormat format;
    int i;

    channel = (unsigned char *)&gEepromBuffer;
    for (i = 0; i < PIF_WORDS; i++) {
        gEepromBuffer.words[i] = PIF_FILL_BYTE;
    }
    gEepromBuffer.packet.control = PIF_CONTROL_EXECUTE;
    format.sendSize = SAVE_READ_SEND_BYTES;
    format.receiveSize = EEPROM_BLOCK_SIZE;
    format.command = COMMAND_READ_EEPROM;
    format.block = block;
    for (i = 0; i < EEPROM_BLOCK_SIZE; i++) {
        format.data[i] = 0;
    }
    for (i = 0; i < EEPROM_CHANNEL; i++) {
        *channel++ = PIF_SKIP_CHANNEL;
    }
    *(EepromFormat *)channel = format;
    channel += sizeof(EepromFormat);
    *channel = COMMAND_END;
}
