#include "pak.h"
#include "processor.h"

#define ID_BLOCK 1
#define ID_COPIES 4
#define LABEL_BLOCK 7
#define MAX_BANKS 62
#define PAK_ID_DATA_BYTES 28            /* bytes in PakId before the two 16-bit checksum fields */
#define PAK_ID_REPAIRED 0xFFFFFFFF      /* marker written to PakId.repaired by pakRebuildId */
#define PAK_PROBE_MARKER 0x80           /* high bit set on block[0] when probing RAM banks */

/* Returns the 16-bit sum of length bytes from data. */
unsigned short pakSumBytes(unsigned char *data, int length)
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

/* Adds up the first 14 halfwords of a PakId, and separately their bitwise complements. */
int pakComputeIdChecksums(unsigned short *data, unsigned short *sum, unsigned short *invertedSum)
{
    unsigned short value = 0;
    int i;

    *sum = *invertedSum = value;
    for (i = 0; i < PAK_ID_DATA_BYTES; i += 2) {
        value = *(unsigned short *)((unsigned int)data + i);
        *sum += value;
        *invertedSum += ~value;
    }
    return 0;
}

/* Probes Pak RAM banks, builds a repaired PakId and writes all four ID blocks. */
int pakRebuildId(PakState *pak, PakId *oldId, PakId *newId)
{
    int result;
    unsigned char block[BLOCK_SIZE];
    unsigned char readBack[BLOCK_SIZE];
    int i;
    int banks;
    int present;
    unsigned short copies[ID_COPIES];

    PAK_SELECT_FIRST_BANK(pak)
    newId->repaired = PAK_ID_REPAIRED;
    newId->random = cpuGetCount();
    newId->serialMid = oldId->serialMid;
    newId->serialLow = oldId->serialLow;

    /* Check that each bank retains its marker without overwriting bank zero. */
    banks = 0;
    while (banks < MAX_BANKS) {
        pak->activeBank = banks;
        PAK_CHECK(pakSelectBank(pak))
        PAK_CHECK(pakReadBlock(pak->queue, pak->channel, 0, block))
        block[0] = banks | PAK_PROBE_MARKER;
        for (i = 1; i < BLOCK_SIZE; i++) {
            block[i] = ~block[i];
        }
        PAK_CHECK(pakWriteBlock(pak->queue, pak->channel, 0, block, 0))
        PAK_CHECK(pakReadBlock(pak->queue, pak->channel, 0, readBack))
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
            PAK_CHECK(pakSelectBank(pak))
            PAK_CHECK(pakReadBlock(pak->queue, pak->channel, 0, block))
            if (block[0] != PAK_PROBE_MARKER) {
                break;
            }
        }
        banks++;
    }
    pak->activeBank = 0;
    PAK_CHECK(pakSelectBank(pak))

    if (banks > 0) {
        present = DEVICE_PRESENT;
    } else {
        present = 0;
    }
    newId->deviceId = (oldId->deviceId & PAK_DEVICE_ID_MASK) | present;
    newId->banks = banks;
    newId->version = oldId->version;
    pakComputeIdChecksums((unsigned short *)newId, &newId->checksum, &newId->invertedChecksum);

    /* The four mirrored identification blocks live at blocks 1, 3, 4 and 6. */
    copies[0] = ID_BLOCK;
    copies[1] = 3;
    copies[2] = 4;
    copies[3] = 6;
    for (i = 0; i < ID_COPIES; i++) {
        PAK_CHECK(pakWriteBlock(pak->queue, pak->channel, copies[i], (unsigned char *)newId, 1))
    }
    PAK_CHECK(pakReadBlock(pak->queue, pak->channel, ID_BLOCK, block))
    for (i = 0; i < BLOCK_SIZE; i++) {
        if (block[i] != ((unsigned char *)newId)[i]) {
            return ERROR_ID_FATAL;
        }
    }
    return 0;
}

/* Finds a valid PakId in block 3, 4 or 6 and writes it into the other three blocks. */
int pakRepairId(PakState *pak, PakId *id)
{
    unsigned short copies[ID_COPIES];
    int result;
    unsigned short sum;
    unsigned short invertedSum;
    int i;
    int j;

    PAK_SELECT_FIRST_BANK(pak)
    /* The four mirrored identification blocks live at blocks 1, 3, 4 and 6. */
    copies[0] = ID_BLOCK;
    copies[1] = 3;
    copies[2] = 4;
    copies[3] = 6;
    for (i = 1; i < ID_COPIES; i++) {
        PAK_CHECK(pakReadBlock(pak->queue, pak->channel, copies[i], (unsigned char *)id))
        pakComputeIdChecksums((unsigned short *)id, &sum, &invertedSum);
        if (id->checksum == sum && id->invertedChecksum == invertedSum) {
            break;
        }
    }
    if (i == ID_COPIES) {
        return ERROR_ID_FATAL;
    }
    for (j = 0; j < ID_COPIES; j++) {
        if (j != i) {
            PAK_CHECK(pakWriteBlock(pak->queue, pak->channel, copies[j], (unsigned char *)id, 1))
        }
    }
    return 0;
}

