#include "processor.h"
#include "machine.h"

#define CACHE_BASE 0x80000000U
#define DCACHE_SIZE 0x2000
#define ICACHE_SIZE 0x4000
#define DLINE 16
#define ILINE 32

/* Invalidate a DMA target. Preserve dirty bytes outside the target on
 * either partial line by writing those lines back before invalidation. */
void func_800BE520(void *address, int size)
{
    unsigned int line = (unsigned int)address;
    unsigned int last = line + size;

    if (size <= 0) {
        return;
    }
    if (size >= DCACHE_SIZE) {
        func_800BF320();
        return;
    }
    if (line >= last) {
        return;
    }

    last -= DLINE;
    if (line & (DLINE - 1)) {
        line &= ~(DLINE - 1);
        cpuCache(D_WRITEBACK_INVALIDATE, line);
        if (line >= last) {
            return;
        }
        line += DLINE;
    }
    if (last & (DLINE - 1)) {
        last &= ~(DLINE - 1);
        cpuCache(D_WRITEBACK_INVALIDATE, last + DLINE);
        if (last < line) {
            return;
        }
    }
    do {
        cpuCache(D_INVALIDATE, line);
        if (line >= last) {
            break;
        }
        line += DLINE;
    } while (1);
}

/* Write back and invalidate the entire data cache by index. */
void func_800BF320(void)
{
    unsigned int line;

    for (line = CACHE_BASE; line < CACHE_BASE + DCACHE_SIZE; line += DLINE) {
        cpuCache(D_INDEX_WRITEBACK_INVALIDATE, line);
    }
}

/* Write data back before a device reads the range. */
void func_800C2010(void *address, int size)
{
    unsigned int line = (unsigned int)address;
    unsigned int end = line + size;

    if (size <= 0) {
        return;
    }
    if (size >= DCACHE_SIZE) {
        func_800BF320();
    } else if (line < end) {
        line &= ~(DLINE - 1);
        do {
            cpuCache(D_WRITEBACK, line);
            if (line >= end - DLINE) {
                break;
            }
            line += DLINE;
        } while (1);
    }
}

void func_800C9900(void *address, int size)
{
    unsigned int line = (unsigned int)address;
    unsigned int end = line + size;

    if (size <= 0) {
        return;
    }
    if (size >= ICACHE_SIZE) {
        for (line = CACHE_BASE; line < CACHE_BASE + ICACHE_SIZE; line += ILINE) {
            cpuCache(I_INDEX_INVALIDATE, line);
        }
    } else if (line < end) {
        line &= ~(ILINE - 1);
        do {
            cpuCache(I_INVALIDATE, line);
            if (line >= end - ILINE) {
                break;
            }
            line += ILINE;
        } while (1);
    }
}
