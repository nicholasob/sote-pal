#ifndef SOTE_OS_EEPROM_H
#define SOTE_OS_EEPROM_H

#include "controller.h"
#include "timer.h"

/* guess: an EEPROM block transfer in the PIF command memory. */
typedef struct {
    unsigned char sendSize;
    unsigned char receiveSize;
    unsigned char command;
    unsigned char block;
    unsigned char data[EEPROM_BLOCK_SIZE];
} EepromFormat;

#define EEPROM_CHANNEL 4                /* fifth PIF channel, after the four controller ports */
#define EEPROM_DELAY_USEC 12000         /* wait between consecutive EEPROM block transfers */

/* Packet send/receive lengths for cartridge EEPROM transfers. */
#define SAVE_READ_SEND_BYTES 2          /* command and block index */
#define SAVE_WRITE_SEND_BYTES 10        /* command, block index and 8 data bytes */
#define SAVE_WRITE_RECV_BYTES 1

/* Bit 7 of ControllerStatus.status: EEPROM write still in progress. */
#define SAVE_BUSY 0x80
/* Returned when the status query fails or reports a different device type. */
#define ERROR_NO_DEVICE 8

extern OSTimer gSerialDelayTimer;

#endif
