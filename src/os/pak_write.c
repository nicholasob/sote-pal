/* guess: the file name. PAL has padding in front of pakWriteBlock and behind pakBuildWritePacket. */
#include "device.h"
#include "pak_block.h"

#define PROTECTED_BLOCK_END 7

/* Writes a 32-byte block to the Controller Pak with CRC verification and retries. */
int pakWriteBlock(OSMesgQueue *queue, int channel, unsigned short address, unsigned char *buffer, int force)
{
    int result;
    int i;
    unsigned char *entry;
    BlockFormat format;
    int retry;
    unsigned char crc;

    entry = (unsigned char *)&gPakBuffer;
    retry = INITIAL_RETRY_COUNTER;
    /* Blocks 1 through 6 need an explicit override. Bank probes can still write block zero. */
    if (force != 1 && address < PROTECTED_BLOCK_END && address != 0) {
        return 0;
    }
    serialAccessAcquire();
    gSerialPacketCommand = COMMAND_WRITE_PAK;
    pakBuildWritePacket(channel, address, buffer);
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
            crc = pakBlockCrc(buffer);
            if (crc != format.crc) {
                result = pakCheckChannel(queue, channel);
                if (result != 0) {
                    serialAccessRelease();
                    return result;
                }
                result = ERROR_TRANSFER;
            }
        }
    } while (result == ERROR_TRANSFER && retry-- >= 0);
    serialAccessRelease();
    return result;
}

/* Fills gPakBuffer with a PIF command to write one 32-byte block to channel. */
void pakBuildWritePacket(int channel, unsigned short address, unsigned char *buffer)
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
    format.sendSize = PAK_WRITE_SEND_BYTES;
    format.receiveSize = PAK_WRITE_RECV_BYTES;
    format.command = COMMAND_WRITE_PAK;
    format.address = (address << 5) | pakAddressCrc(address);
    format.crc = PIF_FILL_BYTE;
    for (i = 0; i < BLOCK_SIZE; i++) {
        format.data[i] = *buffer++;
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
