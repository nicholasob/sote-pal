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

#define RETRIES 2

#endif
