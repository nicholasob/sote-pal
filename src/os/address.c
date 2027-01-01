#include "memory.h"
#include "processor.h"

#define DIRECT_CACHED_START 0x80000000
#define DIRECT_UNCACHED_START 0xA0000000
#define MAPPED_KERNEL_START 0xC0000000
#define PHYSICAL_ADDR_MASK 0x1FFFFFFF

/* Converts a virtual address to its physical address. */
unsigned int addressToPhysical(void *addr)
{
    if ((unsigned int)addr >= DIRECT_CACHED_START && (unsigned int)addr < DIRECT_UNCACHED_START) {
        return (unsigned int)addr & PHYSICAL_ADDR_MASK;
    } else if ((unsigned int)addr >= DIRECT_UNCACHED_START && (unsigned int)addr < MAPPED_KERNEL_START) {
        return (unsigned int)addr & PHYSICAL_ADDR_MASK;
    } else {
        return tlbTranslate(addr);
    }
}
