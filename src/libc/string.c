#include "routines.h"

/* guess: the C library routines memcpy, strlen and strchr. */
void *func_800C9790(void *dest, const void *source, unsigned int size)
{
    char *to = dest;
    const char *from = source;

    while (size > 0) {
        *to++ = *from++;
        size--;
    }
    return dest;
}

unsigned int func_800C97BC(const char *string)
{
    const char *end = string;

    while (*end != 0) {
        end++;
    }
    return end - string;
}

char *func_800C97E4(const char *string, int character)
{
    const char wanted = character;

    while (*string != wanted) {
        if (*string == 0) {
            return 0;
        }
        string++;
    }
    return (char *)string;
}
