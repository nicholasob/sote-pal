#ifndef SOTE_DISPLAY_WORK_H
#define SOTE_DISPLAY_WORK_H

/*
 * guess: shared local groups of the HUD routines. Offsets in the proposed
 * layout are relative to the incoming stack pointer. Some values stay in registers.
 */

/*
 * Shared 8-word header (-0x20..-0x04) across humanUpdateDisplay (0x110),
 * railPlayerUpdateDisplay (0x108), speederDrawDisplay (0x1B0) and shipDrawDisplay (0x2F8). The comments below call them
 * 8006AD14, 800A5468, 800894C4 and 80093A1C, their addresses.
 * Both vehicle routines count radar blips. Neither reads a counter from -0x08.
 * The matching x and y offsets leave room for it at that location.
 */
typedef struct HudHeader {
    int alpha;                  /* -0x20: 0xF0 in 8006AD14, 0xE8 in 800A5468, 0x190 in 800894C4 */
    int blue;                   /* -0x1C: 0xF4 in 8006AD14, 0x194 in 800894C4, 0x2DC in 80093A1C */
    int green;                  /* -0x18: 0xF8 in 8006AD14, 0x2E0 in 80093A1C */
    int red;                    /* -0x14: 0xFC in 8006AD14, 0x2E4 in 80093A1C */
    int y;                      /* -0x10: 0x100 in 8006AD14, 0xF8 in 800A5468, 0x1A0 in 800894C4 */
    int x;                      /* -0x0C: 0x104 in 8006AD14, 0xFC in 800A5468, 0x1A4 in 800894C4 */
    int count;                  /* guess: -0x08, radar blip count */
    int i;                      /* -0x04: 0x10C in 8006AD14, 0x104 in 800A5468 */
} HudHeader;

/*
 * Meter pair shared by humanUpdateDisplay and railPlayerUpdateDisplay below text[88] (-0x78).
 * guess: the on-foot key position pointer accounts for the word between
 * text and percent. The key loads at 0x8006B158 and 0x8006B15C share a base.
 * humanUpdateDisplay uses percent (-0x80) and bright (-0x84). railPlayerUpdateDisplay uses
 * percent (-0x7C) and leaves the adjacent bright slot untouched.
 */
typedef struct HudMeter {
    float bright;               /* 0x8C (-0x84) in 8006AD14 */
    float percent;              /* 0x90 (-0x80) in 8006AD14, 0x8C (-0x7C) in 800A5468 */
} HudMeter;

/*
 * guess: whole numbers for the text formatter and opacity values for the
 * display. Both HUDs show health, lives and a shield. Only the on-foot HUD
 * also shows fuel and air. The 0x18 bytes between the meter and ammunition
 * have no direct stack accesses to establish the order of these fields.
 */
typedef struct HudReadout {
    int healthPercent;
    int fuelPercent;
    int airSeconds;
    int livesTextAlpha;
    int warningAlpha;
    unsigned char shieldAlpha;
} HudReadout;

/*
 * Indicator state shared by humanUpdateDisplay and railPlayerUpdateDisplay below ammo.
 * humanUpdateDisplay uses frame (-0xA4), icon (-0xA8) and line (-0xAC).
 * The train HUD uses blink at -0xAC. Its group starts four bytes higher than the on-foot group.
 */
typedef struct HudDrawState {
    int blink;                  /* 0x5C (-0xAC) in 800A5468 */
    int line;                   /* 0x64 (-0xAC) in 8006AD14 */
    int icon;                   /* 0x68 (-0xA8) in 8006AD14 */
    int frame;                  /* 0x6C (-0xA4) in 8006AD14 */
} HudDrawState;

/*
 * The hit timer drives the screen flash in both HUDs and also the
 * camera shake on foot. Both narrow the clamped strength to a halfword
 * after setting the first two color channels (0x8006D424, 0x800A6788).
 * The shake is squared in single precision at 0x8006D488. The angle stays
 * double until 0x8006D4D0. guess: its alignment puts this group at the same
 * offset below the incoming stack pointer in both routines.
 */
typedef struct HudFlash {
    double fieldOfView;
    float shake;
    short strength;
} HudFlash;

#endif
