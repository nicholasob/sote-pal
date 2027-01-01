#include "registers.h"
#include "cache_ops.h"

/* Make the source visible to DMA. A range at least as large as the
 * cache uses the indexed writeback and invalidate path. */
.text
.set noreorder
.set noat
.globl cacheWriteBackData
.ent cacheWriteBackData
cacheWriteBackData:
    blez    a1, done
     nop
    addiu   t3, zero, DCACHE_SIZE
    sltu    at, a1, t3
    beqz    at, entire_cache
     nop
    or      t0, a0, zero
    addu    t1, a0, a1
    sltu    at, t0, t1
    beqz    at, done
     nop

    andi    t2, t0, DLINE-1
    addiu   t1, t1, -DLINE
    subu    t0, t0, t2
write_line:
    cache   D_HIT_WB, 0(t0)
    sltu    at, t0, t1
    bnez    at, write_line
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
.end cacheWriteBackData
