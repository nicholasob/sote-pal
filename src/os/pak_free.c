#include "pak.h"

/* guess: the file name. PAL has padding on both sides of this function. */
/* Counts free pages across all Controller Pak banks and stores the free byte total. */
int pakGetFreeBytes(PakState *pfs, int *bytes)
{
    int result;
    int i;
    Inode inode;
    unsigned char bank;
    int first;
    int freePages = 0;

    if (!(pfs->status & PAK_INITIALIZED)) {
        return ERROR_INVALID;
    }
    if (pakCheckId(pfs) == ERROR_NEW_PACK) {
        return ERROR_NEW_PACK;
    }

    for (bank = 0; bank < pfs->banks; bank++) {
        result = pakAccessInode(pfs, &inode, FLAG_READ, bank);
        if (result != 0) {
            return result;
        }
        first = bank > 0 ? 1 : pfs->firstDataPage;
        for (i = first; i < PAGES_PER_BANK; i++) {
            if (inode.pages[i].value == PAGE_FREE) {
                freePages++;
            }
        }
    }
    *bytes = freePages * BLOCKS_PER_PAGE * BLOCK_SIZE;
    return 0;
}
