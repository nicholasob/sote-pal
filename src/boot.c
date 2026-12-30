#include "boot.h"

void bootHook(void)
{
}

/* The caller provides a writable 4 KiB history window immediately before src. */
unsigned char *decodeLzss(unsigned char *src, unsigned char *out)
{
    unsigned char *window = src - LZ_WINDOW;
    int pos = 1;
    int done = 0;
    short bit;
    unsigned char value, flags;
    int length, offset, i;

    do {
        flags = *src++;
        for (bit = 0; bit < 8; bit++) {
            if (flags & (1 << bit)) {
                value = *src++;
                *out++ = value;
                window[pos++] = value;
                pos &= LZ_WINDOW - 1;
            } else {
                length = *src++;
                offset = *src++;
                offset += (length & 15) << 8;
                length >>= 4;
                if (offset == 0) {
                    done = 1;
                    break;
                }
                length++;
                for (i = 0; i <= length; i++) {
                    value = window[(offset + i) & (LZ_WINDOW - 1)];
                    *out++ = value;
                    window[pos++] = value;
                    pos &= LZ_WINDOW - 1;
                }
            }
        }
    } while (!done);
    return out;
}
