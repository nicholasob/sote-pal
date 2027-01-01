/* guess: file name. PAL has padding between this function and the one that reads, in eeprom_read.c. */
#include "eeprom.h"

/* Writes to the EEPROM from this block on, always whole blocks of 8 bytes, and waits 12 ms after each. */
int eepromWrite(OSMesgQueue *queue, unsigned char block, unsigned char *buffer, int length)
{
    int result = 0;

    if (block > EEPROM_BLOCK_COUNT) {
        return -1;
    }
    while (length > 0) {
        result = eepromWriteBlock(queue, block, buffer);
        if (result != 0) {
            return result;
        }
        length -= EEPROM_BLOCK_SIZE;
        block++;
        buffer += EEPROM_BLOCK_SIZE;
        timerStart(&gSerialDelayTimer, USEC_TO_CYCLES(EEPROM_DELAY_USEC), 0, &gSerialDelayQueue, gSerialDelayMessages);
        messageReceive(&gSerialDelayQueue, 0, QUEUE_WAIT);
    }
    return result;
}
