#include "device.h"
#include "pak_block.h"

#define BANK_SELECT_BLOCK (0x8000 / BLOCK_SIZE)

/* guess: this function shares the file with the next two. PAL has no padding on
 * either side of it, so it could also end pak_id.c or stand alone. */
/* Switches the Controller Pak to bank pak->activeBank by writing the bank-select block. */
int pakSelectBank(PakState *pak)
{
    unsigned char block[BLOCK_SIZE];
    int i;
    int result;

    for (i = 0; i < BLOCK_SIZE; i++) {
        block[i] = pak->activeBank;
    }
    result = pakWriteBlock(pak->queue, pak->channel, BANK_SELECT_BLOCK, block, 0);
    return result;
}

/* Reads a 32-byte block from the Controller Pak with CRC verification and retries. */
int pakReadBlock(OSMesgQueue *queue, int channel, unsigned short address, unsigned char *buffer)
{
    int result;
    int i;
    unsigned char *entry;
    BlockFormat format;
    int retry;
    unsigned char crc;

    entry = (unsigned char *)&gPakBuffer;
    retry = INITIAL_RETRY_COUNTER;
    serialAccessAcquire();
    gSerialPacketCommand = COMMAND_READ_PAK;
    pakBuildReadPacket(channel, address);
    result = serialStartDma(DMA_WRITE, entry);
    messageReceive(queue, 0, QUEUE_WAIT);
    do {
        for (i = 0; i < PIF_WORDS; i++) {
            gPakBuffer.words[i] = PIF_FILL_BYTE;
        }
        entry = (unsigned char *)&gPakBuffer;
        gPakBuffer.packet.control = PIF_CONTROL_NONE;
        result = serialStartDma(DMA_READ, &gPakBuffer);
        messageReceive(queue, 0, QUEUE_WAIT);
        if (channel != 0) {
            for (i = 0; i < channel; i++) {
                entry++;
            }
        }
        format = *(BlockFormat *)entry;
        result = CHANNEL_ERROR(format);
        if (result == 0) {
            crc = pakBlockCrc(format.data);
            if (crc != format.crc) {
                result = pakCheckChannel(queue, channel);
                if (result != 0) {
                    serialAccessRelease();
                    return result;
                }
                result = ERROR_TRANSFER;
            } else {
                for (i = 0; i < BLOCK_SIZE; i++) {
                    *buffer++ = format.data[i];
                }
            }
        }
    } while (result == ERROR_TRANSFER && retry-- >= 0);
    serialAccessRelease();
    return result;
}

/* Fills gPakBuffer with a PIF command to read one 32-byte block from channel. */
void pakBuildReadPacket(int channel, unsigned short address)
{
    unsigned char *entry;
    BlockFormat format;
    int i;

    entry = (unsigned char *)&gPakBuffer;
    for (i = 0; i < PIF_WORDS; i++) {
        gPakBuffer.words[i] = 0;
    }
    gPakBuffer.packet.control = PIF_CONTROL_EXECUTE;
    format.align = PIF_FILL_BYTE;
    format.sendSize = PAK_READ_SEND_BYTES;
    format.receiveSize = PAK_READ_RECV_BYTES;
    format.command = COMMAND_READ_PAK;
    format.address = (address << 5) | pakAddressCrc(address);
    format.crc = PIF_FILL_BYTE;
    for (i = 0; i < BLOCK_SIZE; i++) {
        format.data[i] = PIF_FILL_BYTE;
    }
    if (channel != 0) {
        for (i = 0; i < channel; i++) {
            *entry++ = PIF_SKIP_CHANNEL;
        }
    }
    *(BlockFormat *)entry = format;
    entry += sizeof(BlockFormat);
    *entry = COMMAND_END;
}
