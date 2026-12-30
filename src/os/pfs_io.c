#include "pak_block.h"

#define BANK_SELECT_BLOCK (0x8000 / BLOCK_SIZE)

/* guess: this function shares the file with the next two. PAL has no padding on
 * either side of it, so it could also end pfs.c or stand alone. */
int func_800C4180(PakState *pak)
{
    unsigned char block[BLOCK_SIZE];
    int i;
    int result;

    for (i = 0; i < BLOCK_SIZE; i++) {
        block[i] = pak->activeBank;
    }
    result = func_800C4580(pak->queue, pak->channel, BANK_SELECT_BLOCK, block, 0);
    return result;
}

int func_800C41F0(OSMesgQueue *queue, int channel, unsigned short address, unsigned char *buffer)
{
    int result;
    int i;
    unsigned char *entry;
    BlockFormat format;
    int retry;
    unsigned char crc;

    entry = (unsigned char *)&D_80197D20;
    retry = RETRIES;
    func_800CA860();
    D_80197C10 = COMMAND_READ_PAK;
    func_800C441C(channel, address);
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
            crc = func_800CC720(format.data);
            if (crc != format.crc) {
                result = func_800C2564(queue, channel);
                if (result != 0) {
                    func_800CA8A4();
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
    func_800CA8A4();
    return result;
}

void func_800C441C(int channel, unsigned short address)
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
    format.sendSize = 3;
    format.receiveSize = BLOCK_SIZE + 1;
    format.command = COMMAND_READ_PAK;
    format.address = (address << 5) | func_800CC670(address);
    format.crc = 0xFF;
    for (i = 0; i < BLOCK_SIZE; i++) {
        format.data[i] = 0xFF;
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
