#ifndef SOTE_HUMAN_DISPLAY_H
#define SOTE_HUMAN_DISPLAY_H

#include "human.h"

/*
 * Entries of the display (see overlaySetPosition) on foot, on the train and on the bike: pictures and texts. guess: all
 * names. 0 to 5 are the pictures of the weapons, Weapon.picture.
 */
#define ENTRY_LIVES 9
#define ENTRY_SHIELD 10
#define ENTRY_HEALTH 11
#define ENTRY_PACK 12
#define ENTRY_BOOST 13
#define ENTRY_JET 14            /* three pictures of the small flame, then three of the large one */
#define ENTRY_HEALTH_TEXT 21
#define ENTRY_FUEL_TEXT 23
#define ENTRY_LIVES_TEXT 24
#define ENTRY_AMMO_TEXT 25
#define ENTRY_WARNING 35
#define ENTRY_MESSAGE 36
#define ENTRY_HINT 37
#define ENTRY_MESSAGE_2 38      /* the message before */
#define ENTRY_MESSAGE_3 39
#define ENTRY_KEY_1 50
#define ENTRY_KEY_2 51
#define ENTRY_VIEW 52
#define ENTRY_KEY_3 53
#define ENTRY_BOSS_NAME 56      /* on the train ENTRY_TRAIN_TURNING */
#define ENTRY_BOSS_HEALTH 57

/* Bits of Light.flags */
#define LIGHT_FOG 0x3
#define LIGHT_STARS 0x8         /* sets DRAW_STARS, without it they are off */
#define LIGHT_AMBIENT 0x10
#define LIGHT_DIFFUSE 0xC0
#define LIGHT_TOP_LAMP 0x80     /* the direction is the place of a lamp */
#define LIGHT_BOTTOM_LAMP 0x200

/* human.c defines both tables immediately after the weapon records. */
typedef struct KeyPosition {
    int x;
    int y;
} KeyPosition;

/*
 * What the droid Leebo says, places in gHints. The data of a level sends the number with MESSAGE_HINT. The names follow
 * the texts.
 */
#define LEEBO_STAGE_COMPLETE 0
#define LEEBO_FOUND_SECURITY_KEY 1
#define LEEBO_FIND_FETT 2       /* the first hint on Gall */
#define LEEBO_GO_AWAY 3
#define LEEBO_NEED_SECURITY_KEY 4
#define LEEBO_NEVER_GET_PAID 5
#define LEEBO_SHIP_IS_SAFE 6
#define LEEBO_FOUND_DEACTIVATOR 7
#define LEEBO_NEED_DEACTIVATOR 8
#define LEEBO_SHIELD_DOOR_CLOSED 9 /* the first hint of Echo Base */
#define LEEBO_ACTIVATE_GENERATORS 10 /* and the second one */
#define LEEBO_SERVICE_PANELS 11 /* the first hint of the palace */
#define LEEBO_PLACE_PULSE_BOMBS 12 /* and the second one */
#define LEEBO_BOMBS_ARE_SET 13
#define LEEBO_ACTIVATE_SPACEPORT_COMPUTER 14
#define LEEBO_FETT_IN_TOWER 15
#define LEEBO_FETT_GROUNDED 16
#define LEEBO_SWITCH_OFF_FORCE_FIELD 17
#define LEEBO_NEAR_CARGO_HANGAR 18 /* the second hint of the freighter */
#define LEEBO_FIND_COMPUTER 19  /* the first hint of the freighter */
#define LEEBO_FOUND_COMPUTER 20
#define LEEBO_FIND_WAY_THROUGH_SEWERS 21 /* the hint of the sewers */
#define LEEBO_POWER_RESTORED 22
#define LEEBO_NEED_GENERATORS 23
#define LEEBO_HEAD_FOR_COCKPIT 24
#define LEEBO_TRY_THE_DOOR_ITSELF 25 /* from here on only when the difficulty is EASY */
#define LEEBO_USE_NEARBY_SWITCH 26
#define LEEBO_FOUND_WEAPON 27
#define LEEBO_GOT_JETPACK 28
#define LEEBO_OPEN_AIR_DUCTS 29 /* MESSAGE_HINT does not show it */
#define LEEBO_HINT_COUNT 30

extern char *gHints[];
extern KeyPosition gKeyDisplayPositions[]; /* HUD slots for keys */

/* Player HUD */
void humanUpdateDisplay(Human *human, int unused);
void humanShowMessage(const char *text);

extern float gLivesAlpha;       /* 1 when the lives are shown, 0 after 10 seconds. Also their opacity */
extern float gMessageTime;      /* time left of the message */
extern float gBlinkClock;       /* a clock from 0 to 1, for what blinks */
extern float gBrightenTime;         /* time left until the screen is bright again */
extern float gOlderMessageTime; /* time left of the message before */
extern float gOldestMessageTime;

/* Player effects */
void humanUpdateLight(Human *human);
void humanUpdateScreen(Human *human);

#endif
