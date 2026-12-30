#include "boot.h"

/* Workspace pointers set up by the decoder before it reads any symbols. */
#define SYMBOLS 314
#define NODES (2 * SYMBOLS - 1)
#define ROOT (NODES - 1)

/* guess: PAL has unused zero words at 80001BD0, 80001BDC and 80001BE0. Their types
 * and this start of the section are unknown. The last two may also be a word and a
 * byte like the bit reader's pair. */
unsigned int D_80001BD0 = 0;        /* guess: unused */
unsigned int D_80001BD4 = 0;
unsigned char D_80001BD8 = 0;
unsigned int D_80001BDC = 0;        /* guess: unused */
unsigned int D_80001BE0 = 0;        /* guess: unused */
unsigned char *D_80001BE4 = 0;
unsigned char *D_80001BE8 = 0;
unsigned char *D_80001BEC = 0;
unsigned char *D_80001BF0 = 0;
unsigned char *D_80001BF4 = 0;
unsigned int *D_80001BF8 = 0;
int *D_80001BFC = 0;
int *D_80001C00 = 0;

#define bitBuffer D_80001BD4
#define bitsLeft D_80001BD8
#define frequency D_80001BF8
#define parent D_80001BFC
#define child D_80001C00

void initHuffman(void)
{
    int i, node;

    for (i = 0; i < SYMBOLS; i++) {
        frequency[i] = 1;
        child[i] = i + NODES;
        parent[i + NODES] = i;
    }
    i = 0;
    for (node = SYMBOLS; node < NODES; node++) {
        frequency[node] = frequency[i] + frequency[i + 1];
        child[node] = i;
        parent[i] = parent[i + 1] = node;
        i += 2;
    }
    frequency[NODES] = 0xffff;
    parent[ROOT] = 0;
    bitsLeft = 0;
    bitBuffer = 0;
}

/* Halve leaf counts, then insert each parent in ascending weight order. */
void rebuildHuffman(void)
{
    int i, j, k;
    unsigned int weight;
    unsigned int *f, *fEnd;
    int *p, *pEnd;

    j = 0;
    for (i = 0; i < NODES; i++) {
        if (child[i] >= NODES) {
            frequency[j] = (frequency[i] + 1) / 2;
            child[j] = child[i];
            j++;
        }
    }
    for (i = 0, j = SYMBOLS; j < NODES; i += 2, j++) {
        weight = frequency[j] = frequency[i] + frequency[i + 1];
        for (k = j - 1; weight < frequency[k]; k--) {
        }
        k++;
        for (f = frequency + j, fEnd = frequency + k; f > fEnd; f--) {
            *f = f[-1];
        }
        frequency[k] = weight;
        p = child + j;
        pEnd = child + k;
        for (; p > pEnd; p--) {
            *p = p[-1];
        }
        child[k] = i;
    }
    for (i = 0; i < NODES; i++) {
        k = child[i];
        if (k >= NODES) {
            parent[k] = i;
        } else {
            parent[k] = parent[k + 1] = i;
        }
    }
}

/* Promote the symbol and its ancestors, swapping subtrees when counts cross. */
void updateHuffman(int symbol)
{
    int i, j, other;
    unsigned int weight;
    unsigned int *next;

    if (frequency[ROOT] == 0x8000) {
        rebuildHuffman();
    }
    symbol = parent[symbol + NODES];
    do {
        weight = ++frequency[symbol];
        other = symbol + 1;
        if (weight > frequency[other]) {
            next = frequency + other + 1;
            while (weight > *next++) {
            }
            other = next - frequency - 2;
            frequency[symbol] = next[-2];
            next[-2] = weight;
            i = child[symbol];
            parent[i] = other;
            if (i < NODES) {
                parent[i + 1] = other;
            }
            j = child[other];
            child[other] = i;
            parent[j] = symbol;
            if (j < NODES) {
                parent[j + 1] = symbol;
            }
            child[symbol] = j;
            symbol = other;
        }
        symbol = parent[symbol];
    } while (symbol);
}

extern unsigned char *D_80001BC8;
extern unsigned char *D_80001BCC;

/*
 * The first eight bits identify a prefix of length 3 through 8.
 * A prefix of n bits covers 2^(8-n) consecutive lookups. Each gives
 * the high six bits of the distance and the length of the prefix.
 */
#define ONCE(x) (x)
#define RUN2(x) ONCE(x), ONCE(x)
#define RUN4(x) RUN2(x), RUN2(x)
#define RUN8(x) RUN4(x), RUN4(x)
#define RUN16(x) RUN8(x), RUN8(x)
#define RUN32(x) RUN16(x), RUN16(x)

