#ifndef SOTE_CACHE_OPS_H
#define SOTE_CACHE_OPS_H

/* Primary cache sizes and CACHE operation selectors. */
#define CACHED_BASE_HI  0x8000
#define DCACHE_SIZE     0x2000
#define ICACHE_SIZE     0x4000
#define DLINE           16
#define ILINE           32
#define D_INDEX_WB_INV  0x01
#define D_HIT_WB_INV    0x15
#define D_HIT_INV       0x11
#define D_HIT_WB        0x19
#define I_INDEX_INV     0x00
#define I_HIT_INV       0x10

#endif
