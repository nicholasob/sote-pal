#include "processor.h"
#include "machine.h"

#define ASID_MASK 0xFF
#define PAGE_PAIR 0x2000
#define ENTRY_GLOBAL 1
#define ENTRY_VALID 2
#define ENTRY_DIRTY 4
#define UNCACHED (2 << 3)
#define PFN_MASK 0x3FFFFFC0

/* Search the current address space. The selected half depends on
 * the page size stored in the matching entry. */
unsigned int func_800C5510(void *address)
{
    unsigned int virtualAddress = (unsigned int)address;
    unsigned int saved = cpuRead(C0_ENTRYHI);
    unsigned int physical = ~0U;
    unsigned int size, entry;

    cpuWrite(C0_ENTRYHI, (virtualAddress & ~(PAGE_PAIR - 1)) | (saved & ASID_MASK));
    cpuTlbProbe();
    if (!(cpuRead(C0_INDEX) & 0x80000000)) {
        cpuTlbRead();
        size = (cpuRead(C0_PAGEMASK) + PAGE_PAIR) >> 1;
        entry = cpuRead((virtualAddress & size) ? C0_ENTRYLO1 : C0_ENTRYLO0);
        if (entry & ENTRY_VALID) {
            physical = ((entry & PFN_MASK) << 6) + (virtualAddress & (size - 1));
        }
    }
    cpuWrite(C0_ENTRYHI, saved);
    return physical;
}

/* The exception handler uses the page starting at 0xC0000000 for debug I/O. */
void func_800C9980(void)
{
    unsigned int saved = cpuRead(C0_ENTRYHI);

    cpuWrite(C0_INDEX, 31);
    cpuWrite(C0_PAGEMASK, 0);
    cpuWrite(C0_ENTRYHI, 0xC0000000);
    cpuWrite(C0_ENTRYLO0, (0x80000000U >> 6) | UNCACHED | ENTRY_DIRTY | ENTRY_VALID | ENTRY_GLOBAL);
    cpuWrite(C0_ENTRYLO1, ENTRY_GLOBAL);
    cpuTlbWriteIndexed();
    cpuWrite(C0_ENTRYHI, saved);
}
