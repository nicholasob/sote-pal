#include "pak.h"

/* guess: this function shares the file with the next two. There is no padding
 * between them, and nothing else calls func_800C2E50. */
int func_800C2BD0(PakState *pfs, unsigned short company, unsigned int game,
                  const unsigned char *name, const unsigned char *extension)
{
    int fileNo;
    int result;
    int i;
    Inode inode;
    DirEntry dir;
    unsigned short sum = 0;
    PageLink next;
    unsigned char bankCount;
    unsigned char bank;
    unsigned char page;

    if (company == 0 || game == 0) {
        return ERROR_INVALID;
    }
    if (!(pfs->status & PAK_INITIALIZED)) {
        return ERROR_INVALID;
    }
    if (func_800C3DCC(pfs) == ERROR_NEW_PACK) {
        return ERROR_NEW_PACK;
    }
    if (pfs->activeBank != 0) {
        pfs->activeBank = 0;
        result = func_800C4180(pfs);
        if (result != 0) {
            return result;
        }
    }

    result = func_800CC4D0(pfs, company, game, name, extension, &fileNo);
    if (result != 0) {
        return result;
    }
    if (fileNo == -1) {
        return ERROR_INVALID;
    }
    result = func_800C41F0(pfs->queue, pfs->channel, pfs->dirTable + fileNo, (unsigned char *)&dir);
    if (result != 0) {
        return result;
    }

    bank = dir.start.at.bank;
    page = dir.start.at.page;
    bankCount = pfs->banks;
    while (bank < bankCount) {
        result = func_800C3EE4(pfs, &inode, FLAG_READ, bank);
        if (result != 0) {
            return result;
        }
        result = func_800C2E50(pfs, &inode, page, &sum, bank, &next, 1);
        if (result != 0) {
            return result;
        }
        result = func_800C3EE4(pfs, &inode, FLAG_WRITE, bank);
        if (result != 0) {
            return result;
        }
        if (next.value == PAGE_END) {
            break;
        }
        bankCount = pfs->banks;
        bank = next.at.bank;
        page = next.at.page;
    }
    if (bank >= pfs->banks) {
        return ERROR_INCONSISTENT;
    }

    dir.gameCode = 0;
    dir.companyCode = 0;
    dir.start.value = 0;
    dir.dataSum = 0;
    for (i = 0; i < PAK_NAME_SIZE; i++) {
        dir.name[i] = 0;
    }
    for (i = 0; i < PAK_EXTENSION_SIZE; i++) {
        dir.extension[i] = 0;
    }
    dir.status = 0;
    return func_800C4580(pfs->queue, pfs->channel, pfs->dirTable + fileNo, (unsigned char *)&dir, 0);
}

int func_800C2E50(PakState *pfs, Inode *inode, unsigned char first, unsigned short *sum,
                  unsigned char bank, PageLink *next, int releaseFirst)
{
    PageLink link;
    PageLink current;
    int firstPage;
    int result;

    link = inode->pages[first];
    /* Bank zero reserves pages for the ID, page tables and directory. */
    if (link.value != PAGE_END) {
        firstPage = link.at.bank > 0 ? 1 : pfs->inodeStart;
    } else {
        firstPage = bank > 0 ? 1 : pfs->inodeStart;
    }
    if (link.at.page < firstPage && link.value != PAGE_END) {
        return ERROR_INCONSISTENT;
    }

    *next = link;
    if (releaseFirst == 1) {
        inode->pages[first].value = PAGE_FREE;
    }
    result = func_800C3054(pfs, first, sum, bank);
    if (result != 0) {
        return result;
    }
    if (link.value == PAGE_END) {
        return 0;
    }

    while (link.value >= pfs->inodeStart) {
        current = link;
        link = inode->pages[link.at.page];
        inode->pages[current.at.page].value = PAGE_FREE;
        result = func_800C3054(pfs, current.at.page, sum, bank);
        if (result != 0) {
            return result;
        }
        if (link.at.bank != bank) {
            break;
        }
    }
    if (link.value >= pfs->inodeStart) {
        inode->pages[link.at.page].value = PAGE_FREE;
    }
    *next = link;
    return 0;
}

int func_800C3054(PakState *pfs, unsigned char page, unsigned short *sum, unsigned char bank)
{
    int i;
    int result;
    unsigned char data[BLOCK_SIZE];

    pfs->activeBank = bank;
    result = func_800C4180(pfs);
    if (result != 0) {
        return result;
    }
    for (i = 0; i < BLOCKS_PER_PAGE; i++) {
        result = func_800C41F0(pfs->queue, pfs->channel, page * BLOCKS_PER_PAGE + i, data);
        if (result != 0) {
            pfs->activeBank = 0;
            func_800C4180(pfs);
            return result;
        }
        *sum = *sum + func_800C35A0(data, BLOCK_SIZE);
    }
    pfs->activeBank = 0;
    return func_800C4180(pfs);
}
