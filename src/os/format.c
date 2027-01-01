#include "libc/print.h"
#include "libc/routines.h"

void *formatWrite(void *dst, const char *src, unsigned int count);

/* Formats text into dst using printf-style specifiers and null-terminates it. */
int formatText(char *dst, const char *fmt, ...)
{
    int written;
    va_list args;

    args = (va_list)&fmt + sizeof(fmt);
    written = printFormat(formatWrite, dst, fmt, args);
    if (written >= 0) {
        dst[written] = '\0';
    }
    return written;
}

/* Appends formatted bytes to a string buffer and returns the next position. */
void *formatWrite(void *dst, const char *src, unsigned int count)
{
    return (char *)bytesCopy(dst, src, count) + count;
}
