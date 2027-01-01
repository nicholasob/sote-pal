#include "boot.h"
#include "main_init.h"

/* The loader: copies the main program, which the console has loaded behind it, out of the way, unpacks it, clears the
 * memory behind it and starts it. */

/* Adaptive Huffman tree dimensions (256 literals + 58 match lengths 3..60) and weight limits. */
#define SYMBOLS 314
#define NODES (2 * SYMBOLS - 1)
#define ROOT (NODES - 1)
#define HUFFMAN_MAX_WEIGHT 0x8000
#define HUFFMAN_SENTINEL 0xFFFF
#define LITERAL_COUNT 256
#define MAX_MATCH_LENGTH 60
#define MIN_MATCH_LENGTH 3

/* Temporary staging address for the main program copy and words zeroed past its end (4 MiB). */
#define MAIN_STAGE_ADDR 0x80300000
#define POST_LOAD_CLEAR_WORDS 0x100000

/* guess: PAL has unused zero words at 80001BD0, 80001BDC and 80001BE0. Their types
 * and this start of the section are unknown. The last two may also be a word and a
 * byte like the bit reader's pair. */
unsigned int D_80001BD0 = 0;        /* guess: unused */
unsigned int gDecodeBitBuffer = 0;  /* buffered bits for the Huffman decoder */
unsigned char gDecodeBitsLeft = 0;  /* number of unread bits remaining in the decoder bit buffer */
unsigned int D_80001BDC = 0;        /* guess: unused */
unsigned int D_80001BE0 = 0;        /* guess: unused */
/* Five workspace pointers initialized in decodeHuffmanLzss to scratch offsets before src; unread in PAL. */
unsigned char *D_80001BE4 = 0;
unsigned char *D_80001BE8 = 0;
unsigned char *D_80001BEC = 0;
unsigned char *D_80001BF0 = 0;
unsigned char *D_80001BF4 = 0;
unsigned int *gHuffmanFrequencies = 0;  /* node weight table for the adaptive Huffman tree */
int *gHuffmanParents = 0;               /* parent node indices for the adaptive Huffman tree */
int *gHuffmanChildren = 0;              /* child node indices for the adaptive Huffman tree */

/* Initializes the adaptive Huffman tree with unit leaf weights and clears the bit buffer. */
void initHuffman(void)
{
    int i, node;

    for (i = 0; i < SYMBOLS; i++) {
        gHuffmanFrequencies[i] = 1;
        gHuffmanChildren[i] = i + NODES;
        gHuffmanParents[i + NODES] = i;
    }
    i = 0;
    for (node = SYMBOLS; node < NODES; node++) {
        gHuffmanFrequencies[node] = gHuffmanFrequencies[i] + gHuffmanFrequencies[i + 1];
        gHuffmanChildren[node] = i;
        gHuffmanParents[i] = gHuffmanParents[i + 1] = node;
        i += 2;
    }
    gHuffmanFrequencies[NODES] = HUFFMAN_SENTINEL;
    gHuffmanParents[ROOT] = 0;
    gDecodeBitsLeft = 0;
    gDecodeBitBuffer = 0;
}

/* Halve leaf counts, rounding up, then insert each parent in ascending weight order. */
void rebuildHuffman(void)
{
    int i, j, k;
    unsigned int weight;
    unsigned int *f, *fEnd;
    int *p, *pEnd;

    j = 0;
    for (i = 0; i < NODES; i++) {
        if (gHuffmanChildren[i] >= NODES) {
            gHuffmanFrequencies[j] = (gHuffmanFrequencies[i] + 1) / 2;
            gHuffmanChildren[j] = gHuffmanChildren[i];
            j++;
        }
    }
    for (i = 0, j = SYMBOLS; j < NODES; i += 2, j++) {
        weight = gHuffmanFrequencies[j] = gHuffmanFrequencies[i] + gHuffmanFrequencies[i + 1];
        for (k = j - 1; weight < gHuffmanFrequencies[k]; k--) {
        }
        k++;
        for (f = gHuffmanFrequencies + j, fEnd = gHuffmanFrequencies + k; f > fEnd; f--) {
            *f = f[-1];
        }
        gHuffmanFrequencies[k] = weight;
        p = gHuffmanChildren + j;
        pEnd = gHuffmanChildren + k;
        for (; p > pEnd; p--) {
            *p = p[-1];
        }
        gHuffmanChildren[k] = i;
    }
    for (i = 0; i < NODES; i++) {
        k = gHuffmanChildren[i];
        if (k >= NODES) {
            gHuffmanParents[k] = i;
        } else {
            gHuffmanParents[k] = gHuffmanParents[k + 1] = i;
        }
    }
}

/* Promote the symbol and its ancestors, swapping subtrees when counts cross. */
void updateHuffman(int symbol)
{
    int i, j, other;
    unsigned int weight;
    unsigned int *next;

    if (gHuffmanFrequencies[ROOT] == HUFFMAN_MAX_WEIGHT) {
        rebuildHuffman();
    }
    symbol = gHuffmanParents[symbol + NODES];
    do {
        weight = ++gHuffmanFrequencies[symbol];
        other = symbol + 1;
        if (weight > gHuffmanFrequencies[other]) {
            next = gHuffmanFrequencies + other + 1;
            while (weight > *next++) {
            }
            other = next - gHuffmanFrequencies - 2;
            gHuffmanFrequencies[symbol] = next[-2];
            next[-2] = weight;
            i = gHuffmanChildren[symbol];
            gHuffmanParents[i] = other;
            if (i < NODES) {
                gHuffmanParents[i + 1] = other;
            }
            j = gHuffmanChildren[other];
            gHuffmanChildren[other] = i;
            gHuffmanParents[j] = symbol;
            if (j < NODES) {
                gHuffmanParents[j + 1] = symbol;
            }
            gHuffmanChildren[symbol] = j;
            symbol = other;
        }
        symbol = gHuffmanParents[symbol];
    } while (symbol);
}

