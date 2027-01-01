#ifndef SOTE_OS_PAK_BLOCK_H
#define SOTE_OS_PAK_BLOCK_H

#include "pak.h"

/* guess: a block transfer in the PIF command memory. */
typedef struct {
    unsigned char align;
    unsigned char sendSize;
    unsigned char receiveSize;
    unsigned char command;
    unsigned short address;
    unsigned char data[BLOCK_SIZE];
    unsigned char crc;
} BlockFormat;

/* Packet send/receive lengths for 32-byte Controller Pak block transfers. */
#define PAK_READ_SEND_BYTES 3           /* command and 2-byte address+CRC */
#define PAK_WRITE_SEND_BYTES 35         /* 3-byte header and 32 data bytes */
#define PAK_READ_RECV_BYTES 33          /* 32 data bytes and 1 CRC byte */
#define PAK_WRITE_RECV_BYTES 1          /* 1 CRC byte */

/* The retry test includes zero, so a counter starting at two permits three retries. */
#define INITIAL_RETRY_COUNTER 2

#endif
