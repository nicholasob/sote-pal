#include "pak.h"

/* guess: the file name. PAL has padding on both sides of this function. */
/* Reads a Controller Pak file's directory entry and page chain to fill state. */
int pakGetFileState(PakState *pfs, int fileNo, PakFileState *state)
{
    int result;
    int pages;
    Inode inode;
    DirEntry dir;
    PageLink link;
    int i;
    unsigned char bank;
    unsigned char page;

    if (fileNo >= pfs->dirSize || fileNo < 0) {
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

    result = pakReadBlock(pfs->queue, pfs->channel, pfs->dirTable + fileNo, (unsigned char *)&dir);
    if (result != 0) {
        return result;
    }
    if (dir.companyCode == 0 || dir.gameCode == 0) {
        return ERROR_INVALID;
    }
    if (dir.start.value < pfs->firstDataPage) {
        return ERROR_INCONSISTENT;
    }

    pages = 0;
    bank = dir.start.at.bank;
    page = dir.start.at.page;
    while (bank < pfs->banks) {
        result = pakAccessInode(pfs, &inode, FLAG_READ, bank);
        if (result != 0) {
            return result;
        }
        link = inode.pages[page];
        pages++;
        while (link.value >= pfs->firstDataPage) {
            link = inode.pages[link.at.page];
            pages++;
            if (link.at.bank != bank) {
                bank = link.at.bank;
                page = link.at.page;
                break;
            }
        }
        if (link.value == PAGE_END) {
            break;
        }
    }
    /* If the first bank is out of range, 0x800C2890 branches to the load at
     * 0x800C2974 with link still uninitialized. Preserve that original path. */
    if (link.value != PAGE_END) {
        return ERROR_INCONSISTENT;
    }

    state->fileSize = pages * BLOCKS_PER_PAGE * BLOCK_SIZE;
    state->companyCode = dir.companyCode;
    state->gameCode = dir.gameCode;
    for (i = 0; i < PAK_NAME_SIZE; i++) {
        state->name[i] = dir.name[i];
    }
    for (i = 0; i < PAK_EXTENSION_SIZE; i++) {
        state->extension[i] = dir.extension[i];
    }
    return 0;
}
