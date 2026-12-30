#ifndef SOTE_OS_EEPROM_H
#define SOTE_OS_EEPROM_H

#include "controller.h"

/* guess: an EEPROM block transfer in the PIF command memory. */
typedef struct {
    unsigned char sendSize;
    unsigned char receiveSize;
    unsigned char command;
    unsigned char block;
    unsigned char data[EEPROM_BLOCK_SIZE];
} EepromFormat;

#define EEPROM_CHANNEL 4

#define STATUS_BUSY 0x80
#define ERROR_NO_DEVICE 8

#endif