#define FOUR(field, run, start, n) \
    run(field(start, n)), run(field(start+1, n)), run(field(start+2, n)), run(field(start+3, n))
#define EIGHT(field, run, start, n) \
    FOUR(field, run, start, n), FOUR(field, run, start+4, n)
#define PREFIXES(field) \
    RUN32(field(0, 3)), \
    RUN16(field(1, 4)), RUN16(field(2, 4)), RUN16(field(3, 4)), \
    EIGHT(field, RUN8, 4, 5), \
    EIGHT(field, RUN4, 12, 6), FOUR(field, RUN4, 20, 6), \
    EIGHT(field, RUN2, 24, 7), EIGHT(field, RUN2, 32, 7), EIGHT(field, RUN2, 40, 7), \
    EIGHT(field, ONCE, 48, 8), EIGHT(field, ONCE, 56, 8)
#define HIGH(index, n) index
#define BITS(index, n) n

unsigned char D_80001C04[256] = { PREFIXES(HIGH) };
unsigned char D_80001D04[256] = { PREFIXES(BITS) };

#define input D_80001BCC
#define output D_80001BC8
#define distanceHigh D_80001C04
#define distanceBits D_80001D04

#define FILL_BITS(bits) { \
    if (bitsLeft <= 8) { \
        unsigned int octet = *input++; \
        (bits) |= octet << (8 - bitsLeft); \
        bitsLeft += 8; \
    } \
}

/* Save the current bits for extraction and consume n bits from the stream. */
#define READ_BITS(bits, n) { \
    (bits) = bitBuffer; \
    FILL_BITS(bits); \
    bitBuffer = (bits) << (n); \
    bitsLeft -= (n); \
}

/* The first byte selects the upper six bits and the number of extra bits. */
#define READ_DISTANCE(result) { \
    unsigned int index, high, extra, buffer, nextBuffer; \
    READ_BITS(buffer, 8); \
    index = (buffer >> 8) & 0xFF; \
    high = distanceHigh[index] << 6; \
    extra = distanceBits[index] - 2; \
    READ_BITS(nextBuffer, extra); \
    (result) = high | (((index << extra) | \
        ((nextBuffer >> (16 - extra)) & ((1 << extra) - 1))) & 63); \
}

unsigned char *decodeMain(unsigned char *src, unsigned char *dest)
{
    int size;
    unsigned char *out, *end;
    unsigned int distance;
    int i, length, offset, node;

    /* Eight working buffers precede the compressed input. */
    D_80001BE4 = src - 0x142B4;
    D_80001BE8 = src - 0x13278;
    D_80001BEC = src - 0xF270;
    D_80001BF0 = src - 0x7268;
    D_80001BF4 = src - 0x3260;
    frequency = (unsigned int *)(src - 0x225C);
    parent = (int *)(src - 0x1888);
    child = (int *)(src - 0x9D4);
    input = src;
    output = dest;
    size = *(int *)src;
    input += sizeof(int);
    if (size == 0) {
        return dest;
    }

    initHuffman();
    out = output;
    end = out + size;
    while (out < end) {
        node = child[ROOT];
        while ((unsigned int)node < NODES) {
            FILL_BITS(bitBuffer);
            node += (bitBuffer >> 15) & 1;
            bitBuffer <<= 1;
            bitsLeft--;
            node = child[node];
        }
        node -= NODES;
        updateHuffman(node);
        if (node < 256) {
            *out++ = node;
        } else {
            READ_DISTANCE(distance);
            offset = (LZ_WINDOW - 60 - 1 - distance) & (LZ_WINDOW - 1);
            length = node - 253;
            for (i = 0; i < length; i++) {
                *out = *(out + offset - (LZ_WINDOW - 60));
                out++;
            }
        }
    }
    return out;
}

extern unsigned char D_80001E40[];
extern void func_80019120(void);

void loadMain(void)
{
    int *src, *dest;
    int bytes, address, start, i;

    bootHook();
    start = D_80001270.start;
    address = (D_80001270.start - 0xC00) | 0x80000000;
    bytes = D_80001270.end - start;
    src = (int *)address;
    dest = (int *)0x80300000;
    for (i = 0; i < bytes / 4; i++) {
        *dest = *src;
        src++;
        dest++;
    }

    if (D_80001270.compressed) {
        dest = (int *)decodeMain((unsigned char *)0x80300000, D_80001E40);
        for (i = 0; i < 0x100000; i++) {
            *dest++ = 0;
        }
    } else {
        src = (int *)0x80300000;
        dest = (int *)D_80001E40;
        for (i = 0; i < bytes / 4; i++) {
            *dest = *src;
            src++;
            dest++;
        }
        for (i = 0; i < 0x100000; i++) {
            *dest++ = 0;
        }
    }
    func_80019120();
}