extern unsigned char *gDecodeOutput;
extern unsigned char *gDecodeInput;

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

/* maps an 8-bit prefix to the upper six bits of a match distance */
unsigned char gDecodeDistanceHigh[256] = { PREFIXES(HIGH) };
/* maps an 8-bit prefix to its bit length for distance decoding */
unsigned char gDecodeDistanceBits[256] = { PREFIXES(BITS) };

#define FILL_BITS(bits) { \
    if (gDecodeBitsLeft <= 8) { \
        unsigned int octet = *gDecodeInput++; \
        (bits) |= octet << (8 - gDecodeBitsLeft); \
        gDecodeBitsLeft += 8; \
    } \
}

/* Save the current bits for extraction and consume n bits from the stream. */
#define READ_BITS(bits, n) { \
    (bits) = gDecodeBitBuffer; \
    FILL_BITS(bits); \
    gDecodeBitBuffer = (bits) << (n); \
    gDecodeBitsLeft -= (n); \
}

/* The first byte selects the upper six bits and the number of extra bits. */
#define READ_DISTANCE(result) { \
    unsigned int index, high, extra, buffer, nextBuffer; \
    READ_BITS(buffer, 8); \
    index = (buffer >> 8) & 0xFF; \
    high = gDecodeDistanceHigh[index] << 6; \
    extra = gDecodeDistanceBits[index] - 2; \
    READ_BITS(nextBuffer, extra); \
    (result) = high | (((index << extra) | \
        ((nextBuffer >> (16 - extra)) & ((1 << extra) - 1))) & 63); \
}

/* Decompresses the adaptive-Huffman LZSS stream at src into dest using tables placed before src. */
unsigned char *decodeHuffmanLzss(unsigned char *src, unsigned char *dest)
{
    int size;
    unsigned char *out, *end;
    unsigned int distance;
    int i, length, offset, node;

    /* All eight pointers lie before the input. Only the last three tables are used here. */
    D_80001BE4 = src - 0x142B4;
    D_80001BE8 = src - 0x13278;
    D_80001BEC = src - 0xF270;
    D_80001BF0 = src - 0x7268;
    D_80001BF4 = src - 0x3260;
    gHuffmanFrequencies = (unsigned int *)(src - 0x225C);
    gHuffmanParents = (int *)(src - 0x1888);
    gHuffmanChildren = (int *)(src - 0x9D4);
    gDecodeInput = src;
    gDecodeOutput = dest;
    size = *(int *)src;
    gDecodeInput += sizeof(int);
    if (size == 0) {
        return dest;
    }

    initHuffman();
    out = gDecodeOutput;
    end = out + size;
    while (out < end) {
        node = gHuffmanChildren[ROOT];
        while ((unsigned int)node < NODES) {
            FILL_BITS(gDecodeBitBuffer);
            node += (gDecodeBitBuffer >> 15) & 1;
            gDecodeBitBuffer <<= 1;
            gDecodeBitsLeft--;
            node = gHuffmanChildren[node];
        }
        node -= NODES;
        updateHuffman(node);
        if (node < LITERAL_COUNT) {
            *out++ = node;
        } else {
            READ_DISTANCE(distance);
            /* Codes 4036 through 4095 read from 59 bytes ahead down to the output cursor itself. */
            offset = (LZ_WINDOW - MAX_MATCH_LENGTH - 1 - distance) & (LZ_WINDOW - 1);
            length = node - (LITERAL_COUNT - MIN_MATCH_LENGTH);
            for (i = 0; i < length; i++) {
                *out = *(out + offset - (LZ_WINDOW - MAX_MATCH_LENGTH));
                out++;
            }
        }
    }
    return out;
}

extern unsigned char gMainProgramStart[];

/* Copies the main program image to staging RAM, unpacks it if compressed, clears four MiB behind it, which is more than
 * its BSS, and starts it. */
void loadMain(void)
{
    int *src, *dest;
    int bytes, address, start, i;

    bootHook();
    /* The header gives a place on the cartridge. The console has already copied this part to RAM, where its
     * addresses are 0xC00 lower. */
    start = gBootHeader.start;
    address = (gBootHeader.start - 0xC00) | 0x80000000;
    bytes = gBootHeader.end - start;
    src = (int *)address;
    dest = (int *)MAIN_STAGE_ADDR;
    for (i = 0; i < bytes / 4; i++) {
        *dest = *src;
        src++;
        dest++;
    }

    if (gBootHeader.compressed) {
        dest = (int *)decodeHuffmanLzss((unsigned char *)MAIN_STAGE_ADDR, gMainProgramStart);
        for (i = 0; i < POST_LOAD_CLEAR_WORDS; i++) {
            *dest++ = 0;
        }
    } else {
        src = (int *)MAIN_STAGE_ADDR;
        dest = (int *)gMainProgramStart;
        for (i = 0; i < bytes / 4; i++) {
            *dest = *src;
            src++;
            dest++;
        }
        for (i = 0; i < POST_LOAD_CLEAR_WORDS; i++) {
            *dest++ = 0;
        }
    }
    mainStart();
}
