#include "registers.h"
#include "cache_ops.h"

/* Invalidate a DMA target. Partial lines also carry bytes outside
 * the target, so write those lines back first. */
.text
.set noreorder
.set noat
.globl cacheInvalidateData
.ent cacheInvalidateData
cacheInvalidateData:
    blez    a1, done
     nop
    addiu   t3, zero, DCACHE_SIZE
    sltu    at, a1, t3
    beqz    at, entire_cache
     nop

    /* Reject a range whose end wraps through address zero. */
    or      t0, a0, zero
    addu    t1, a0, a1
    sltu    at, t0, t1
    beqz    at, done
     nop

    /* First partial line. t1 becomes the last possible full-line start. */
    andi    t2, t0, DLINE-1
    beqz    t2, check_end
     addiu  t1, t1, -DLINE
    subu    t0, t0, t2
    cache   D_HIT_WB_INV, 0(t0)
    sltu    at, t0, t1
    beqz    at, done
     nop
    addiu   t0, t0, DLINE

check_end:
    andi    t2, t1, DLINE-1
    beqz    t2, full_line
     nop
    subu    t1, t1, t2
    cache   D_HIT_WB_INV, DLINE(t1)
    sltu    at, t1, t0
    bnez    at, done
     nop

full_line:
    cache   D_HIT_INV, 0(t0)
    sltu    at, t0, t1
    bnez    at, full_line
     addiu  t0, t0, DLINE
done:
    jr      ra
     nop

entire_cache:
    lui     t0, CACHED_BASE_HI
    addu    t1, t0, t3
    addiu   t1, t1, -DLINE
next_index:
    cache   D_INDEX_WB_INV, 0(t0)
    sltu    at, t0, t1
    bnez    at, next_index
     addiu  t0, t0, DLINE
    jr      ra
     nop
.end cacheInvalidateData
