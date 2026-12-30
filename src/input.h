#ifndef SOTE_INPUT_H
#define SOTE_INPUT_H

#include "os/controller.h"

#define BUTTON_COUNT 16

/* guess: one byte per bit of ControllerPad.buttons, low bit first. */
enum {
    PAD_C_RIGHT, PAD_C_LEFT, PAD_C_DOWN, PAD_C_UP,
    PAD_R, PAD_L, PAD_6, PAD_7,
    PAD_RIGHT, PAD_LEFT, PAD_DOWN, PAD_UP,
    PAD_START, PAD_Z, PAD_B, PAD_A
};

typedef struct InputState {
    short stickX;
    short stickY;
    unsigned char button[BUTTON_COUNT];
    unsigned int mask;
} InputState;

extern int D_800D5BAC;          /* port 0 was absent at startup */
extern int D_80114630;          /* first responding controller, or -1 */
extern unsigned short D_80114634;
extern ControllerStatus D_80114638[MAX_CONTROLLERS];
extern unsigned char D_80114648;
extern ControllerPad D_80114650[MAX_CONTROLLERS];
extern InputState D_80114668[2];
extern OSMesgQueue D_8013E360;

int func_8001C0A4(OSMesgQueue *serial, OSMesgQueue *retrace);
void func_80014550(void);
InputState *func_800145D4(void);

#endif
