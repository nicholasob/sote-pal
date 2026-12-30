/* guess: the file name. PAL has padding in front of func_800C4580 and behind func_800C47A4. */
#include "pak_block.h"

#define FIRST_FREE_BLOCK 7

int func_800C4580(OSMesgQueue *queue, int channel, unsigned short address, unsigned char *buffer, int force)
{
    int result;
    int i;
    unsigned char *entry;
    BlockFormat format;
    int retry;
    unsigned char crc;

    entry = (unsigned char *)&D_80197D20;
    retry = RETRIES;
    /* The first blocks hold the pak identification. */
    if (force != 1 && address < FIRST_FREE_BLOCK && address != 0) {
        return 0;
    }
    func_800CA860();
    D_80197C10 = COMMAND_WRITE_PAK;
    func_800C47A4(channel, address, buffer);
    result = func_800CA8D0(DMA_WRITE, entry);
    func_800BE6E0(queue, 0, 1);
    do {
        for (i = 0; i < PIF_WORDS; i++) {
            D_80197D20.words[i] = 0xFF;
        }
        entry = (unsigned char *)&D_80197D20;
        D_80197D20.packet.control = 0;
        result = func_800CA8D0(DMA_READ, &D_80197D20);
        func_800BE6E0(queue, 0, 1);
        if (channel != 0) {
            for (i = 0; i < channel; i++) {
                entry++;
            }
        }
        format = *(BlockFormat *)entry;
        result = CHANNEL_ERROR(format);
        if (result == 0) {
            crc = func_800CC720(buffer);
            if (crc != format.crc) {
                result = func_800C2564(queue, channel);
                if (result != 0) {
                    func_800CA8A4();
                    return result;
                }
                result = ERROR_TRANSFER;
            }
        }
    } while (result == ERROR_TRANSFER && retry-- >= 0);
    func_800CA8A4();
    return result;
}

void func_800C47A4(int channel, unsigned short address, unsigned char *buffer)
{
    unsigned char *entry;
    BlockFormat format;
    int i;

    entry = (unsigned char *)&D_80197D20;
    for (i = 0; i < PIF_WORDS; i++) {
        D_80197D20.words[i] = 0;
    }
    D_80197D20.packet.control = 1;
    format.align = 0xFF;
    format.sendSize = BLOCK_SIZE + 3;
    format.receiveSize = 1;
    format.command = COMMAND_WRITE_PAK;
    format.address = (address << 5) | func_800CC670(address);
    format.crc = 0xFF;
    for (i = 0; i < BLOCK_SIZE; i++) {
        format.data[i] = *buffer++;
    }
    if (channel != 0) {
        for (i = 0; i < channel; i++) {
            *entry++ = 0;
        }
    }
    *(BlockFormat *)entry = format;
    entry += sizeof(BlockFormat);
    *entry = COMMAND_END;
}
