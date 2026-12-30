#include "pak.h"

/* guess: the file begins here. PAL has no padding in front of this function. */
int func_800C2640(PakState *pfs, int *capacity, int *used)
{
    int result;
    int i;
    DirEntry dir;
    int count = 0;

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

    for (i = 0; i < pfs->dirSize; i++) {
        result = func_800C41F0(pfs->queue, pfs->channel, pfs->dirTable + i, (unsigned char *)&dir);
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
