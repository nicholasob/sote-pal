#include "registers.h"
#include "cache_ops.h"

/* Write back and invalidate each data line once, regardless of tag. */
.text
.set noreorder
.set noat
.globl func_800BF320
.ent func_800BF320
func_800BF320:
    lui     t0, CACHED_BASE_HI
    addiu   t2, zero, DCACHE_SIZE
    addu    t1, t0, t2
    addiu   t1, t1, -DLINE
next_index:
    cache   D_INDEX_WB_INV, 0(t0)
    sltu    at, t0, t1
    bnez    at, next_index
     addiu  t0, t0, DLINE
    jr      ra
     nop
.end func_800BF320
