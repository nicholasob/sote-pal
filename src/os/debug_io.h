#ifndef OS_DEBUG_IO_H
#define OS_DEBUG_IO_H

#include "thread.h"

#define RDB_BASE_REG (*(volatile unsigned int *)0xC0000000)
#define RDB_WRITE_INTR_REG (*(volatile unsigned int *)0xC000000C)
#define DEBUG_WRITE_PENDING 0x2000

/* Value of RdbPacket.type used for target-to-host replies. */
#define DEBUG_PACKET_REPLY 2

/* Values of gDebugReceiveState. */
#define DEBUG_STATE_IDLE 0
#define DEBUG_STATE_READ_MEM 1

/* Host command opcodes received in RdbPacket.buf[0]. */
#define DEBUG_CMD_READ_MEM 1
#define DEBUG_CMD_READ_REGS 2

#define DEBUG_PACKET_MAX_BYTES 3        /* maximum payload bytes per 4-byte RDB packet */
#define DEBUG_READ_MEM_CMD_LEN 9        /* 1 command byte + 4-byte address + 4-byte length */
#define DEBUG_REGISTER_DUMP_SIZE 0x190  /* bytes from OSThread.at through fpRegs */

/* guess: 4-byte RDB packet layout inferred from bitfield masks in debugReplyChunk and debugSendPacket. */
typedef struct {
    unsigned char type : 2;
    unsigned char pad : 4;
    unsigned char length : 2;
    unsigned char buf[3];
} RdbPacket;

extern unsigned int gDebugPortFree;     /* nonzero when the debug port is ready for another write */
extern OSThread gDebugContext;         /* scratch record used on entry to the exception handler */
extern int gDebugPostWriteEvent;

int atomicTryDecrement(unsigned int *count);
void debugSendPacket(unsigned int type, int len, unsigned char *buf);
void debugReceivePacket(unsigned int packet);

#endif
