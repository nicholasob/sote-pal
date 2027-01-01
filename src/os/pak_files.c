#include "pak.h"

/* guess: the file begins here. PAL has no padding in front of this function. */
/* Counts the files on the Controller Pak. Their number goes into used, the number of slots into capacity. */
int pakCountFiles(PakState *pfs, int *capacity, int *used)
{
    int result;
    int i;
    DirEntry dir;
    int count = 0;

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

    for (i = 0; i < pfs->dirSize; i++) {
        result = pakReadBlock(pfs->queue, pfs->channel, pfs->dirTable + i, (unsigned char *)&dir);
        if (result != 0) {
            return result;
        }
        if (dir.companyCode != 0 && dir.gameCode != 0) {
            count++;
        }
    }
    *used = count;
    *capacity = pfs->dirSize;
    return 0;
}
