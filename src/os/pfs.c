#include "processor.h"
#include "pak.h"

#define ID_BLOCK 1
#define ID_COPIES 4
#define LABEL_BLOCK 7
#define MAX_BANKS 62
#define DEVICE_PRESENT 1

unsigned short func_800C35A0(unsigned char *data, int length)
{
    unsigned int sum = 0;
    unsigned char *next = data;
    int i;

    for (i = 0; i < length; i++) {
        sum += *next++;
        sum &= 0xFFFF;
    }
    return sum;
}

int func_800C361C(unsigned short *data, unsigned short *sum, unsigned short *invertedSum)
{
    unsigned short value = 0;
    int i;

    *sum = *invertedSum = value;
    for (i = 0; i < 28; i += 2) {
        value = *(unsigned short *)((unsigned int)data + i);
        *sum += value;
        *invertedSum += ~value;
    }
    return 0;
}

int func_800C3718(PakState *pak, PakId *oldId, PakId *newId)
{
    int result;
    unsigned char block[BLOCK_SIZE];
    unsigned char readBack[BLOCK_SIZE];
    int i;
    int banks;
    int present;
    unsigned short copies[ID_COPIES];

    PAK_SELECT_FIRST_BANK(pak)
    newId->repaired = 0xFFFFFFFF;
    newId->random = func_800C3510();
    newId->serialMid = oldId->serialMid;
    newId->serialLow = oldId->serialLow;

    /* Count the banks. A write to a missing bank shows up in the first one. */
    banks = 0;
    while (banks < MAX_BANKS) {
        pak->activeBank = banks;
        PAK_CHECK(func_800C4180(pak))
        PAK_CHECK(func_800C41F0(pak->queue, pak->channel, 0, block))
        block[0] = banks | 0x80;
        for (i = 1; i < BLOCK_SIZE; i++) {
            block[i] = ~block[i];
        }
        PAK_CHECK(func_800C4580(pak->queue, pak->channel, 0, block, 0))
        PAK_CHECK(func_800C41F0(pak->queue, pak->channel, 0, readBack))
        for (i = 0; i < BLOCK_SIZE; i++) {
            if (readBack[i] != block[i]) {
                break;
            }
        }
        if (i != BLOCK_SIZE) {
            break;
        }
        if (banks > 0) {
            pak->activeBank = 0;
            PAK_CHECK(func_800C4180(pak))
            PAK_CHECK(func_800C41F0(pak->queue, pak->channel, 0, block))
            if (block[0] != 0x80) {
                break;
            }
        }
        banks++;
    }
    pak->activeBank = 0;
    PAK_CHECK(func_800C4180(pak))

    if (banks > 0) {
        present = DEVICE_PRESENT;
    } else {
        present = 0;
    }
    newId->deviceId = (oldId->deviceId & 0xFFFE) | present;
    newId->banks = banks;
    newId->version = oldId->version;
    func_800C361C((unsigned short *)newId, &newId->checksum, &newId->invertedChecksum);

    copies[0] = 1;
    copies[1] = 3;
    copies[2] = 4;
    copies[3] = 6;
    for (i = 0; i < ID_COPIES; i++) {
        PAK_CHECK(func_800C4580(pak->queue, pak->channel, copies[i], (unsigned char *)newId, 1))
    }
    PAK_CHECK(func_800C41F0(pak->queue, pak->channel, ID_BLOCK, block))
    for (i = 0; i < BLOCK_SIZE; i++) {
        if (block[i] != ((unsigned char *)newId)[i]) {
            return ERROR_ID_FATAL;
        }
    }
    return 0;
}

int func_800C3A64(PakState *pak, PakId *id)
{
    unsigned short copies[ID_COPIES];
    int result;
    unsigned short sum;
    unsigned short invertedSum;
    int i;
    int j;

    PAK_SELECT_FIRST_BANK(pak)
    copies[0] = 1;
    copies[1] = 3;
    copies[2] = 4;
    copies[3] = 6;
    for (i = 1; i < ID_COPIES; i++) {
        PAK_CHECK(func_800C41F0(pak->queue, pak->channel, copies[i], (unsigned char *)id))
        func_800C361C((unsigned short *)id, &sum, &invertedSum);
        if (id->checksum == sum && id->invertedChecksum == invertedSum) {
            break;
        }
    }
    if (i == ID_COPIES) {
        return ERROR_ID_FATAL;
    }
    for (j = 0; j < ID_COPIES; j++) {
        if (j != i) {
            PAK_CHECK(func_800C4580(pak->queue, pak->channel, copies[j], (unsigned char *)id, 1))
        }
    }
    return 0;
}

