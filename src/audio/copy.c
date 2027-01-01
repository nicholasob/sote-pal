#include "audio.h"

/* Copies len bytes from src to dest, taking source before destination. */
void audioCopyBytes(void *src, void *dest, int len)
{
    int i;
    unsigned char *from = (unsigned char *)src;
    unsigned char *to = (unsigned char *)dest;

    for (i = 0; i < len; i++) {
        *to++ = *from++;
    }
}
