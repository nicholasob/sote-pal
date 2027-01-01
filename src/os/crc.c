#include "pak.h"

/* Checksums of the Controller Pak, worked out bit by bit. That of an address covers its eleven bits and five zeros. */
#define ADDRESS_CRC_STEPS 16
#define ADDRESS_MSB 0x400               /* bit 10 of an 11-bit Controller Pak block address */
#define ADDRESS_CRC_MSB 0x10            /* bit 4 of the 5-bit address CRC shift register */
#define ADDRESS_CRC_MASK 0x1F           /* 5-bit address CRC mask */
#define ADDRESS_POLYNOMIAL 0x15
#define DATA_SIZE 32
#define DATA_CRC_MSB 0x80               /* bit 7 of the 8-bit data CRC shift register */
#define DATA_POLYNOMIAL 0x85

/* Computes the 5-bit CRC for an 11-bit Controller Pak block address. */
unsigned char pakAddressCrc(unsigned short address)
{
    unsigned char crc = 0;
    unsigned char feedback;
    int i;

    for (i = 0; i < ADDRESS_CRC_STEPS; i++) {
        if (crc & ADDRESS_CRC_MSB) {
            feedback = ADDRESS_POLYNOMIAL;
        } else {
            feedback = 0;
        }
        crc <<= 1;
        crc |= (unsigned char)((address & ADDRESS_MSB) ? 1 : 0);
        address <<= 1;
        crc ^= feedback;
    }
    return crc & ADDRESS_CRC_MASK;
}

/* Computes the 8-bit CRC over a 32-byte Controller Pak block. */
unsigned char pakBlockCrc(unsigned char *data)
{
    unsigned char crc = 0;
    unsigned char feedback;
    int i;
    int bit;

    /* One extra round of zero bits flushes the register. */
    for (i = 0; i <= DATA_SIZE; i++) {
        for (bit = 7; bit >= 0; bit--) {
            if (crc & DATA_CRC_MSB) {
                feedback = DATA_POLYNOMIAL;
            } else {
                feedback = 0;
            }
            crc <<= 1;
            if (i == DATA_SIZE) {
                crc |= 0;
            } else {
                crc |= (*data & (1 << bit)) ? 1 : 0;
            }
            crc ^= feedback;
        }
        data++;
    }
    return crc;
}
