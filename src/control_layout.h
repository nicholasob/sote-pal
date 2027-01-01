#ifndef SOTE_CONTROL_LAYOUT_H
#define SOTE_CONTROL_LAYOUT_H

#include "input.h"

#define CONTROL_WORDS 48
#define CONTROL_LAYOUT_COUNT 8

/* Indices into gControlLayouts; odd entries enable viewLock and invertedFlight (and advancedFlight for Alternate). */
#define CONTROL_STANDARD 0
#define CONTROL_STANDARD_ALT 1
#define CONTROL_TRADITIONAL 2
#define CONTROL_TRADITIONAL_ALT 3
#define CONTROL_ALTERNATE 4
#define CONTROL_ALTERNATE_ALT 5
#define CONTROL_STRAFE 6
#define CONTROL_STRAFE_ALT 7

/* Which buttons do what. Each member holds the bits of its buttons, or 0.
 * The names follow the labels of the diagram in the pause menu: gDiagramActionLabels in status_draw.c
 * has the same order as words. The first three are switches, not buttons.
 * The same button can have other uses for other actors: forward, for example, fires the gun of the AT-ST. */
typedef union ControlLayout {
    struct {
        unsigned short viewLock;        /* 0x00, the view stays where it was aimed; no target is sought while aiming */
        unsigned short invertedFlight;  /* 0x02, up and down reversed, but not in advanced flight */
        unsigned short advancedFlight;  /* 0x04, the ship banks and levels itself only with a button */
        unsigned short pause;           /* 0x06 */
        unsigned short forward;         /* 0x08, pitch down in flight, or up if the player inverts it */
        unsigned short back;
        unsigned short left;
        unsigned short right;
        unsigned short camera[4];       /* 0x10 */

        unsigned short fire;            /* 0x18, on foot or on the train */
        unsigned short jump;
        unsigned short aim;             /* 0x1C, aims and looks around */
        unsigned short strafe;          /* with left and right */
        unsigned short strafeLeft;      /* 0x20 */
        unsigned short strafeRight;
        unsigned short activate;        /* 0x24, opens doors and uses switches */
        unsigned short crouch;          /* the diagram says "Duck" */
        unsigned short jetpack;         /* 0x28, switches it on and off */
        unsigned short thrust;          /* of the jet pack */
        unsigned short weapon;          /* 0x2C, takes the next one */
        unsigned short view;
        struct {
            unsigned short brakes;      /* 0x30, both */
            unsigned short leftBrake;
            unsigned short rightBrake;
            unsigned short thrust;
            unsigned short harpoon;     /* 0x38, fires it once per press */
            unsigned short view;
            unsigned short fire;
        } speeder;
        struct {
            unsigned short brake;       /* 0x3E */
            unsigned short accelerate;
            unsigned short view;
            unsigned short leftKick;
            unsigned short rightKick;
        } bike;
        struct {
            unsigned short fire;        /* 0x48 */
            unsigned short missile;
            unsigned short view;        /* 0x4C, also used in ship.c */
        } turret;
        struct {
            unsigned short decelerate;  /* 0x4E */
            unsigned short accelerate;
            unsigned short view;
            unsigned short fire;
            unsigned short missile;
            unsigned short roll;
            unsigned short rollLeft;
            unsigned short rollRight;
            unsigned short autolevel;
        } fighter;
    } keys;
    unsigned short words[CONTROL_WORDS];
} ControlLayout;

extern ControlLayout gControlLayouts[CONTROL_LAYOUT_COUNT];
extern short gControlLayout;            /* control layout in use; pauseDraw limits the choice for each vehicle */

#define CONTROLS (gControlLayouts[gControlLayout].keys)

/* Whether the button is down that has this task in the chosen layout. The two compile to different code. */
#define BUTTON(task) (gController[0].mask & CONTROLS.task)
#define HELD(task) (CONTROLS.task & gController->mask)

#endif