/* Reads and repairs the PakId if needed, populates pak geometry fields and reads the label. */
int pakLoadId(PakState *pak)
{
    int i;
    unsigned short sum;
    unsigned short invertedSum;
    unsigned char block[BLOCK_SIZE];
    PakId newId;
    int result;
    PakId *id;

    PAK_SELECT_FIRST_BANK(pak)
    PAK_CHECK(pakReadBlock(pak->queue, pak->channel, ID_BLOCK, block))
    pakComputeIdChecksums((unsigned short *)block, &sum, &invertedSum);
    id = (PakId *)block;
    if (id->checksum != sum || id->invertedChecksum != invertedSum) {
        result = pakRepairId(pak, id);
        if (result == ERROR_ID_FATAL) {
            PAK_CHECK(pakRebuildId(pak, id, &newId))
            id = &newId;
        } else if (result != 0) {
            return result;
        }
    }
    if (!(id->deviceId & DEVICE_PRESENT)) {
        PAK_CHECK(pakRebuildId(pak, id, &newId))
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
    pak->firstDataPage = pak->banks * 2 + 3;
    pak->dirSize = DIR_ENTRIES;
    pak->inodeTable = INODE_BLOCKS;
    pak->inodeMirror = pak->banks * INODE_BLOCKS + INODE_BLOCKS;
    pak->dirTable = pak->inodeMirror + pak->banks * INODE_BLOCKS;
    PAK_CHECK(pakReadBlock(pak->queue, pak->channel, LABEL_BLOCK, pak->label))
    return 0;
}

/* Reads block 1 and compares it to pak->id, returning ERROR_NEW_PACK on mismatch. */
int pakCheckId(PakState *pak)
{
    int result;
    unsigned char block[BLOCK_SIZE];
    int i;

    PAK_SELECT_FIRST_BANK(pak)
    result = pakReadBlock(pak->queue, pak->channel, ID_BLOCK, block);
    if (result != 0) {
        if (result != ERROR_NEW_PACK) {
            return result;
        }
        PAK_CHECK(pakReadBlock(pak->queue, pak->channel, ID_BLOCK, block))
    }
    for (i = 0; i < BLOCK_SIZE; i++) {
        if (pak->id[i] != block[i]) {
            return ERROR_NEW_PACK;
        }
    }
    return 0;
}

/* Reads or writes the mirrored 8-block page table (inode) for bank, checking its sum. */
int pakAccessInode(PakState *pak, Inode *inode, unsigned char flag, unsigned char bank)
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
        first = pak->firstDataPage;
    }
    if (flag == FLAG_WRITE) {
        inode->pages[0].at.page = pakSumBytes((unsigned char *)&inode->pages[first],
                                               (PAGES_PER_BANK - first) * sizeof(PageLink));
    }
    for (i = 0; i < INODE_BLOCKS; i++) {
        block = (unsigned char *)inode + i * BLOCK_SIZE;
        if (flag == FLAG_WRITE) {
            result = pakWriteBlock(pak->queue, pak->channel, pak->inodeTable + bank * INODE_BLOCKS + i, block, 0);
            result = pakWriteBlock(pak->queue, pak->channel, pak->inodeMirror + bank * INODE_BLOCKS + i, block, 0);
        } else {
            result = pakReadBlock(pak->queue, pak->channel, pak->inodeTable + bank * INODE_BLOCKS + i, block);
        }
        if (result != 0) {
            return result;
        }
    }
    if (flag == FLAG_READ) {
        sum = pakSumBytes((unsigned char *)&inode->pages[first], (PAGES_PER_BANK - first) * sizeof(PageLink));
        if (sum != inode->pages[0].at.page) {
            /* Read the second copy. If its checksum fits the sum of the first one, repair the first one from it. */
            for (i = 0; i < INODE_BLOCKS; i++) {
                block = (unsigned char *)inode + i * BLOCK_SIZE;
                result = pakReadBlock(pak->queue, pak->channel, pak->inodeMirror + bank * INODE_BLOCKS + i, block);
            }
            if (sum != inode->pages[0].at.page) {
                return ERROR_INCONSISTENT;
            }
            for (i = 0; i < INODE_BLOCKS; i++) {
                block = (unsigned char *)inode + i * BLOCK_SIZE;
                result = pakWriteBlock(pak->queue, pak->channel, pak->inodeTable + bank * INODE_BLOCKS + i, block, 0);
            }
        } else {
            for (i = 0; i < INODE_BLOCKS; i++) {
                block = (unsigned char *)inode + i * BLOCK_SIZE;
                result = pakWriteBlock(pak->queue, pak->channel, pak->inodeMirror + bank * INODE_BLOCKS + i, block, 0);
            }
        }
    }
    return 0;
}
