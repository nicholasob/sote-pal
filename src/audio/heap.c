#include "audio.h"

/* Allocates a 16-byte aligned block of num*size bytes from the audio heap; file and line are unused. */
void *audioHeapAllocate(unsigned char *file, int line, ALHeap *heap, int num, int size)
{
    int bytes;
    unsigned char *ptr = 0;

    bytes = (num * size + 15) & ~15;
    if (heap->cur + bytes <= heap->base + heap->len) {
        ptr = heap->cur;
        heap->cur += bytes;
    }
    return ptr;
}
