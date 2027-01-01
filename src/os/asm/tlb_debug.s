#include "registers.h"

#define TLB_GLOBAL   1
#define TLB_VALID    2
#define TLB_DIRTY    4
#define TLB_UNCACHED 0x10

/* Map the debug I/O page at 0xC0000000 in the final TLB slot.
 * Both halves are global. Only the even page is valid. */
.text
.set noreorder
.globl tlbMapDebugPage
.ent tlbMapDebugPage
tlbMapDebugPage:
    mfc0    t0, C0_ENTRYHI
    addiu   t1, zero, 31
    mtc0    t1, C0_INDEX
    mtc0    zero, C0_PAGEMASK
    addiu   t2, zero, TLB_UNCACHED + TLB_DIRTY + TLB_VALID + TLB_GLOBAL
    lui     t1, 0xC000
    mtc0    t1, C0_ENTRYHI
    lui     t1, 0x8000
    srl     t3, t1, 6
    or      t3, t3, t2
    mtc0    t3, C0_ENTRYLO0
    addiu   t1, zero, TLB_GLOBAL
    mtc0    t1, C0_ENTRYLO1
    nop
    tlbwi
    nop
    nop
    nop
    nop
    mtc0    t0, C0_ENTRYHI
    jr      ra
     nop
.end tlbMapDebugPage
