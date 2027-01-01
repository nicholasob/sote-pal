#ifndef SOTE_SAVEGAME_H
#define SOTE_SAVEGAME_H

#define SLOT_COUNT 4
#define NAME_LENGTH 16
#define MISSION_COUNT 10        /* what the menu calls levels, each with one or more levels of level.h */
#define OPTION_BYTE_COUNT 4     /* two four-bit options per byte */
#define OPTION_BYTE_CONTROLS 3  /* the one with the control layout, OPTION_ROW_CONTROLS / 2 */
#define AMMO_SAVED_COUNT 5      /* limited weapon ammo counts carried between missions (Human.ammo[1..5]) */

/* Mission indices stored in SaveSlot.mission and indexing the per-mission tables. */
#define MISSION_HOTH 0
#define MISSION_ECHO_BASE 1
#define MISSION_ASTEROIDS 2
#define MISSION_JUNKYARD 3
#define MISSION_GALL 4
#define MISSION_BIKE_RACE 5
#define MISSION_FREIGHTER 6
#define MISSION_SEWERS 7
#define MISSION_PALACE 8
#define MISSION_SKYHOOK 9

/* saveRepair checks high bits only. Passing these tests does not guarantee a valid difficulty or mission. */
#define DIFFICULTY_NONE 0       /* no difficulty chosen yet */
#define SLOT_DIFFICULTY_INVALID 0xF8
#define SLOT_MISSION_INVALID 0xC0
#define SLOT_LAYOUT_INVALID 0xF0
#define SLOT_CHALLENGES_INVALID 0xF0

/* Bits of SaveSlot.flags. */
/* All missions finished with all challenge points. Unlocks the Game Secrets up to the difficulty of the slot. */
#define SLOT_ALL_CHALLENGES 0x01
#define SLOT_USED 0x10           /* it has a player name, or the player has begun to enter one */

/* Places in SaveSlot.controlLayouts: what is steered with this layout */
#define LAYOUT_OF_SPEEDER 0
#define LAYOUT_OF_HUMAN 1       /* also on the hover trains */
#define LAYOUT_OF_TURRET 2
#define LAYOUT_OF_BIKE 3
#define LAYOUT_OF_SHIP 4
#define CONTROL_SLOT_COUNT 5

#define SAVE_CHECK 0x73         /* initial counter for a reset slot or save. Each counter has an inverted copy. */
#define SAVE_MAGIC 0x5368       /* "Sh" */
#define SAVE_VERSION 0x26       /* guess: version marker, checked at both ends alongside SAVE_MAGIC */

#define SAVE_CHUNK 16           /* bytes moved at a time */
#define SAVE_SIZE 0x200

/* One saved player slot (0x7A bytes). Offsets are within the slot. */
typedef struct SaveSlot {
    unsigned char check;                            /* 0x00 */
    unsigned char difficulty;                       /* 0x01, EASY to JEDI, or DIFFICULTY_NONE before first choice */
    unsigned char mission;                          /* 0x02, MISSION_HOTH..MISSION_SKYHOOK */
    unsigned char flags;                            /* 0x03, SLOT_ALL_CHALLENGES | SLOT_USED */
    unsigned char name[NAME_LENGTH];                /* 0x04 */
    unsigned char options[OPTION_BYTE_COUNT];       /* 0x14, starts as gSaveDefaultOptions */
    unsigned char controlLayouts[CONTROL_SLOT_COUNT]; /* 0x18, an index into gControlLayouts */
    unsigned char lives[MISSION_COUNT];             /* 0x1D, starts at 3; menuDraw sets the first by difficulty */
    unsigned char ammo[MISSION_COUNT][AMMO_SAVED_COUNT]; /* 0x27 */
    unsigned short times[MISSION_COUNT];            /* 0x5A, seconds, zero for unfinished, 64801 for all day */
    unsigned char challengePoints[MISSION_COUNT];   /* 0x6E, each below 16 */
    unsigned char checkInverse;                     /* 0x78 */
    /* 0x79 is padding, which is saved with the rest */
} SaveSlot;

typedef struct SaveData {
    unsigned char check;                /* 0x000 */
    unsigned char unk1;
    unsigned short magic;               /* 0x002 */
    unsigned char version;              /* 0x004 */
    unsigned char slot;                 /* 0x005, active save slot index (0 to SLOT_COUNT - 1) */
    SaveSlot slots[SLOT_COUNT];         /* 0x006 */
    short magicEnd;                     /* 0x1EE */
    unsigned char versionEnd;           /* 0x1F0 */
    unsigned char checkInverse;         /* 0x1F1 */
} SaveData;

/* The whole EEPROM. It is compared in words and written in chunks of 16 bytes. */
typedef union SaveFile {
    SaveData data;
    int words[SAVE_SIZE / 4];
    unsigned char bytes[SAVE_SIZE];
} SaveFile;

extern SaveFile gSave;          /* the save in use */

#define SLOT (gSave.data.slots[gSave.data.slot])

/* Puts a control layout into the half byte that the pause menu shows and optionsApply reads. */
#define SET_CONTROLS_OPTION(layout) \
    SLOT.options[OPTION_BYTE_CONTROLS] = ((signed char)SLOT.options[OPTION_BYTE_CONTROLS] & 0xF0) | (layout)

void saveRepair(void);
void saveWaitBriefly(void);
void saveTestRead(void);
void saveTestFill(void);
void saveWriteAll(void);
void saveClearProgress(int slot);
void saveResetSlot(int slot);
void saveResetAll(void);
void saveLoadOnce(void);
void saveWrite(void);

#endif
