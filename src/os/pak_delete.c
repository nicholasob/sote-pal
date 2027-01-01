#include "pak.h"

/* guess: this function shares the file with the next two. There is no padding
 * between them, and nothing else calls pakFreeBankPages. */
/* Deletes a matching file from the Controller Pak, freeing its page chain and directory slot. */
int pakDeleteFile(PakState *pfs, unsigned short company, unsigned int game,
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
    if (pakCheckId(pfs) == ERROR_NEW_PACK) {
        return ERROR_NEW_PACK;
    }
    if (pfs->activeBank != 0) {
        pfs->activeBank = 0;
        result = pakSelectBank(pfs);
        if (result != 0) {
            return result;
        }
    }

    result = pakFindFile(pfs, company, game, name, extension, &fileNo);
    if (result != 0) {
        return result;
    }
    if (fileNo == -1) {
        return ERROR_INVALID;
    }
    result = pakReadBlock(pfs->queue, pfs->channel, pfs->dirTable + fileNo, (unsigned char *)&dir);
    if (result != 0) {
        return result;
    }

    bank = dir.start.at.bank;
    page = dir.start.at.page;
    bankCount = pfs->banks;
    while (bank < bankCount) {
        result = pakAccessInode(pfs, &inode, FLAG_READ, bank);
        if (result != 0) {
            return result;
        }
        result = pakFreeBankPages(pfs, &inode, page, &sum, bank, &next, 1);
        if (result != 0) {
            return result;
        }
        result = pakAccessInode(pfs, &inode, FLAG_WRITE, bank);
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
    return pakWriteBlock(pfs->queue, pfs->channel, pfs->dirTable + fileNo, (unsigned char *)&dir, 0);
}

/* Frees the pages of a file within one bank and adds up their bytes. The link that leads on goes into next. */
int pakFreeBankPages(PakState *pfs, Inode *inode, unsigned char first, unsigned short *sum,
                     unsigned char bank, PageLink *next, int releaseFirst)
{
    PageLink link;
    PageLink current;
    int firstPage;
    int result;

    link = inode->pages[first];
    /* Bank zero reserves pages for the ID, page tables and directory. */
    if (link.value != PAGE_END) {
        firstPage = link.at.bank > 0 ? 1 : pfs->firstDataPage;
    } else {
        firstPage = bank > 0 ? 1 : pfs->firstDataPage;
    }
    if (link.at.page < firstPage && link.value != PAGE_END) {
        return ERROR_INCONSISTENT;
    }

    *next = link;
    if (releaseFirst == 1) {
        inode->pages[first].value = PAGE_FREE;
    }
    result = pakSumPage(pfs, first, sum, bank);
    if (result != 0) {
        return result;
    }
    if (link.value == PAGE_END) {
        return 0;
    }

    while (link.value >= pfs->firstDataPage) {
        current = link;
        link = inode->pages[link.at.page];
        inode->pages[current.at.page].value = PAGE_FREE;
        result = pakSumPage(pfs, current.at.page, sum, bank);
        if (result != 0) {
            return result;
        }
        if (link.at.bank != bank) {
            break;
        }
    }
    if (link.value >= pfs->firstDataPage) {
        inode->pages[link.at.page].value = PAGE_FREE;
    }
    *next = link;
    return 0;
}

/* Reads all 8 blocks of one Pak page in bank and adds their byte sums to sum. */
int pakSumPage(PakState *pfs, unsigned char page, unsigned short *sum, unsigned char bank)
{
    int i;
    int result;
    unsigned char data[BLOCK_SIZE];

    pfs->activeBank = bank;
    result = pakSelectBank(pfs);
    if (result != 0) {
        return result;
    }
    for (i = 0; i < BLOCKS_PER_PAGE; i++) {
        result = pakReadBlock(pfs->queue, pfs->channel, page * BLOCKS_PER_PAGE + i, data);
        if (result != 0) {
            pfs->activeBank = 0;
            pakSelectBank(pfs);
            return result;
        }
        *sum = *sum + pakSumBytes(data, BLOCK_SIZE);
    }
    pfs->activeBank = 0;
    return pakSelectBank(pfs);
}
