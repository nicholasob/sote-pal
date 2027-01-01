#ifndef SOTE_INPUT_H
#define SOTE_INPUT_H

#include "os/controller.h"

#define BUTTON_COUNT 16

/* Indices into InputState.button, one byte per button bit, low bit first. No action uses bits 6 or 7. */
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

extern int gNoController;       /* port 0 was absent at startup */
extern int gControllerPort;     /* first responding controller, or -1 */
extern unsigned short gControllerButtons;   /* last raw button mask from the active controller; unused elsewhere */
extern ControllerStatus gControllerStatuses[MAX_CONTROLLERS];
extern unsigned char gConnectedControllers; /* bitmask of ports that answered controllerInit */
extern ControllerPad gControllerPads[MAX_CONTROLLERS];
extern InputState gController[2];           /* [0] active controller; [1] only cleared when no controller responds */
extern OSMesgQueue gSerialQueue;

/* The stick of the first player divided by 100, which gives about -1 to 1. */
#define RAW_STICK_X ((float)gController[0].stickX)
#define RAW_STICK_Y ((float)gController[0].stickY)
#define STICK_X (RAW_STICK_X / 100.0)
#define STICK_Y (RAW_STICK_Y / 100.0)

/* Whether a button is down, by its place on the controller. BUTTON in control_layout.h asks by what it does. */
#define KEY(name) gController[0].button[name]

int controllerInitFirstPort(OSMesgQueue *serial, OSMesgQueue *retrace);
void controllerFindFirst(void);
InputState *controllerReadInput(void);
void inputReadFlags(int *flags);       /* input_flags.c */

#endif
