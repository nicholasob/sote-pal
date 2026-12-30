#include "pak.h"

/* Null name and extension arguments skip their respective comparisons. */
int func_800CC4D0(PakState *pfs, unsigned short company, unsigned int game,
                  const unsigned char *name, const unsigned char *extension, int *fileNo)
{
    int result;
    int i;
    DirEntry dir;
    int j;
    int mismatch;

    if (func_800C3DCC(pfs) == ERROR_NEW_PACK) {
        return ERROR_NEW_PACK;
    }
    for (i = 0; i < pfs->dirSize; i++) {
        result = func_800C41F0(pfs->queue, pfs->channel, pfs->dirTable + i, (unsigned char *)&dir);
        if (result != 0) {
            return result;
        }
        if (dir.companyCode == company && dir.gameCode == game) {
            mismatch = 0;
            if (name != 0) {
                for (j = 0; j < PAK_NAME_SIZE; j++) {
                    if (dir.name[j] != name[j]) {
                        mismatch = 1;
                        break;
                    }
                }
            }
            if (extension != 0 && !mismatch) {
                for (j = 0; j < PAK_EXTENSION_SIZE; j++) {
                    if (dir.extension[j] != extension[j]) {
                        mismatch = 1;
                        break;
                    }
                }
            }
            if (!mismatch) {
                *fileNo = i;
                return result;
            }
        }
    }

    *fileNo = -1;
    return ERROR_INVALID;
}
