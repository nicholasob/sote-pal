#ifndef OS_DEBUG_IO_H
#define OS_DEBUG_IO_H

#include "thread.h"

#define RDB_BASE_REG (*(volatile unsigned int *)0xC0000000)
#define RDB_WRITE_INTR_REG (*(volatile unsigned int *)0xC000000C)
#define CAUSE_IP6 0x2000

/* guess: 4-byte RDB packet layout inferred from bitfield masks in func_800CC878 and func_800CCC70. */
typedef struct {
    unsigned char type : 2;
    unsigned char pad : 4;
    unsigned char length : 2;
    unsigned char buf[3];
} RdbPacket;

extern unsigned int D_800E9EC4; /* guess: the debug port is free */

int func_800CEC70(unsigned int *count);
void func_800CCC70(unsigned int type, int len, unsigned char *buf);

#endif
