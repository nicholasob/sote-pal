#include "audio.h"

void *func_800BE820(unsigned char *file, int line, ALHeap *hp, int num, int size)
{
    int bytes;
    unsigned char *ptr = 0;

    bytes = (num * size + 15) & ~15;
    if (hp->cur + bytes <= hp->base + hp->len) {
        ptr = hp->cur;
        hp->cur += bytes;
    }
    return ptr;
}