int func_800C3BC8(PakState *pak)
{
    int i;
    unsigned short sum;
    unsigned short invertedSum;
    unsigned char block[BLOCK_SIZE];
    PakId newId;
    int result;
    PakId *id;

    PAK_SELECT_FIRST_BANK(pak)
    PAK_CHECK(func_800C41F0(pak->queue, pak->channel, ID_BLOCK, block))
    func_800C361C((unsigned short *)block, &sum, &invertedSum);
    id = (PakId *)block;
    if (id->checksum != sum || id->invertedChecksum != invertedSum) {
        result = func_800C3A64(pak, id);
        if (result == ERROR_ID_FATAL) {
            PAK_CHECK(func_800C3718(pak, id, &newId))
            id = &newId;
        } else if (result != 0) {
            return result;
        }
    }
    if (!(id->deviceId & DEVICE_PRESENT)) {
        PAK_CHECK(func_800C3718(pak, id, &newId))
        id = &newId;
        if (!(id->deviceId & DEVICE_PRESENT)) {
            return ERROR_DEVICE;
        }
    }
    for (i = 0; i < BLOCK_SIZE; i++) {
        pak->id[i] = *(unsigned char *)((unsigned int)id + i);
    }
    pak->version = id->version;
    pak->banks = id->banks;
    pak->inodeStart = pak->banks * 2 + 3;
    pak->dirSize = DIR_ENTRIES;
    pak->inodeTable = INODE_BLOCKS;
    pak->inodeMirror = pak->banks * INODE_BLOCKS + INODE_BLOCKS;
    pak->dirTable = pak->inodeMirror + pak->banks * INODE_BLOCKS;
    PAK_CHECK(func_800C41F0(pak->queue, pak->channel, LABEL_BLOCK, pak->label))
    return 0;
}

int func_800C3DCC(PakState *pak)
{
    int result;
    unsigned char block[BLOCK_SIZE];
    int i;

    PAK_SELECT_FIRST_BANK(pak)
    result = func_800C41F0(pak->queue, pak->channel, ID_BLOCK, block);
    if (result != 0) {
        if (result != ERROR_NEW_PACK) {
            return result;
        }
        PAK_CHECK(func_800C41F0(pak->queue, pak->channel, ID_BLOCK, block))
    }
    for (i = 0; i < BLOCK_SIZE; i++) {
        if (pak->id[i] != block[i]) {
            return ERROR_NEW_PACK;
        }
    }
    return 0;
}

int func_800C3EE4(PakState *pak, Inode *inode, unsigned char flag, unsigned char bank)
{
    unsigned char sum;
    int i;
    int result;
    int first;
    unsigned char *block;

    PAK_SELECT_FIRST_BANK(pak)
    if (bank > 0) {
        first = 1;
    } else {
        first = pak->inodeStart;
    }
    if (flag == FLAG_WRITE) {
        inode->pages[0].at.page = func_800C35A0((unsigned char *)&inode->pages[first],
                                               (PAGES_PER_BANK - first) * sizeof(PageLink));
    }
    for (i = 0; i < INODE_BLOCKS; i++) {
        block = (unsigned char *)inode + i * BLOCK_SIZE;
        if (flag == FLAG_WRITE) {
            result = func_800C4580(pak->queue, pak->channel, pak->inodeTable + bank * INODE_BLOCKS + i, block, 0);
            result = func_800C4580(pak->queue, pak->channel, pak->inodeMirror + bank * INODE_BLOCKS + i, block, 0);
        } else {
            result = func_800C41F0(pak->queue, pak->channel, pak->inodeTable + bank * INODE_BLOCKS + i, block);
        }
        if (result != 0) {
            return result;
        }
    }
    if (flag == FLAG_READ) {
        sum = func_800C35A0((unsigned char *)&inode->pages[first], (PAGES_PER_BANK - first) * sizeof(PageLink));
        if (sum != inode->pages[0].at.page) {
            /* Try the second copy and repair the first one from it. */
            for (i = 0; i < INODE_BLOCKS; i++) {
                block = (unsigned char *)inode + i * BLOCK_SIZE;
                result = func_800C41F0(pak->queue, pak->channel, pak->inodeMirror + bank * INODE_BLOCKS + i, block);
            }
            if (sum != inode->pages[0].at.page) {
                return ERROR_INCONSISTENT;
            }
            for (i = 0; i < INODE_BLOCKS; i++) {
                block = (unsigned char *)inode + i * BLOCK_SIZE;
                result = func_800C4580(pak->queue, pak->channel, pak->inodeTable + bank * INODE_BLOCKS + i, block, 0);
            }
        } else {
            for (i = 0; i < INODE_BLOCKS; i++) {
                block = (unsigned char *)inode + i * BLOCK_SIZE;
                result = func_800C4580(pak->queue, pak->channel, pak->inodeMirror + bank * INODE_BLOCKS + i, block, 0);
            }
        }
    }
    return 0;
}
