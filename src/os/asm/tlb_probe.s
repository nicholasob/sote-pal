#include "registers.h"

#define ASID_MASK 0xFF
#define MIN_PAIR  0x2000
#define VALID     2

/* Translate a0 in the current address space. A failed probe and an
 * invalid half of a matching entry both return -1. */
.text
.set noreorder
.set noat
.globl func_800C5510
.ent func_800C5510
func_800C5510:
    mfc0    t0, C0_ENTRYHI
    andi    t1, t0, ASID_MASK
    addiu   at, zero, -MIN_PAIR
    and     t2, a0, at
    or      t1, t1, t2
    mtc0    t1, C0_ENTRYHI
    nop
    nop
    nop
    tlbp
    nop
    nop
    mfc0    t3, C0_INDEX
    lui     at, 0x8000
    and     t3, t3, at
    bnez    t3, miss
     nop

    /* PageMask describes the pair. One page size selects its odd half. */
    tlbr
    nop
    nop
    nop
    mfc0    t3, C0_PAGEMASK
    addi    t3, t3, MIN_PAIR
    srl     t3, t3, 1
    and     t4, t3, a0
    bnez    t4, odd_page
     addi   t3, t3, -1
    mfc0    v0, C0_ENTRYLO0
    b       check_valid
     nop
odd_page:
    mfc0    v0, C0_ENTRYLO1
check_valid:
    andi    t5, v0, VALID
    beqz    t5, miss
     nop

    /* Position the frame number above the 12 low address bits. */
    lui     at, 0x3FFF
    ori     at, at, 0xFFC0
    and     v0, v0, at
    sll     v0, v0, 6
    and     t5, a0, t3
    add     v0, v0, t5
    b       restore_asid
     nop
miss:
    addiu   v0, zero, -1
restore_asid:
    mtc0    t0, C0_ENTRYHI
    jr      ra
     nop
.end func_800C5510
