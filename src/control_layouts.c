#include "control_layout.h"

/*
 * Four button layouts, each with a second set of view and flight settings.
 *
 * guess: the table formed part of a larger data file. Only the second Alternate layout enables
 * advanced flight, which overrides pitch inversion on the ship.
 */

enum {
    C_RIGHT = 1 << PAD_C_RIGHT,
    C_LEFT  = 1 << PAD_C_LEFT,
    C_DOWN  = 1 << PAD_C_DOWN,
    C_UP    = 1 << PAD_C_UP,
    R_BUTTON = 1 << PAD_R,
    L_BUTTON = 1 << PAD_L,
    D_RIGHT = 1 << PAD_RIGHT,
    D_LEFT  = 1 << PAD_LEFT,
    D_DOWN  = 1 << PAD_DOWN,
    D_UP    = 1 << PAD_UP,
    START_BUTTON = 1 << PAD_START,
    Z_BUTTON = 1 << PAD_Z,
    B_BUTTON = 1 << PAD_B,
    A_BUTTON = 1 << PAD_A
};

/* Directions and camera, then on foot, speeder, bike, turret and fighter.
 * LAYOUT_1 through LAYOUT_4 correspond to Standard, Traditional, Alternate, and Strafe. */
#define LAYOUT_1(variant) { { \
    variant, variant, 0, START_BUTTON, 0, 0, 0, 0, { D_UP, D_DOWN, D_LEFT, D_RIGHT }, \
    B_BUTTON, A_BUTTON, Z_BUTTON, R_BUTTON, 0, 0, R_BUTTON, C_DOWN, C_LEFT, A_BUTTON, C_UP, L_BUTTON | C_RIGHT, \
    { L_BUTTON | R_BUTTON, 0, 0, A_BUTTON, Z_BUTTON | C_UP | C_DOWN | C_LEFT, C_RIGHT, B_BUTTON }, \
    { B_BUTTON | C_DOWN, A_BUTTON | C_UP | C_LEFT, C_RIGHT, Z_BUTTON | L_BUTTON, R_BUTTON }, \
    { A_BUTTON | B_BUTTON | C_UP, Z_BUTTON | R_BUTTON | C_DOWN | C_LEFT, L_BUTTON | C_RIGHT }, \
    { R_BUTTON, A_BUTTON, L_BUTTON | C_RIGHT, B_BUTTON, Z_BUTTON | C_UP | C_DOWN, A_BUTTON | C_LEFT, 0, 0, 0 } \
} }

#define LAYOUT_2(variant) { { \
    variant, variant, 0, START_BUTTON, D_UP, D_DOWN, D_LEFT, D_RIGHT, { 0, 0, 0, 0 }, \
    A_BUTTON, B_BUTTON, Z_BUTTON, R_BUTTON, 0, 0, C_UP, C_DOWN, C_LEFT, B_BUTTON, L_BUTTON, C_RIGHT, \
    { 0, Z_BUTTON | L_BUTTON, R_BUTTON, B_BUTTON, C_UP | C_DOWN | C_LEFT, C_RIGHT, A_BUTTON }, \
    { A_BUTTON | C_DOWN, B_BUTTON | C_UP | C_LEFT, C_RIGHT, Z_BUTTON | L_BUTTON, R_BUTTON }, \
    { A_BUTTON | C_UP | C_DOWN, B_BUTTON | Z_BUTTON | L_BUTTON | R_BUTTON | C_LEFT, C_RIGHT }, \
    { R_BUTTON, B_BUTTON, L_BUTTON | C_RIGHT, A_BUTTON, C_UP | C_DOWN | C_LEFT, Z_BUTTON, 0, 0, 0 } \
} }

#define LAYOUT_3(variant) { { \
    variant, variant, variant, START_BUTTON, 0, 0, 0, 0, { D_UP, D_DOWN, D_LEFT, D_RIGHT }, \
    A_BUTTON, B_BUTTON, Z_BUTTON, R_BUTTON, 0, 0, C_UP, C_DOWN, C_LEFT, B_BUTTON, C_RIGHT, L_BUTTON, \
    { 0, Z_BUTTON | L_BUTTON, R_BUTTON, B_BUTTON, C_UP | C_DOWN | C_LEFT, C_RIGHT, A_BUTTON }, \
    { A_BUTTON | C_DOWN, B_BUTTON | C_UP | C_LEFT, C_RIGHT, Z_BUTTON | L_BUTTON, R_BUTTON }, \
    { A_BUTTON, B_BUTTON | Z_BUTTON | R_BUTTON | C_UP | C_DOWN | C_LEFT, L_BUTTON | C_RIGHT }, \
    { R_BUTTON, B_BUTTON, L_BUTTON | C_RIGHT, A_BUTTON, C_DOWN | C_LEFT, Z_BUTTON, 0, 0, C_UP } \
} }

#define LAYOUT_4(variant) { { \
    variant, variant, 0, START_BUTTON, 0, 0, 0, 0, { D_UP, D_DOWN, D_LEFT, D_RIGHT }, \
    A_BUTTON, B_BUTTON, C_RIGHT, 0, Z_BUTTON, R_BUTTON, C_UP, C_DOWN, C_LEFT, B_BUTTON, L_BUTTON, 0, \
    { 0, Z_BUTTON | L_BUTTON, R_BUTTON, B_BUTTON, C_UP | C_DOWN | C_LEFT, C_RIGHT, A_BUTTON }, \
    { A_BUTTON | C_DOWN, B_BUTTON | C_UP | C_LEFT, C_RIGHT, Z_BUTTON | L_BUTTON, R_BUTTON }, \
    { A_BUTTON, B_BUTTON | Z_BUTTON | R_BUTTON | C_UP | C_DOWN | C_LEFT, L_BUTTON | C_RIGHT }, \
    { C_DOWN, C_UP, L_BUTTON | C_RIGHT, A_BUTTON, B_BUTTON | C_LEFT, Z_BUTTON | R_BUTTON, 0, 0, 0 } \
} }

/* gOptionChoices in menu_tables.c lists the labels in this order. inputHandlePauseAndCheats cycles the choices
 * and pauseDraw limits them to the layouts the vehicle can use. */
ControlLayout gControlLayouts[CONTROL_LAYOUT_COUNT] = {
    LAYOUT_1(0), LAYOUT_1(1),
    LAYOUT_2(0), LAYOUT_2(1),
    LAYOUT_3(0), LAYOUT_3(1),
    LAYOUT_4(0), LAYOUT_4(1)
};
