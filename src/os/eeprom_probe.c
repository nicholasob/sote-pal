/* guess: file name. PAL has padding on both sides of this function. */
#include "controller.h"

/* Returns 1 if a cartridge EEPROM responds on channel 4, otherwise 0. */
int eepromProbe(OSMesgQueue *queue)
{
    int result = 0;
    ControllerStatus status;

    serialAccessAcquire();
    result = eepromQueryStatus(queue, &status);
    if (result == 0 && (status.type & TYPE_EEPROM)) {
        result = 1;
    } else {
        result = 0;
    }
    serialAccessRelease();
    return result;
}
