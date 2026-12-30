#include "audio.h"

/* guess: the file name. func_800BE940 lies between this and func_800BE90C. */

void func_800BE970(ALHeap *hp, unsigned char *base, int len)
{
    int extraAlign = 16 - ((int)base & 15);

    if (extraAlign != 16) {
        hp->base = base + extraAlign;
    } else {
        hp->base = base;
    }
    hp->len = len;
    hp->cur = hp->base;
    hp->count = 0;
}
