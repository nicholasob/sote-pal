#include "controller.h"

/* guess: the controller count setter occupies the interval before initialization. */
int func_800C2090(unsigned char count)
{
    int result = 0;

    func_800CA860();
    if (count > MAX_CONTROLLERS) {
        D_80197C11 = MAX_CONTROLLERS;
    } else {
        D_80197C11 = count;
    }
    D_80197C10 = 0xFE;
    func_800CA8A4();
    return result;
}
