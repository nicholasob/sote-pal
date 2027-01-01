#include "pak.h"

/* Advances page along its inode chain, loading the bank inode table if needed. */
int pakNextPage(PakState *pfs, unsigned char *bank, Inode *inode, PageLink *page)
{
    int ret;

    if (*bank != page->at.bank) {
        *bank = page->at.bank;
        ret = pakAccessInode(pfs, inode, FLAG_READ, *bank);
        if (ret != 0) {
            return ret;
        }
    }
    *page = inode->pages[page->at.page];
    if (page->value < pfs->firstDataPage ||
        page->at.bank >= pfs->banks ||
        page->at.page <= 0 ||
        page->at.page >= PAGES_PER_BANK) {
        if (page->value == PAGE_END) {
            return ERROR_INVALID;
        }
        return ERROR_INCONSISTENT;
    }
    return 0;
}

/* Reads or writes a 32-byte-aligned byte range in Controller Pak file fileNo. */
int pakReadWriteFile(PakState *pfs, int fileNo, unsigned char flag, int offset,
                     int sizeInBytes, unsigned char *dataBuffer)
{
    int ret;
    DirEntry dir;
    Inode inode;
    PageLink curPage;
    int curBlock;
    int sizeInBlocks;
    unsigned char *buffer;
    unsigned char bank;
    unsigned short blockNo;

    /* Check the block boundaries and make sure the Pak has not changed. */
    if (fileNo >= pfs->dirSize || fileNo < 0) {
        return ERROR_INVALID;
    }
    if (sizeInBytes <= 0 || (sizeInBytes & (BLOCK_SIZE - 1)) != 0) {
        return ERROR_INVALID;
    }
    if (offset < 0 || (offset & (BLOCK_SIZE - 1)) != 0) {
        return ERROR_INVALID;
    }
    if (pfs->status != PAK_INITIALIZED) {
        return ERROR_INVALID;
    }
    if (pakCheckId(pfs) == ERROR_NEW_PACK) {
        return ERROR_NEW_PACK;
    }
    /* The directory in bank zero gives us the first page of the file. */
    if (pfs->activeBank != 0) {
        pfs->activeBank = 0;
        ret = pakSelectBank(pfs);
        if (ret != 0) {
            return ret;
        }
    }
    ret = pakReadBlock(pfs->queue, pfs->channel, pfs->dirTable + fileNo, (unsigned char *)&dir);
    if (ret != 0) {
        return ret;
    }
    if (dir.start.value < pfs->firstDataPage ||
        dir.start.at.bank >= pfs->banks ||
        dir.start.at.page <= 0 ||
        dir.start.at.page >= PAGES_PER_BANK) {
        if (dir.start.value == PAGE_END) {
            return ERROR_INVALID;
        }
        return ERROR_INCONSISTENT;
    }
    if (flag == FLAG_READ && !(dir.status & DIR_STATUS_WRITTEN)) {
        return ERROR_NOT_WRITTEN;
    }
    /* Follow the page chain to the requested offset. */
    bank = PAK_NO_BANK;
    curBlock = offset / BLOCK_SIZE;
    curPage = dir.start;
    while (curBlock >= BLOCKS_PER_PAGE) {
        ret = pakNextPage(pfs, &bank, &inode, &curPage);
        if (ret != 0) {
            return ret;
        }
        curBlock -= BLOCKS_PER_PAGE;
    }
    sizeInBlocks = sizeInBytes / BLOCK_SIZE;
    buffer = dataBuffer;
    /* Transfer one block at a time, switching banks as the chain requires. */
    while (sizeInBlocks > 0) {
        if (curBlock == BLOCKS_PER_PAGE) {
            ret = pakNextPage(pfs, &bank, &inode, &curPage);
            if (ret != 0) {
                return ret;
            }
            curBlock = 0;
        }
        if (pfs->activeBank != curPage.at.bank) {
            pfs->activeBank = curPage.at.bank;
            ret = pakSelectBank(pfs);
            if (ret != 0) {
                return ret;
            }
        }
        blockNo = curPage.at.page * BLOCKS_PER_PAGE + curBlock;
        if (flag == FLAG_READ) {
            ret = pakReadBlock(pfs->queue, pfs->channel, blockNo, buffer);
        } else {
            ret = pakWriteBlock(pfs->queue, pfs->channel, blockNo, buffer, 0);
        }
        if (ret != 0) {
            return ret;
        }
        buffer += BLOCK_SIZE;
        curBlock++;
        sizeInBlocks--;
    }
    /* Allow reads once the first write has succeeded. */
    if (flag == FLAG_WRITE && !(dir.status & DIR_STATUS_WRITTEN)) {
        dir.status |= DIR_STATUS_WRITTEN;
        pfs->activeBank = 0;
        ret = pakSelectBank(pfs);
        if (ret != 0) {
            return ret;
        }
        ret = pakWriteBlock(pfs->queue, pfs->channel, pfs->dirTable + fileNo, (unsigned char *)&dir, 0);
        if (ret != 0) {
            return ret;
        }
    }
    return 0;
}
