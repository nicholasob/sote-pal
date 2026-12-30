#include "pak.h"

#define ERROR_BAD_DATA 6
#define DIR_STATUS_OCCUPIED 2

int func_800BE010(PakState *pfs, unsigned char *bank, Inode *inode, PageLink *page)
{
    int ret;

    if (*bank != page->at.bank) {
        *bank = page->at.bank;
        ret = func_800C3EE4(pfs, inode, FLAG_READ, *bank);
        if (ret != 0) {
            return ret;
        }
    }
    *page = inode->pages[page->at.page];
    if (page->value < pfs->inodeStart ||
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

int func_800BE10C(PakState *pfs, int fileNo, unsigned char flag, int offset,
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
    if (func_800C3DCC(pfs) == ERROR_NEW_PACK) {
        return ERROR_NEW_PACK;
    }
    if (pfs->activeBank != 0) {
        pfs->activeBank = 0;
        ret = func_800C4180(pfs);
        if (ret != 0) {
            return ret;
        }
    }
    ret = func_800C41F0(pfs->queue, pfs->channel, pfs->dirTable + fileNo, (unsigned char *)&dir);
    if (ret != 0) {
        return ret;
    }
    if (dir.start.value < pfs->inodeStart ||
        dir.start.at.bank >= pfs->banks ||
        dir.start.at.page <= 0 ||
        dir.start.at.page >= PAGES_PER_BANK) {
        if (dir.start.value == PAGE_END) {
            return ERROR_INVALID;
        }
        return ERROR_INCONSISTENT;
    }
    if (flag == FLAG_READ && !(dir.status & DIR_STATUS_OCCUPIED)) {
        return ERROR_BAD_DATA;
    }
    bank = 0xFF;
    curBlock = offset / BLOCK_SIZE;
    curPage = dir.start;
    while (curBlock >= BLOCKS_PER_PAGE) {
        ret = func_800BE010(pfs, &bank, &inode, &curPage);
        if (ret != 0) {
            return ret;
        }
        curBlock -= BLOCKS_PER_PAGE;
    }
    sizeInBlocks = sizeInBytes / BLOCK_SIZE;
    buffer = dataBuffer;
    while (sizeInBlocks > 0) {
        if (curBlock == BLOCKS_PER_PAGE) {
            ret = func_800BE010(pfs, &bank, &inode, &curPage);
            if (ret != 0) {
                return ret;
            }
            curBlock = 0;
        }
        if (pfs->activeBank != curPage.at.bank) {
            pfs->activeBank = curPage.at.bank;
            ret = func_800C4180(pfs);
            if (ret != 0) {
                return ret;
            }
        }
        blockNo = curPage.at.page * BLOCKS_PER_PAGE + curBlock;
        if (flag == FLAG_READ) {
            ret = func_800C41F0(pfs->queue, pfs->channel, blockNo, buffer);
        } else {
            ret = func_800C4580(pfs->queue, pfs->channel, blockNo, buffer, 0);
        }
        if (ret != 0) {
            return ret;
        }
        buffer += BLOCK_SIZE;
        curBlock++;
        sizeInBlocks--;
    }
    if (flag == FLAG_WRITE && !(dir.status & DIR_STATUS_OCCUPIED)) {
        dir.status |= DIR_STATUS_OCCUPIED;
        pfs->activeBank = 0;
        ret = func_800C4180(pfs);
        if (ret != 0) {
            return ret;
        }
        ret = func_800C4580(pfs->queue, pfs->channel, pfs->dirTable + fileNo, (unsigned char *)&dir, 0);
        if (ret != 0) {
            return ret;
        }
    }
    return 0;
}
