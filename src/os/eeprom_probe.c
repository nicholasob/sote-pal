/* guess: file name. PAL has padding on both sides of this function. */
#include "controller.h"

int func_800C0F20(OSMesgQueue *queue)
{
    int result = 0;
    ControllerStatus status;

    func_800CA860();
    result = func_800CA5EC(queue, &status);
    if (result == 0 && (status.type & TYPE_EEPROM)) {
        result = 1;
    } else {
        result = 0;
    }
    func_800CA8A4();
    return result;
}
