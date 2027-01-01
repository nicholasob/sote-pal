#include "memory.h"

/* guess: both routines were written in assembly. See docs/os-models for the
 * access patterns, stack use and differences from the PAL instructions. */

#define WORD_SIZE 4
#define LOW_BITS(address) ((unsigned int)(address) & (WORD_SIZE - 1))

/* Sets memory to zero. Nothing happens if the size is zero or negative. */
void memoryZero(void *memory, int size)
{
    register char *next = memory;
    register char *end;

    if (size >= 3 * WORD_SIZE) {
        /* Up to the next word. The original has a single swl for these bytes. */
        if (LOW_BITS(next) & 1) {
            *next++ = 0;
            size--;
        }
        if (LOW_BITS(next) & 2) {
            *(short *)next = 0;
            next += 2;
            size -= 2;
        }
        /* Clear whole blocks, then words and finally the last bytes. */
        end = next + (size & -32);
        size &= 31;
        while (next != end) {
            register int *words = (int *)next;

            words[0] = 0;
            words[1] = 0;
            words[2] = 0;
            words[3] = 0;
            words[4] = 0;
            words[5] = 0;
            words[6] = 0;
            words[7] = 0;
            next += 8 * WORD_SIZE;
        }
        end = next + (size & -4);
        size &= 3;
        while (next != end) {
            *(int *)next = 0;
            next += WORD_SIZE;
        }
    }
    if (size > 0) {
        end = next + size;
        do {
            *next++ = 0;
        } while (next != end);
    }
}

/*
 * The source and destination may overlap. Return the destination.
 * The size must not be negative. The addresses are compared as signed
 * numbers, as in the original. Each block is read completely before it is
 * written, and the words follow the direction of the copy.
 */
void *memoryCopy(const void *source, void *dest, int size)
{
    register const signed char *from = source;
    register signed char *to = dest;
    register const signed char *end;
    signed char byte;
    short half;
    int w0, w1, w2, w3, w4, w5, w6, w7;

    if (size == 0 || from == to) {
        return dest;
    }
    if ((int)to >= (int)from && (int)to < (int)from + size) {
        /* The start of the destination lies in the source, so begin at the end. */
        from += size;
        to += size;
        /* Matching alignment lets both end pointers reach a word boundary together. */
        if (size >= 4 * WORD_SIZE && LOW_BITS(from) == LOW_BITS(to)) {
            register const int *in;
            register int *out;

            if (LOW_BITS(from) == 1) {
                *--to = *--from;
                size--;
            } else if (LOW_BITS(from) == 2) {
                from -= 2;
                to -= 2;
                size -= 2;
                *(short *)to = *(const short *)from;
            } else if (LOW_BITS(from) == 3) {
                byte = *--from;
                from -= 2;
                half = *(const short *)from;
                *--to = byte;
                to -= 2;
                *(short *)to = half;
                size -= 3;
            }
            in = (const int *)from;
            out = (int *)to;
            /* Read each block before writing it over any overlapping source bytes. */
            while (size >= 8 * WORD_SIZE) {
                w7 = in[-1];
                w6 = in[-2];
                w5 = in[-3];
                w4 = in[-4];
                w3 = in[-5];
                w2 = in[-6];
                w1 = in[-7];
                w0 = in[-8];
                out[-1] = w7;
                out[-2] = w6;
                out[-3] = w5;
                out[-4] = w4;
                out[-5] = w3;
                out[-6] = w2;
                out[-7] = w1;
                out[-8] = w0;
                in -= 8;
                out -= 8;
                size -= 8 * WORD_SIZE;
            }
            if (size >= 4 * WORD_SIZE) {
                w3 = in[-1];
                w2 = in[-2];
                w1 = in[-3];
                w0 = in[-4];
                out[-1] = w3;
                out[-2] = w2;
                out[-3] = w1;
                out[-4] = w0;
                in -= 4;
                out -= 4;
                size -= 4 * WORD_SIZE;
            }
            while (size >= WORD_SIZE) {
                *--out = *--in;
                size -= WORD_SIZE;
            }
            from = (const signed char *)in;
            to = (signed char *)out;
        }
        /* Short copies and mismatched alignments also use this byte loop. */
        end = from - size;
        while (from != end) {
            *--to = *--from;
        }
    } else {
        /* Forward copies can safely start at the low addresses. */
        if (size >= 4 * WORD_SIZE && LOW_BITS(from) == LOW_BITS(to)) {
            register const int *in;
            register int *out;

            if (LOW_BITS(from) == 3) {
                *to++ = *from++;
                size--;
            } else if (LOW_BITS(from) == 2) {
                *(short *)to = *(const short *)from;
                from += 2;
                to += 2;
                size -= 2;
            } else if (LOW_BITS(from) == 1) {
                byte = *from++;
                half = *(const short *)from;
                from += 2;
                *to++ = byte;
                *(short *)to = half;
                to += 2;
                size -= 3;
            }
            in = (const int *)from;
            out = (int *)to;
            /* Copy full blocks first, then any remaining words. */
            while (size >= 8 * WORD_SIZE) {
                w0 = in[0];
                w1 = in[1];
                w2 = in[2];
                w3 = in[3];
                w4 = in[4];
                w5 = in[5];
                w6 = in[6];
                w7 = in[7];
                out[0] = w0;
                out[1] = w1;
                out[2] = w2;
                out[3] = w3;
                out[4] = w4;
                out[5] = w5;
                out[6] = w6;
                out[7] = w7;
                in += 8;
                out += 8;
                size -= 8 * WORD_SIZE;
            }
            if (size >= 4 * WORD_SIZE) {
                w0 = in[0];
                w1 = in[1];
                w2 = in[2];
                w3 = in[3];
                out[0] = w0;
                out[1] = w1;
                out[2] = w2;
                out[3] = w3;
                in += 4;
                out += 4;
                size -= 4 * WORD_SIZE;
            }
            while (size >= WORD_SIZE) {
                *out++ = *in++;
                size -= WORD_SIZE;
            }
            from = (const signed char *)in;
            to = (signed char *)out;
        }
        end = from + size;
        while (from != end) {
            *to++ = *from++;
        }
    }
    return dest;
}
