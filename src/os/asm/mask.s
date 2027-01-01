#include "registers.h"

#define CPU_MASK 0xFF01
#define RCP_MASK_HIGH 0x003F
#define MI_BASE_HIGH 0xA430
#define MI_INTR_MASK 0x0C

/* Return the old CPU and RCP masks, with the six RCP flags in bits 16..21. */
.text
.set noreorder
.set noat
.globl interruptsSetMask
.ent interruptsSetMask
interruptsSetMask:
    mfc0    t1, C0_STATUS
    andi    v0, t1, CPU_MASK
    lui     t2, MI_BASE_HIGH
    lw      t2, MI_INTR_MASK(t2)
    sll     t2, t2, 16
    or      v0, v0, t2

    /* The table contains one 16-bit set/clear command for each mask. */
    lui     at, RCP_MASK_HIGH
    and     t0, a0, at
    srl     t0, t0, 15
    lui     t2, %hi(gInterruptMaskCommands)
    addu    t2, t2, t0
    lhu     t2, %lo(gInterruptMaskCommands)(t2)
    lui     at, MI_BASE_HIGH
    sw      t2, MI_INTR_MASK(at)

    /* Only the line bits are cleared before merging the new IE bit. */
    andi    t0, a0, CPU_MASK
    lui     at, 0xFFFF
    ori     at, at, 0x00FF
    and     t1, t1, at
    or      t1, t1, t0
    mtc0    t1, C0_STATUS
    nop
    nop
    jr      ra
     nop
.end interruptsSetMask
