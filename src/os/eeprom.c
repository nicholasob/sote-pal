#include "controller.h"
#include "timer.h"

#define EEPROM_DELAY_USEC 12000

extern OSTimer D_80197C18;

int func_800C0CA0(OSMesgQueue *queue, unsigned char block, unsigned char *buffer, int length)
{
    int result = 0;

    if (block > EEPROM_BLOCK_COUNT) {
        return -1;
    }
    while (length > 0) {
        result = func_800C9F50(queue, block, buffer);
        if (result != 0) {
            return result;
        }
        length -= EEPROM_BLOCK_SIZE;
        block++;
        buffer += EEPROM_BLOCK_SIZE;
        func_800CA250(&D_80197C18, USEC_TO_CYCLES(EEPROM_DELAY_USEC), 0, &D_80197C38, D_80197C50);
        func_800BE6E0(&D_80197C38, 0, 1);
    }
    return result;
}
