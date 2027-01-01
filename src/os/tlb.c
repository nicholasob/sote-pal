#include "machine.h"
#include "processor.h"

#define ASID_MASK 0xFF
#define PAGE_PAIR 0x2000
#define ENTRY_GLOBAL 1
#define ENTRY_VALID 2
#define ENTRY_DIRTY 4
#define UNCACHED (2 << 3)
#define PFN_MASK 0x3FFFFFC0
#define PFN_SHIFT 6
#define INDEX_PROBE_FAILED 0x80000000   /* bit 31 of C0_INDEX: TLB probe missed */
#define DEBUG_TLB_SLOT 31               /* last of the 32 TLB slots */
#define DEBUG_VIRTUAL_BASE 0xC0000000
#define DEBUG_PHYSICAL_BASE 0x80000000U

/* Search the current address space. The selected half depends on
 * the page size stored in the matching entry. */
unsigned int tlbTranslate(void *address)
{
    unsigned int virtualAddress = (unsigned int)address;
    unsigned int saved = cpuRead(C0_ENTRYHI);
    unsigned int physical = ~0U;
    unsigned int size, entry;

    cpuWrite(C0_ENTRYHI, (virtualAddress & ~(PAGE_PAIR - 1)) | (saved & ASID_MASK));
    cpuTlbProbe();
    if (!(cpuRead(C0_INDEX) & INDEX_PROBE_FAILED)) {
        cpuTlbRead();
        size = (cpuRead(C0_PAGEMASK) + PAGE_PAIR) >> 1;
        entry = cpuRead((virtualAddress & size) ? C0_ENTRYLO1 : C0_ENTRYLO0);
        if (entry & ENTRY_VALID) {
            physical = ((entry & PFN_MASK) << PFN_SHIFT) + (virtualAddress & (size - 1));
        }
    }
    cpuWrite(C0_ENTRYHI, saved);
    return physical;
}

/* The exception handler uses the page starting at 0xC0000000 for debug I/O. */
void tlbMapDebugPage(void)
{
    unsigned int saved = cpuRead(C0_ENTRYHI);

    cpuWrite(C0_INDEX, DEBUG_TLB_SLOT);
    cpuWrite(C0_PAGEMASK, 0);
    cpuWrite(C0_ENTRYHI, DEBUG_VIRTUAL_BASE);
    cpuWrite(C0_ENTRYLO0, (DEBUG_PHYSICAL_BASE >> PFN_SHIFT) | UNCACHED | ENTRY_DIRTY | ENTRY_VALID | ENTRY_GLOBAL);
    cpuWrite(C0_ENTRYLO1, ENTRY_GLOBAL);
    cpuTlbWriteIndexed();
    cpuWrite(C0_ENTRYHI, saved);
}
