#ifndef SOTE_SAVEGAME_H
#define SOTE_SAVEGAME_H

#define SLOT_COUNT 4
#define NAME_LENGTH 16
#define LEVEL_COUNT 10          /* guess: ten levels, one entry each */

#define SAVE_CHECK 0x73         /* stored once as it is and once inverted */
#define SAVE_MAGIC 0x5368       /* "Sh" */
#define SAVE_VERSION 0x26       /* guess */

#define SAVE_CHUNK 16           /* bytes moved at a time */
#define SAVE_SIZE 0x200

/* guess: field meanings. Offsets are within the slot. */
typedef struct SaveSlot {
    unsigned char check;                /* 0x00 */
    unsigned char unk1;                 /* 0x01, below 8 */
    unsigned char unk2;                 /* 0x02, below 0x40 */
    unsigned char unk3;
    unsigned char name[NAME_LENGTH];    /* 0x04 */
    unsigned char unk14[4];             /* 0x14, starts as D_800D3FC4 */
    unsigned char unk18[5];             /* 0x18, each below 16 */
    unsigned char unk1D[LEVEL_COUNT];   /* 0x1D, starts as 3 */
    unsigned char unk27[LEVEL_COUNT][5];
    unsigned short unk5A[LEVEL_COUNT];
    unsigned char unk6E[LEVEL_COUNT];   /* 0x6E, each below 16 */
    unsigned char checkInverse;         /* 0x78 */
} SaveSlot;

typedef struct SaveData {
    unsigned char check;                /* 0x000 */
    unsigned char unk1;
    unsigned short magic;               /* 0x002 */
    unsigned char version;              /* 0x004 */
    unsigned char slot;                 /* 0x005, index used by func_80019308 */
    SaveSlot slots[SLOT_COUNT];         /* 0x006 */
    short magicEnd;                     /* 0x1EE */
    unsigned char versionEnd;           /* 0x1F0 */
    unsigned char checkInverse;         /* 0x1F1 */
} SaveData;

/* The whole EEPROM, which is written and compared by words. */
typedef union SaveFile {
    SaveData data;
    int words[SAVE_SIZE / 4];
    unsigned char bytes[SAVE_SIZE];
} SaveFile;

extern SaveFile D_8018D2C8;     /* the save in use */

void func_80013A50(void);
void func_80013C88(void);
void func_80013D1C(void);
void func_80013E04(void);
void func_80013EAC(void);
void func_80013ED8(int slot);
void func_80013F84(int slot);
void func_800140A4(void);
void func_80014124(void);
void func_80014230(void);

#endif
