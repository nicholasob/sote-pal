#ifndef SOTE_MENU_H
#define SOTE_MENU_H

#include "savegame.h"

/* guess: names. One step of the path that a menu picture follows. */
typedef struct PathStep {
    short frames;               /* time to stay, or one of the codes below */
    short x;                    /* added to the position, or PATH_HIDE */
    short y;
} PathStep;

#define PATH_HIDE (-1000)       /* as x: picture off the screen */
#define PATH_END (-2000)        /* as frames */
#define PATH_REPEAT (-3000)     /* start again with the first step */
#define PATH_PLACE (-4000)      /* x and y are absolute */

#define KIND_PICTURE 0x426D6170 /* 'Bmap' */
#define MESSAGE_RESET 0x52536574    /* "RSet" */
#define MESSAGE_SLEEP 0x536C6570    /* 'Slep' */
#define MESSAGE_WAKE 0x57616B65     /* 'Wake' */

/* The pause screen also offers the seventh row. */
#define MENU_OPTION_ROWS 6
#define OPTION_ROWS 7
#define OPTION_COLUMNS 9        /* includes the end marker */
#define OPTION_END 125
#define SLOT_USED 0x10          /* unk3: the slot has a name */

#define PICTURE_ASLEEP 0x1000

/* Actor of the kind 'Bmap', 0x30 bytes. guess: names */
typedef struct Picture {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    short menu;                 /* 0x08, bit 0 belongs to the menu, 1 bright, 4 draws the text, 5 stays put */
    short sprite;               /* 0x0A, index for func_800093DC */
    float time;                 /* 0x0C */
    float duration;             /* 0x10, of one frame of the path */
    short frames;               /* 0x14, left in this step */
    short unk16;
    short step;                 /* 0x18, negative before the start */
    short x;                    /* 0x1A */
    short y;                    /* 0x1C */
    short unk1E;
    PathStep *path;             /* 0x20 */
    int unk24;
    int unk28;
    short unk2C;
    short unk2E;
} Picture;

typedef struct ScreenPoint {
    float x;
    float y;
} ScreenPoint;

typedef struct TextPoint {
    short x;
    short y;
} TextPoint;

/* guess: the sounds of a key press */
#define MENU_CLICK() \
    func_800072C0(99, 6, 0.375f, 26000, 0); \
    func_800072C0(101, 6, 0.375f, 26000, 0)

#define SLOT (D_8018D2C8.data.slots[D_8018D2C8.data.slot])

extern int D_800DDE20;          /* 0 start, 1 fading in, 2 open, 5 fading out */
extern int D_800DDE30;
extern int D_800DE110;
extern int D_800DE114;          /* bit 0: a shift button is held */
extern unsigned char D_800DE128[10];
extern float D_800DE144;
extern short D_800DE280;
extern int D_800DE294;          /* a name is being entered */
extern unsigned char D_800DE118[10];     /* level behind each line of the list */
extern short D_800DE150;        /* selected option */
extern int D_800DE154;          /* pause options active */
extern char *D_800DE158[OPTION_ROWS + 1];  /* ends at the first empty label */
extern char *D_800DE178[5];     /* difficulty names */
extern char *D_800DE18C[22];    /* option value names */
extern short D_800DE1E4[OPTION_ROWS][OPTION_COLUMNS];
extern TextPoint D_800DE264[OPTION_ROWS];
extern int D_800DE298;          /* line of the level list, -1 to 10 */
extern int D_800DE29C;
extern int D_800DE2A0;
extern float D_800DE2A4;
extern float D_800DE2A8;
extern float D_800DE2AC;        /* guess: smoothed stick, up is positive */
extern float D_800DE2B0;
extern short D_800DE2B4;
extern short D_800DE2B8;
extern short D_800DE2C0;        /* choice in the save menu, negative while it is closed */
extern short D_800DE2C4;        /* 1 while the difficulty is chosen */
extern int D_800DE2C8;          /* a name is being entered */
extern float D_800DE2CC;
extern int D_800DE2D4;          /* place of the next letter */
extern unsigned char *D_800DE2D8;   /* the name that is being entered */
extern short D_800DE2DC;        /* name " Credits" */
extern short D_800DE2E0;        /* name " Wolfy" */
extern short D_800DE2E4;        /* name " Wampa  Stompa" */
extern int D_800DE2E8;
extern unsigned char D_800DE2EC[];  /* entry of the slot for each level */
extern int D_800E2F9C;

extern float D_8018D2C0;        /* time left of the fade */
extern int D_8018D4C8;          /* the name ends with its last letter */
extern int D_8018D4CC;          /* capitals or small letters */
extern TextPoint D_8018D4D0;    /* place of the name */
extern ScreenPoint D_8018D4D8;  /* cursor */
extern float D_8018D4E0;        /* time since the cursor moved */
extern unsigned char D_8018D4E4;    /* key below the cursor: a letter, '<', '>' or '@' */
extern unsigned char D_8018D4E5;
extern short D_8018D4E6;        /* save slot below the cursor */
extern unsigned char D_8018D4E8[NAME_LENGTH];   /* name that is being entered */
extern short D_8018D4FA;        /* save slot that gets the name */
extern int D_8018D4FC;          /* length of the name */
extern int D_8018D500;          /* the name has a visible letter */

int func_80035A00(void);
int func_80035D98(int level);
int func_80035EC0(int level);
void func_80035F74(void);
void func_80036128(void);
void func_80036188(int size, unsigned char *name);
int func_80036220(int level);
void func_80036278(int level);
int func_8003699C(void);
int func_80036A00(void);
void func_80036FFC(void);

void func_8003B95C(void);
void func_8003CFDC(Picture *picture);
void func_8003D6DC(Picture *picture);
void func_8003D6E4(Picture *picture);
void func_8003D720(Picture *picture, int *message, void *sameMessage);
float func_8003D7E0(void);

#endif
