#include "audio.h"

/* guess: the file name. messageQueueInit lies between this and audioOpen. */

/* Initializes an audio heap with a 16-byte aligned base pointer and byte length. */
void audioHeapInit(ALHeap *heap, unsigned char *base, int len)
{
    int extraAlign = 16 - ((int)base & 15);

    if (extraAlign != 16) {
        heap->base = base + extraAlign;
    } else {
        heap->base = base;
    }
    heap->len = len;
    heap->cur = heap->base;
    heap->count = 0;
}
