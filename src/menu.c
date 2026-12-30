#include "actor.h"
#include "control_layout.h"
#include "frame_time.h"
#include "hud_state.h"
#include "input.h"
#include "level.h"
#include "menu.h"
#include "node_state.h"
#include "overlay.h"
#include "savegame.h"
#include "sound_driver.h"
#include "transform.h"
#include "view_setup.h"
#include "render.h"
#include "libc/print.h"
#include "vector.h"

/* guess: names */
#define KEY(name) D_80114668[0].button[name]

#define STICK_X ((float)D_80114668[0].stickX / 100.0)
#define STICK_Y ((float)D_80114668[0].stickY / 100.0)

/* Random number from -1 to 1. */
#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1)

/* Sets the colour of the next text or box in func_80036FFC. guess: a macro. The code shows a block
   boundary behind the first colour of each slot, and an exact match needs it there. */
#define SET_COLOR(r, g, b, a) \
    do { \
        red = (r); \
        green = (g); \
        blue = (b); \
        alpha = (a); \
    } while (0)

#define MAX_LEVEL_TIME 64800.0  /* seconds, 18 hours */

/* Actor of the kind 'Humn' as far as the save needs it. */
typedef struct PlayerActor {
    Actor actor;
    char unk70[0x54];
    float ammo[5];              /* 0xC4, guess */
} PlayerActor;

extern double D_800E2230;       /* time in the level */
extern short D_8018F370;        /* guess: things found in the level */
extern int D_800D5B34;
extern int D_800D5B3C;
extern float D_800D5B40;        /* guess: volume of the music */
extern float D_800D5B44;        /* guess: volume of the effects */

extern int D_800D5B30;          /* difficulty "Jedi" */

extern short D_800DE138;        /* next entry of D_800DE13C */
extern unsigned char D_800DE13C[7]; /* levels that are shown when nobody plays */
extern int D_800DE148;          /* place of the level list */
extern int D_800DE14C;

/* Initialized menu state and level-to-slot table (0x800DE2C0..0x800DE30B). */
short D_800DE2C0 = -1;          /* choice in the save menu, negative while closed */
short D_800DE2C4 = 0;           /* 1 while the difficulty is chosen */
int D_800DE2C8 = 0;             /* a name is being entered */
float D_800DE2CC = 0.0f;        /* guess: yaw angle of the background model */
float D_800DE2D0 = 0.0f;        /* guess: pitch angle of the background model */
int D_800DE2D4 = 0;             /* place of the next letter */
unsigned char *D_800DE2D8 = 0;  /* the name that is being entered */
short D_800DE2DC = 0;           /* guess: credits flag */
short D_800DE2E0 = 0;           /* guess: debug flag */
short D_800DE2E4 = 0;           /* guess: cheat flag */
int D_800DE2E8 = 0;
unsigned char D_800DE2EC[32] = {
    0, 0, 0, 0, 1, 1, 2, 3,
    3, 3, 3, 4, 4, 4, 4, 4,
    5, 5, 6, 6, 6, 6, 6, 7,
    7, 7, 8, 8, 9, 9, 9, 9
};

/* Fade timer, active save and name entry. */
float D_8018D2C0;
SaveFile D_8018D2C8;
int D_8018D4C8;
int D_8018D4CC;
TextPoint D_8018D4D0;
ScreenPoint D_8018D4D8;
float D_8018D4E0;
unsigned char D_8018D4E4;
unsigned char D_8018D4E5;
short D_8018D4E6;
/* guess: the edit buffer has the same capacity as the slot name copied into it. */
unsigned char D_8018D4E8[NAME_LENGTH];
/*
 * guess: storage that nothing refers to, between the buffer and the short at 0x8018D4FA. The buffer
 * could also have 17 or 18 bytes.
 */
short D_8018D4F8;
short D_8018D4FA;
int D_8018D4FC;
int D_8018D500;

extern char D_800D4060[];
extern char D_800D408C[];
extern char D_800D4094[];
extern char D_800D40AC[];
extern char D_800D4214[];
extern char D_800D421C[];
extern char D_800D4238[];
extern char D_800D4258[];
extern char D_800D4264[];
extern char D_800D42AC[];
extern char D_800D42B8[];
extern char D_800D441C[];
extern char D_800D4450[];
extern char D_800D4464[];
extern char D_800D449C[];
extern char D_800D44D0[];
extern char D_800D4504[];
extern char D_800D456C[];
extern char D_800D45B8[];
extern char D_800D45F4[];
extern char D_800D461C[];
extern char D_800D464C[];
extern char D_800D4680[];
extern char D_800D4698[];
extern char D_800D46B4[];
extern char D_800D4744[];
extern char D_800D4784[];
extern char D_800D4798[];
extern char D_800D48FC[];
extern char D_800D49E8[];
extern char D_800D4B18[];
extern char D_800D4B4C[];

void func_80017B50(int *flags);
void func_8001ACB0(int level);

/* Looks for the names that unlock something. Returns 1 if every level may be chosen. */
int func_80035A00(void)
{
    unsigned char *testers = (unsigned char *)"R Testers ROCK";
    unsigned char *credits = (unsigned char *)" Credits";
    unsigned char *wolfy = (unsigned char *)" Wolfy";
    unsigned char *wampa = (unsigned char *)" Wampa  Stompa";
    unsigned char *wipe = (unsigned char *)" WIPE ALL DATA";
    int i;

    D_800DE2DC = 0;
    D_800DE2E0 = 0;
    for (i = 0; credits[i] != 0 && credits[i] == SLOT.name[i]; i++) {
    }
    if (credits[i] == 0) {
        D_800DE2DC = 1;
    } else {
        for (i = 0; wolfy[i] != 0 && wolfy[i] == SLOT.name[i]; i++) {
        }
        if (wolfy[i] == 0) {
            D_800DE2E0 = 1;
        } else {
            for (i = 0; wampa[i] != 0 && wampa[i] == SLOT.name[i]; i++) {
            }
            if (wampa[i] == 0) {
                D_800DE2E4 = 1;
                if (D_800DE2E8 == 4) return 1;
            } else {
                for (i = 0; wipe[i] != 0 && wipe[i] == SLOT.name[i]; i++) {
                }
                if (wipe[i] == 0) {
                    func_800140A4();
                    return 0;
                }
            }
        }
    }
    for (i = 0; testers[i] != 0 && testers[i] == SLOT.name[i]; i++) {
    }
    if (testers[i] == 0) {
        func_800072C0(47, 4, (RANDOM_SIGNED() * 0.3 + 1.0) * 0.25, 30000, 0);
    }
    return 0;
}

/* Tells whether every level before this one is done. */
int func_80035D98(int level)
{
    int i;

    if (func_80035A00()) {
        return 1;
    }
    for (i = 0; i < level; i++) {
        if (SLOT.unk5A[i] == 0) {
            return 0;
        }
    }
    return 1;
}

int func_80035EC0(int level)
{
    if (func_80035A00() && level < 4) return 1;
    if (D_8013E4E6 == 0 && level < 4) return 1;
    if (!(SLOT.unk3 & 1)) {
        return 0;
    }
    if (SLOT.unk1 < level) {
        return 0;
    }
    return 1;
}

#define OPTION(part, shift) (((signed char)SLOT.unk14[part] >> (shift)) & 0xF)

/* Takes over the options of the slot. */
void func_80035F74(void)
{
    int value;

    switch (OPTION(1, 4)) {
    case 0:
        D_800D5B40 = 1.0f;
        break;
    case 1:
        D_800D5B40 = 0.65f;
        break;
    case 2:
        D_800D5B40 = 0.3f;
        break;
    case 3:
        D_800D5B40 = 0.0f;
        break;
    }
    switch (OPTION(2, 0)) {
    case 0:
        D_800D5B44 = 1.0f;
        break;
    case 1:
        D_800D5B44 = 0.65f;
        break;
    case 2:
        D_800D5B44 = 0.3f;
        break;
    case 3:
        D_800D5B44 = 0.0f;
        break;
    }
    switch (OPTION(2, 4)) {
    case 0:
        D_800D5B3C = 1;
        break;
    case 1:
        D_800D5B3C = 0;
        break;
    }
    D_800D5B48 = OPTION(3, 0);
    value = OPTION(0, 4);
    D_800D5B34 = value != 0;
    value = OPTION(1, 0);
    if (value != 0) {
        D_80113100.unkCF4 &= ~2;
    } else {
        D_80113100.unkCF4 |= 2;
    }
}

/* Clears the name with blanks. */
void func_80036128(void)
{
    int i;

    for (i = 0; i < D_8018D4FC; i++) {
        D_800DE2D8[i] = ' ';
    }
    D_800DE2D8[i] = 0;
    D_800DE2D4 = 0;
}

/* Starts to enter a name of up to size - 1 letters. */
void func_80036188(int size, unsigned char *name)
{
    D_800DE2D8 = name;
    D_8018D4FC = size - 1;
    func_80036128();
    D_800DE294 = 1;
    D_8018D4CC = 1;
    D_8018D4D0.x = 100;
    D_8018D4D0.y = 130;
    D_8018D4D8.x = 97.0f;
    D_8018D4D8.y = 126.0f;
    D_8018D4E0 = 1.0f;
    D_8018D4E4 = 0;
    D_8018D4E5 = 0;
}

/* Returns the entry of the slot for a level and remembers it. */
int func_80036220(int level)
{
    int entry = D_800DE2EC[level];

    if (D_800DE134 <= 0.0) {
        SLOT.unk2 = entry;
    }
    return entry;
}

/* Stores the result of a level and what the player takes to the next one. */
void func_80036278(int level)
{
    int i;
    int entry;
    int all;
    short found;
    PlayerActor *player;

    if (level != 0) {
        entry = func_80036220(level);
        SLOT.unk5A[entry] = D_800E2230;
        if (D_800E2230 >= MAX_LEVEL_TIME) {
            SLOT.unk5A[entry] = 64801;
        }
        found = D_8018F370;
        SLOT.unk6E[entry] = found;
        all = 1;
        for (i = 0; i < LEVEL_COUNT; i++) {
            if (SLOT.unk5A[i] == 0) {
                all = 0;
            }
            if (SLOT.unk6E[i] < D_800DE128[i]) {
                all = 0;
            }
        }
        if (all) {
            SLOT.unk3 |= 1;
        }
        if (entry < LEVEL_COUNT - 1) {
            SLOT.unk1D[entry + 1] = D_800E2330;
            player = (PlayerActor *)func_800265F0(0x48756D6E, 0);   /* 'Humn' */
            if (player == 0) {
                for (i = 0; i < 5; i++) {
                    SLOT.unk27[entry + 1][i] = SLOT.unk27[entry][i];
                }
            } else {
                for (i = 0; i < 5; i++) {
                    SLOT.unk27[entry + 1][i] = player->ammo[i];
                }
            }
        }
        SLOT.check++;
        SLOT.checkInverse = ~SLOT.check;
        func_80014230();
    }
}

/* Tells whether the level of this moment has been finished before. */
int func_8003699C(void)
{
    int entry = func_80036220(D_8013E4E6);

    if (SLOT.unk5A[entry] == 0) {
        return 0;
    }
    return 1;
}

/* Moves the cursor over the letters. Returns -1 without a name, 1 after a key, 2 at the end, otherwise 0. */
int func_80036A00(void)
{
    int result = 0;
    int i;
    int flags;
    float move;
    int done = 0;
    double stick;

    if (D_800DE294 == 0) {
        return -1;
    }
    func_80017B50(&flags);
    if (D_8018D4E0 < 1.0) {
        D_8018D4E0 += D_80190068;
    }
    stick = STICK_X;
    if (stick > 0.1 || -stick > 0.1) {
        move = stick * stick * 400.0 * D_80190068;
        if (stick < 0.0) {
            move = -move;
        }
        D_8018D4D8.x += move;
        D_8018D4E0 = 0.0f;
    }
    stick = STICK_Y;
    if (stick > 0.1 || -stick > 0.1) {
        move = stick * stick * 400.0 * D_80190068;
        if (stick < 0.0) {
            move = -move;
        }
        D_8018D4E0 = 0.0f;
        D_8018D4D8.y -= move;
    }
    if (KEY(PAD_LEFT)) {
        D_8018D4D8.x -= 150.0 * D_80190068;
        D_8018D4E0 = 1.0f;
    }
    if (KEY(PAD_RIGHT)) {
        D_8018D4D8.x += 150.0 * D_80190068;
        D_8018D4E0 = 1.0f;
    }
    if (KEY(PAD_UP)) {
        D_8018D4D8.y -= 150.0 * D_80190068;
        D_8018D4E0 = 1.0f;
    }
    if (KEY(PAD_DOWN)) {
        D_8018D4D8.y += 150.0 * D_80190068;
        D_8018D4E0 = 1.0f;
    }
    if (D_8018D4D8.x < 93.0f) {
        D_8018D4D8.x = 93.0f;
    }
    if (D_8018D4D8.x > 220.0f) {
        D_8018D4D8.x = 220.0f;
    }
    if (D_8018D4D8.y < 126.0f) {
        D_8018D4D8.y = 126.0f;
    }
    if (D_8018D4D8.y > 189.0f) {
        D_8018D4D8.y = 189.0f;
    }
    if (KEY(PAD_L) || KEY(PAD_R) || KEY(PAD_Z)) {
        if (!(D_800DE114 & 1)) {
            D_8018D4CC = !D_8018D4CC;
            func_800072C0(78, 6, 0.375f, 30000, 0);
        }
        D_800DE114 |= 1;
    } else {
        D_800DE114 &= ~1;
    }
    if (KEY(PAD_B) || KEY(PAD_A)) {
        switch (D_8018D4E4) {
        case 0:
            break;
        case '<':
            func_800072C0(101, 4, 0.375f, 30000, 0);
            D_800DE2D4--;
            if (D_800DE2D4 < 0) {
                D_800DE2D4 = 0;
            }
            break;
        case '>':
            func_800072C0(101, 4, 0.375f, 30000, 0);
            D_800DE2D4++;
            if (D_800DE2D4 >= D_8018D4FC) {
                D_800DE2D4 = D_8018D4FC - 1;
            }
            break;
        case '@':
            done = 1;
            break;
        default:
            func_800072C0(101, 4, 0.375f, 30000, 0);
            D_800DE2D8[D_800DE2D4] = D_8018D4E4;
            D_800DE2D4++;
            if (D_800DE2D4 >= D_8018D4FC) {
                if (D_8018D4C8) {
                    done = 1;
                } else {
                    D_800DE2D4 = D_8018D4FC - 1;
                }
            }
            break;
        }
        result = 1;
    }
    if (KEY(PAD_START) || done) {
        func_800072C0(99, 6, 0.375f, 26000, 0);
        func_800072C0(101, 6, 0.375f, 26000, 0);
        D_800DE2D8[D_8018D4FC] = 0;
        for (i = D_8018D4FC; i >= 0 && (D_800DE2D8[i] == 0 || D_800DE2D8[i] == ' '); i--) {
            D_800DE2D8[i] = 0;
        }
        D_800DE294 = 0;
        result = 2;
    }
    return result;
}

/* Draws the page of the menu that is open: 0 title, 2 levels, 3 save slots, 4 options.
   Text goes through the sprites 50 and up, pictures through 30 to 49. */
void func_80036FFC(void)
{
    /* guess: which value has a variable of its own and which ones share one. upper, lower, limit, light,
       rest and shift change no instruction, but the frame has room for them. */
    static int D_800DE30C = 0;
    static float D_800DE310 = -10000.0f;    /* angles that the title page starts with */
    static float D_800DE314 = -10000.0f;
    int red;
    int green;
    int blue;                   /* also the difficulty of a slot and the letter of a name */
    int alpha;
    int page;
    int i;
    int x;
    int top;
    int row;
    int entry;                  /* sprite of a line of text */
    int upper;
    int lower;
    int y;
    int previous;
    double limit;               /* the list scrolls no further in one frame */
    int shade;                  /* used before it is set, as in the original */
    int distance;
    int shift;
    char line[256];
    char text[256];
    float step;
    Node *model;
    Node *part;
    struct DrawNode *root;
    int opened;
    int time;                   /* also the lives and the points */
    int rest;

    opened = 0;
    func_800094CC(33, 4);
    if ((STICK_Y > 0.45 || -STICK_Y > 0.45) && (STICK_Y > STICK_X || -STICK_Y > STICK_X)) {
        D_800DE2AC += D_80190068 * 8.0 * STICK_Y;
    } else {
        D_800DE2AC = 0;
    }
    for (i = 0; i < 80; i++) {
        func_800093DC(i, -1000, -1000);
    }

    step = D_80190068;
    if (step > 0.05) {
        step = 0.05f;
    }
    if (D_800DE2B8 >= 0) {
        if (D_800DE2B4 >= 0) {
            if (D_800DE2A4 > 0.0) {
                D_800DE2A4 -= 2 * step;
            }
            if (D_800DE2A4 <= 0.0) {
                D_800DE2A4 = 0;
                D_800DE2B4 = -1;
                opened = 1;
                D_800DE2CC = 0;
            }
        } else {
            if (D_800DE2A4 < 1.0) {
                D_800DE2A4 += 2 * step;
            }
            if (D_800DE2A4 >= 1.0) {
                D_800DE2B4 = D_800DE2B8;
                D_800DE2B8 = -1;
                D_800DE2A4 = 1.0f;
            }
        }
    }
    if (D_800DE2A8 > 0.0) {
        D_800DE2A8 -= D_80190068;
    }
    if (D_800DE2A8 < 0.0) {
        D_800DE2A8 = 0;
    }
    page = D_800DE2B4;
    if (page < 0) {
        page = D_800DE2B8;
    }

    model = 0;
    part = 0;
    root = func_800BAFF0();
    if (root) {
        model = func_80011508((Node *)root, 0);
    }
    if (model) {
        part = func_80011508(model, 0);
    }
    if (model && part) {
        Mat4 matrix;
        Vec3 position;
        float t;
        Vec3 ambient;
        Vec3 diffuse;
        Vec3 direction;

        if (D_800DE2CC == 0.0) {
            D_800DE2CC = RANDOM() * 360.0f;
            if (RANDOM() < 0.5) {
                D_800DE2CC = -D_800DE2CC;
            }
            D_800DE2D0 = RANDOM() * 30.0 + 15.0;
            if (RANDOM() < 0.5) {
                D_800DE2D0 = -D_800DE2D0;
            }
            D_800DE30C = 1;
        }
        vec3Set(position, 0, 120.0f, 0);
        if (page == 0) {
            if (opened || D_800DE310 < -5000.0f) {
                D_800DE310 = RANDOM() * 1440.0f + -720.0f;
                D_800DE314 = RANDOM() * 120.0f + -60.0f;
                if (D_800DE310 >= 0 && D_800DE310 < 360.0f) {
                    D_800DE310 = 360.0f;
                }
                if (D_800DE310 <= 0 && D_800DE310 > -360.0f) {
                    D_800DE310 = -360.0f;
                }
            }
            t = D_800DE144 / 5.0;
            if (t < 0) {
                t = 0;
            }
            if (t > 1.0f) {
                t = 1.0f;
            }
            t = 1.0f - t;
            vec3Set(position, 0, 135.0f - 125.0f * t, 7.0f);
            D_800DE2D0 = D_800DE310 * t + -45.0f;
            D_800DE2CC = D_800DE314 * t;
            if (opened) {
                ambient[0] = 0;
                ambient[1] = 0;
                ambient[2] = 0;
                diffuse[0] = 0;
                diffuse[1] = 0;
                diffuse[2] = 0;
                direction[0] = 1.0f;
                direction[1] = 0;
                direction[2] = 1.0f;
            } else {
                ambient[0] = 255.0f;
                ambient[1] = 170.0f;
                ambient[2] = 0;
                diffuse[0] = 0;
                diffuse[1] = 0;
                diffuse[2] = 0;
                direction[0] = 1.0f;
                direction[1] = 0;
                direction[2] = 1.0f;
            }
            t = D_800DE144 - 5.0 + 0.5;
            t *= 2;
            if (t < 0) {
                t = 0;
            }
            if (t > 1.0f) {
                t = 1.0f;
            }
            t = 1.0f - t;
            vec3Scale(ambient, t, ambient);
            func_800BBBE4(1, ambient, diffuse, direction);
        }
        func_80010F10(matrix);
        func_80010EC0(matrix, D_800DE2D0, 1.0f, 0, 0, matrix);
        func_80010EC0(matrix, D_800DE2CC, 0, 0, 1.0f, matrix);
        vec3Copy(matrix[3], position);
        func_80011378(model, matrix);
        func_800114E8(part, D_800DE30C);
        func_800BAFFC(40.0f, -1.0f, 10.0f, 200.0f);
    }

    switch (page) {
    case 0: {
        float before;
        double light;
        int found;

        if (opened) {
            D_800DE144 = 0;
        }
        before = D_800DE144;
        D_800DE144 += D_80190068;
        if (before < 5.0 && D_800DE144 >= 5.0) {
            func_800072C0(15, 4, 0.1f, 32700, 0);
            func_800072C0(15, 4, 0.12f, 32700, 0);
            func_800072C0(15, 4, 0.13f, 32700, 0);
            func_800072C0(15, 4, 0.14f, 32700, 0);
        }
        if (part) {
            func_800114E8(part, -2);
        }
        if (part && D_800DE144 < 5.1) {
            func_800114E8(part, 0);
        }
        D_800DE2B0 += step;
        if (D_800DE2B0 > 45.0 || (D_800D5BAC && D_800DE2B0 > 22.5)) {
            D_800DE310 = D_800DE314 = -10000.0f;
            D_800DE110 = D_800DE13C[D_800DE138];
            if (D_800DE110 != 0) {
                D_800DE134 = 30.0f;
            }
            D_800DE138++;
            D_800DE138 %= sizeof(D_800DE13C);
            D_800DDE20 = 5;
            D_8018D2C0 = 1;
            D_800DE2B0 = 0;
        }
        if (D_8018D2C8.data.slot != 0 && D_8018D2C8.data.slot != 1 && D_8018D2C8.data.slot != 2
                && D_8018D2C8.data.slot != 3) {
            D_8018D2C8.data.slot = 0;
        }
        D_8018D4E6 = D_8018D2C8.data.slot;

        red = 255;
        green = 255;
        blue = 255;
        alpha = 255;
        if (D_800DE144 < 5.0) {
            alpha = 0;
        }
        light = (D_800DE144 - 5.0) / 2.0;
        red = red * light;
        green = green * light;
        blue = blue * light;
        if (red < 0) {
            red = 0;
        }
        if (red > 255) {
            red = 255;
        }
        if (green < 0) {
            green = 0;
        }
        if (green > 255) {
            green = 255;
        }
        if (blue < 0) {
            blue = 0;
        }
        if (blue > 255) {
            blue = 255;
        }
        if (alpha < 0) {
            alpha = 0;
        }
        if (alpha > 255) {
            alpha = 255;
        }
        func_800093DC(31, 16, 70);
        func_8000948C(31, red, green, blue, alpha);

        red = green = D_800DE2A4 * 255.0;
        blue = 255;
        alpha = (D_800DE2A4 / 2.0 + 0.5) * 255.0;
        if (red < 0) {
            red = 0;
        }
        if (red > 255) {
            red = 255;
        }
        if (green < 0) {
            green = 0;
        }
        if (green > 255) {
            green = 255;
        }
        if (blue < 0) {
            blue = 0;
        }
        if (blue > 255) {
            blue = 255;
        }
        if (alpha < 0) {
            alpha = 0;
        }
        if (alpha > 255) {
            alpha = 255;
        }
        func_800093DC(30, 32, 32);
        func_8000948C(30, red, green, blue, alpha);
        found = 0;
        if (D_800DE2DC && STICK_X > 0.5 && STICK_Y > 0.5) {
            func_800093DC(36, 16, 40);
            found = 1;
        }
        if (D_800D5BAC == 0 && !found && D_800DE2A4 >= 0.95 && D_800DE144 > 6.0) {
            func_800093DC(51, 160, 180);
            func_8000948C(51, RANDOM() * 55.0f + 200.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 55.0f + 200.0f, 255);
            func_80009528(51, D_800D464C);
        }
        break;
    }
    case 3:
        if (!D_800DE2C8) {
            D_800DE2B0 += step;
            if (D_800DE2B0 > 60.0) {
                D_800DE2C0 = -1;
                D_800DE2B8 = 0;
                D_800DE2CC = 0;
                D_800DE2B0 = 0;
            }
        }
        if (opened) {
            D_8018D4E6 = D_8018D2C8.data.slot;
        }
        alpha = D_800DE2A4 * 255.0;
        if (!D_800DE2C8) {
            func_800093DC(50, 160, 50);
            func_8000948C(50, 127, 110, 64, alpha);
            func_80009528(50, "~s~c");
        } else {
            D_8018D4E5 = 0;
        }
        y = 48;
        for (i = 0; i < 8 && i != SLOT_COUNT; i++) {
            SET_COLOR(18, 63, 60, D_800DE2A4 * 255.0);
            func_800BFFF0(text, "~~%s", D_8018D2C8.data.slots[i].name);
            func_800BFFF0(line, "~~%s", text);
            if (!D_800DE2C8) {
                if (i == D_8018D4E6) {
                    switch (D_800DE2C4) {
                    case 0:
                        SET_COLOR(72, 254, RANDOM() * 240.0f, (RANDOM() / 2.0 + 0.5) * (255.0 * D_800DE2A4));
                        func_800BFFF0(line, "~c");
                        break;
                    case 1:
                        SET_COLOR(36, 127, 120, D_800DE2A4 * 255.0);
                        func_800BFFF0(text, "%s", D_8018D2C8.data.slots[i].name);
                        func_800BFFF0(line, "~c");
                        break;
                    }
                    if (D_800DE2C0 >= 0) {
                        red = 24;
                        green = 254;
                        blue = 24;
                        alpha = D_800DE2A4 * 255.0;
                    }
                    if (D_800DE2C0 == 3) {
                        SET_COLOR(RANDOM() * 254.0f, 24, 24, D_800DE2A4 * 255.0);
                    }
                    shade = shade * D_800DE2A4;
                }
                func_800093DC(i + 51, 44, y);
                func_80009528(i + 51, text);
                func_8000948C(i + 51, red, green, blue, alpha);
                upper = y - 3;
                lower = y + 13;
                func_80007750(32, upper, 192, lower, red, green, blue, alpha);
                func_80007750(224, upper, 288, lower, red, green, blue, alpha);
                blue = D_8018D2C8.data.slots[i].unk1;
                if (blue > 0) {
                    if (i != D_8018D4E6) {
                        if (blue == 1) {
                            func_8000948C(i + 70, 0, 128, 0, D_800DE2A4 * 255.0);
                        }
                        if (blue == 2) {
                            func_8000948C(i + 70, 128, 128, 0, D_800DE2A4 * 255.0);
                        }
                        if (blue == 3) {
                            func_8000948C(i + 70, 128, 0, 0, D_800DE2A4 * 255.0);
                        }
                        if (blue == 4) {
                            func_8000948C(i + 70, 128, 128, 128, D_800DE2A4 * 255.0);
                        }
                    } else {
                        if (blue == 1) {
                            func_8000948C(i + 70, 32, RANDOM() * 127.0f + 128.0f, 32, D_800DE2A4 * 255.0);
                        }
                        if (blue == 2) {
                            func_8000948C(i + 70, RANDOM() * 127.0f + 128.0f, RANDOM() * 127.0f + 128.0f, 0,
                                    D_800DE2A4 * 255.0);
                        }
                        if (blue == 3) {
                            func_8000948C(i + 70, RANDOM() * 127.0f + 128.0f, 32, 32, D_800DE2A4 * 255.0);
                        }
                        if (blue == 4) {
                            func_8000948C(i + 70, RANDOM() * 127.0f + 128.0f, RANDOM() * 127.0f + 128.0f,
                                    RANDOM() * 127.0f + 128.0f, D_800DE2A4 * 255.0);
                        }
                    }
                    func_800BFFF0(line, "~s%s", D_800DE178[blue]);
                    func_80009528(i + 70, line);
                    func_800093DC(i + 70, 256, y);
                    if (i == D_8018D4E6 && D_800DE2C4 == 1) {
                        func_80009528(69, "~r^");
                        func_8000948C(69, 36, 127, 120, D_800DE2A4 * 255.0);
                        func_800093DC(69, 288, y);
                    }
                }
            }
            y += 28;
        }

        if (!D_800DE2C8) {
            alpha = D_800DE2A4 * 255.0;
            green = 80;
            func_80007750(64, 174, 256, 190, 40, 80, 40, alpha);
            if (D_800DE2C0 >= 0) {
                green = 255;
            }
            func_80007750(48, 161, 272, 161, 40, green, 40, alpha);
            func_80007750(112, 203, 208, 203, 40, green, 40, alpha);

            red = 50;
            green = 100;
            blue = 50;
            alpha = D_800DE2A4 * 255.0;
            if (D_800DE2C0 == 0) {
                red = RANDOM() * 255.0f;
                green = RANDOM() * 255.0f;
                blue = RANDOM() * 255.0f;
                alpha = D_800DE2A4 * 255.0;
            }
            func_80009528(76, D_800D4258);
            func_800093DC(76, 96, 177);
            func_8000948C(76, red, green, blue, alpha);

            red = 50;
            green = 100;
            blue = 50;
            alpha = D_800DE2A4 * 255.0;
            if (D_800DE2C0 == 1) {
                red = RANDOM() * 255.0f;
                green = RANDOM() * 255.0f;
                blue = RANDOM() * 255.0f;
                alpha = D_800DE2A4 * 255.0;
            }
            func_80009528(77, D_800D42B8);
            func_800093DC(77, 160, 177);
            func_8000948C(77, red, green, blue, alpha);

            if (D_800DE2C0 == 3) {
                red = RANDOM() * 255.0f;
                alpha = D_800DE2A4 * 255.0;
                func_80009528(78, D_800D42AC);
                func_800093DC(78, 224, 177);
                func_8000948C(78, red, 50, 50, alpha);
            } else {
                red = 50;
                green = 100;
                blue = 50;
                alpha = D_800DE2A4 * 255.0;
                if (D_800DE2C0 == 2) {
                    red = RANDOM() * 255.0f;
                    green = RANDOM() * 255.0f;
                    blue = RANDOM() * 255.0f;
                    alpha = D_800DE2A4 * 255.0;
                }
                func_80009528(78, D_800D408C);
                func_800093DC(78, 224, 177);
                func_8000948C(78, red, green, blue, alpha);
            }

            if (D_800DE2A4 >= 1.0) {
                alpha = 255;
                if (D_800DE2C0 == 3) {
                    func_800093DC(67, 160, 210);
                    func_80009528(67, D_800D4B18);
                    func_8000948C(67, 128, 100, 64, alpha * D_800DE2A4);
                } else if (D_800DE2C4 == 1) {
                    func_800093DC(67, 160, 210);
                    func_80009528(67, D_800D49E8);
                    func_8000948C(67, 128, 100, 64, alpha * D_800DE2A4);
                } else {
                    func_800093DC(67, 160, 30);
                    func_80009528(67, D_800D48FC);
                    func_8000948C(67, 128, 100, 64, alpha * D_800DE2A4);
                    func_800093DC(68, 160, 210);
                    func_80009528(68, D_800D4B4C);
                    func_8000948C(68, 128, 100, 64, alpha * D_800DE2A4);
                }
            }
        }
        if (D_800DE2C8) {
            func_80007750(64, 86, 256, 86, 64, 128, 64, 255);
            func_80007750(64, 104, 256, 104, 64, 128, 64, 255);
            alpha = D_800DE2A4 * 255.0;
            func_800BFFF0(line, "~cX");
            for (blue = 0; blue < D_8018D4FC; blue++) {
                func_8000948C(i + blue + 51, 0, 200, 0, alpha);
                if (blue == D_800DE2D4) {
                    func_8000948C(i + blue + 51, RANDOM() * 255.0f, RANDOM() * 255.0f, RANDOM() * 255.0f, 255);
                }
                func_800093DC(i + blue + 51, (320.0 - D_8018D4FC * 12.0) / 2.0 + 4.0 + blue * 12, 90);
                line[2] = D_800DE2D8[blue];
                if (line[2] == ' ' || line[2] == 0) {
                    line[2] = '.';
                }
                func_80009528(i + blue + 51, line);
            }
        }
        break;
    case 4:
        D_800DE2B0 += step;
        if (D_800DE2B0 > 120.0) {
            D_800DE2B8 = 0;
            D_800DE2CC = 0;
            D_800DE2B0 = 0;
        }
        alpha = D_800DE2A4 * 255.0;
        func_80007750(64, 48, 256, 64, 64, 128, 64, alpha);
        func_80007750(64, 65, 256, 165, 64, 128, 64, alpha);
        for (i = 0; i < MENU_OPTION_ROWS && *D_800DE158[i] != 0; i++) {
            if (i == D_800DE150) {
                func_8000948C(i * 2 + 51, 200, 255, 200, alpha);
            } else {
                func_8000948C(i * 2 + 51, 64, 128, 64, alpha);
            }
            func_800093DC(i * 2 + 51, D_800DE264[i].x, D_800DE264[i].y);
            func_80009528(i * 2 + 51, D_800DE158[i]);
            if (i == D_800DE150) {
                func_8000948C(i * 2 + 52, RANDOM() * 255.0f, RANDOM() * 255.0f, RANDOM() * 255.0f, alpha);
            } else {
                func_8000948C(i * 2 + 52, 64, 128, 64, alpha);
            }
            func_800093DC(i * 2 + 52, D_800DE264[i].x + 110, D_800DE264[i].y);
            if (i == 0) {
                func_80009528(i * 2 + 52, D_800DE18C[D_800DE1E4[i][0]]);
            } else {
                shift = (i & 1) << 2;
                func_80009528(i * 2 + 52, D_800DE18C[D_800DE1E4[i][OPTION(i / 2, shift)]]);
            }
        }
        break;
    case 2: {
        int hours;
        int minutes;
        int seconds;
        int total;
        int reached;
        int finished;
        float visible;

        D_800DE2B0 += step;
        if (D_800DE2B0 > 120.0) {
            D_800DE2B8 = 0;
            D_800DE2CC = 0;
            D_800DE2B0 = 0;
        }
        if (part) {
            func_800114E8(part, -2);
        }
        if (opened) {
            if (D_80113100.difficulty == 1) {
                D_800E2330 = 4;
            }
            if (D_80113100.difficulty == 2) {
                D_800E2330 = 3;
            }
            if (D_80113100.difficulty == 3) {
                D_800E2330 = 2;
            }
            SLOT.unk1D[0] = D_800E2330;
        }

        previous = D_800DE29C;
        D_800DE2A0 = -D_800DE298 * 130;
        D_800DE29C = (D_800DE29C + D_800DE2A0) / 2;
        if (D_800DE29C == D_800DE2A0 - 1) {
            D_800DE29C = D_800DE2A0;
        }
        if (D_800DE29C == D_800DE2A0 + 1) {
            D_800DE29C = D_800DE2A0;
        }
        limit = 400.0 * D_80190068;
        if (D_800DE29C - previous > limit) {
            D_800DE29C = previous + limit;
        }
        if (previous - D_800DE29C > limit) {
            D_800DE29C = previous - limit;
        }
        if (D_800DE29C > D_800DE2A0 + 240) {
            D_800DE29C = D_800DE2A0 + 240;
        }
        if (D_800DE29C < D_800DE2A0 - 240) {
            D_800DE29C = D_800DE2A0 - 240;
        }

        /* the frame around the chosen level */
        alpha = (RANDOM() * 0.4 + 0.6) * 255;
        alpha = alpha * D_800DE2A4;
        x = D_800DE148 - 5;
        top = D_800DE29C + D_800DE14C + D_800DE298 * 130 - 4;
        if (D_800DE298 < 0 || D_800DE298 >= LEVEL_COUNT) {
            func_800093DC(32, -1000, 0);
            func_800093DC(33, -1000, 0);
            func_800093DC(34, -1000, 0);
            func_800093DC(35, -1000, 0);
        }
        func_800093DC(32, x, top);
        func_800093DC(33, x, top + 125);
        func_800093DC(34, x, top + 3);
        func_800093DC(35, x + 167, top + 3);
        func_8000948C(32, 255, 190, 0, alpha);
        func_8000948C(33, 255, 190, 0, alpha);
        func_8000948C(34, 255, 190, 0, alpha);
        func_8000948C(35, 255, 190, 0, alpha);

        if (D_800DE29C == D_800DE2A0) {
            if (D_800DE298 >= LEVEL_COUNT || D_800DE298 < 0) {
                func_800093DC(50, x + 80.0 + 5, top + 60.0);
            } else {
                func_800093DC(50, x + 80.0 + 5, top + 96.0);
            }
            func_8000948C(50, 255, 190, 0, alpha);
            switch (D_800DE298) {
            case -1:
                func_80009528(50, D_800D4680);
                break;
            case 0:
                func_80009528(50, D_800D4450);
                break;
            case 1:
                func_80009528(50, D_800D44D0);
                break;
            case 2:
                func_80009528(50, D_800D4744);
                break;
            case 3:
                func_80009528(50, D_800D461C);
                break;
            case 4:
                func_80009528(50, D_800D4504);
                break;
            case 5:
                func_80009528(50, D_800D45F4);
                break;
            case 6:
                func_80009528(50, D_800D456C);
                break;
            case 7:
                func_80009528(50, D_800D4698);
                break;
            case 8:
                func_80009528(50, D_800D4784);
                break;
            case 9:
                func_80009528(50, D_800D46B4);
                break;
            case 10:
                func_80009528(50, D_800D4680);
                break;
            }
            if (D_800DE298 >= 0 && D_800DE298 < LEVEL_COUNT) {
                D_800DE110 = D_800DE118[D_800DE298];
                if (!func_80035D98(D_800DE298)) {
                    func_800093DC(51, x + 80.0 + 5, top + 24.0);
                    func_8000948C(51, 255, 127.0f * D_800DE2A8 + 128.0f, 127.0f * D_800DE2A8 + 128.0f,
                            255.0f * D_800DE2A4);
                    func_80009528(51, D_800D441C);
                }
            }
        }

        func_800BFFF0(line, "%s %s", D_800D4264, SLOT.name);
        func_800093DC(52, 160, 30);
        func_8000948C(52, 0, 255, 255, 255.0f * D_800DE2A4);
        func_80009528(52, line);
        func_800BFFF0(line, "~c____________________________________________________", SLOT.name);
        func_800093DC(53, 160, 20);
        func_8000948C(53, 0, 160, 200, 255.0f * D_800DE2A4);
        func_80009528(53, line);
        func_800BFFF0(line, "~c___________________________________", SLOT.name);
        func_800093DC(54, 160, 40);
        func_8000948C(54, 0, 160, 200, 255.0f * D_800DE2A4);
        func_80009528(54, line);

        if (D_800D5B30) {
            func_800BFFF0(text, D_800D421C);
        } else if (D_80113100.difficulty == 1) {
            func_800BFFF0(text, D_800D40AC);
        } else if (D_80113100.difficulty == 2) {
            func_800BFFF0(text, D_800D4238);
        } else if (D_80113100.difficulty == 3) {
            func_800BFFF0(text, D_800D4214);
        }
        func_800BFFF0(line, "%s %s", D_800D4094, &text[2]);
        func_800093DC(55, 120, 200);
        func_8000948C(55, 255, 255, 0, 255.0f * D_800DE2A4);
        func_80009528(55, line);

        /* what the slot has reached in the level */
        reached = 0;
        finished = 0;
        entry = 56;
        row = D_800DE14C + 14;
        if (D_800DE298 >= 0 && D_800DE298 < LEVEL_COUNT && D_800DE29C == D_800DE2A0) {
            if (D_800DE298 == 0 || SLOT.unk5A[D_800DE298 - 1] > 0) {
                reached = 1;
            }
            if (SLOT.unk5A[D_800DE298] > 0) {
                finished = 1;
            }
        }
        if (reached) {
            time = SLOT.unk1D[D_800DE298];
        } else {
            time = -1;
        }
        func_800093DC(entry, 250, row);
        func_8000948C(entry, 64, 128, 128, 255.0f * D_800DE2A4);
        func_800BFFF0(line, D_800D45B8);
        func_80009528(entry, line);
        entry++;
        func_800093DC(entry, 266, row);
        func_8000948C(entry, 0, 255, 0, 255.0f * D_800DE2A4);
        if (time >= 0) {
            func_800BFFF0(line, "~o~c%d", time + 1);
        } else {
            func_800BFFF0(line, "~o~c-");
        }
        func_80009528(entry, line);
        row += 25;
        entry++;

        if (finished) {
            time = SLOT.unk5A[D_800DE298];
            hours = time / 3600;
            rest = (time - hours * 3600) / 60;
            minutes = rest % 60;
            seconds = (time - rest * 60 - hours * 3600) % 60;
        } else {
            time = -1;
        }
        func_800093DC(entry, 250, row);
        func_8000948C(entry, 64, 128, 128, 255.0f * D_800DE2A4);
        func_80009528(entry, D_800D4464);
        entry++;
        row += 15;
        func_800093DC(entry, 250, row);
        func_8000948C(entry, 0, 255, 0, 255.0f * D_800DE2A4);
        if (time > 64800) {
            func_800BFFF0(line, D_800D4798);
        } else if (time < 0) {
            func_800BFFF0(line, "~o~c- - - -");
        } else {
            func_800BFFF0(line, "~o~c%d:%d%d:%d%d", hours, minutes / 10, minutes % 10, seconds / 10, seconds % 10);
        }
        func_80009528(entry, line);
        row += 25;
        entry++;

        if (finished) {
            time = SLOT.unk6E[D_800DE298];
            total = D_800DE128[D_800DE298];
        } else {
            time = -1;
        }
        func_800093DC(entry, 250, row);
        func_8000948C(entry, 64, 128, 128, 255.0f * D_800DE2A4);
        func_80009528(entry, D_800D449C);
        entry++;
        row += 15;
        func_800093DC(entry, 250, row);
        func_8000948C(entry, 0, 255, 0, 255.0f * D_800DE2A4);
        if (time < 0) {
            func_800BFFF0(line, "~o~c- - - -");
        } else {
            func_800BFFF0(line, "~o~c%d %s %d", time, D_800D4060, total);
        }
        func_80009528(entry, line);

        /* the pictures of the levels */
        for (i = 0; i < LEVEL_COUNT; i++) {
            x = D_800DE148;
            top = D_800DE29C + D_800DE14C + i * 130;
            if (x >= -159 && x < 320 && top >= -119 && top < 240) {
                distance = top - D_800DE14C;
                visible = 120 - (distance < 0 ? -distance : distance);
                if (visible < 0) {
                    visible = 0;
                }
                visible /= 120.0f;
                func_800093DC(i + 40, x, top);
                if (i == D_800DE298 && D_800DE29C == D_800DE2A0) {
                    func_8000948C(i + 40, 255, 255, 255, 255.0f * D_800DE2A4);
                } else if (D_800DE29C == D_800DE2A0) {
                    func_8000948C(i + 40, 255, 255, 255, 0 * D_800DE2A4);
                } else {
                    func_8000948C(i + 40, 255, 255, 255, 95.0f * D_800DE2A4);
                }
                /* replaces the colour that was just set */
                func_8000948C(i + 40, 255, 255, 255, 255.0f * visible);
            }
        }
        break;
    }
    }
}

/* Each option takes four bits. Even lines occupy the low half of the byte. */
#define OPTION_SHIFT ((line & 1) * 4)
#define OPTION_OF_LINE (((signed char)SLOT.unk14[part] >> OPTION_SHIFT) & 0xF)
#define SET_OPTION(value) \
    SLOT.unk14[part] = ((signed char)SLOT.unk14[part] & (0xF0 >> OPTION_SHIFT)) | (((value) & 0xF) << OPTION_SHIFT)

/* Pages 0, 2, 3 and 4 handle the title, levels, save slots and options. */
void func_8003B95C(void)
{
    static int D_800DE318 = 0;  /* a key was used and must be released first */
    int page;
    int result;
    int i;
    int visible;
    int part;
    int step;
    int flags;
    int difficulty;
    int start;
    int select;
    int line;

    func_80017B50(&flags);
    if (!(KEY(PAD_UP) || KEY(PAD_DOWN) || KEY(PAD_LEFT) || KEY(PAD_RIGHT) || KEY(PAD_A) || KEY(PAD_B)
          || KEY(PAD_Z) || KEY(PAD_START)
          || ((STICK_X > 0.2 || -STICK_X > 0.2) && D_800DE2C8 == 0)
          || D_800DE2AC > 1.0 || D_800DE2AC < -1.0)) {
        D_800DE318 = 0;
    } else {
        D_800DE2B0 = 0.0f;
    }
    start = KEY(PAD_START);
    select = KEY(PAD_A) || KEY(PAD_B);
    if (D_800DE2B8 >= 0) {
        start = 0;
        select = 0;
    }
    if (D_800DE318 == 0) {
        page = D_800DE2B4;
        if (page < 0) {
            page = D_800DE2B8;
        }
        switch (page) {
        case 0:
            if (start || select) {
                D_800DE318 = 1;
                D_800DE2B8 = 3;
                D_800DE2CC = 0.0f;
                MENU_CLICK();
            }
            break;
        case 3:
            if (D_800DE2C8) {
                result = func_80036A00();
                if (result > 0) {
                    D_800DE318 = 1;
                }
                if (result == 2) {
                    D_8018D4E8[14] = 0;
                    visible = 0;
                    for (i = 0; D_8018D4E8[i] != 0; i++) {
                        if (D_8018D4E8[i] != ' ') {
                            visible = 1;
                        }
                    }
                    D_8018D500 = visible;
                    if (visible) {
                        func_800BFFF0((char *)D_8018D2C8.data.slots[D_8018D4FA].name, (char *)D_8018D4E8);
                        if (!(D_8018D2C8.data.slots[D_8018D4FA].unk3 & SLOT_USED)) {
                            SLOT.unk1 = 2;
                            D_800DE2C4 = 1;
                            func_80013ED8(D_8018D2C8.data.slot);
                        }
                        D_8018D2C8.data.slots[D_8018D4FA].unk3 |= SLOT_USED;
                        SLOT.check++;
                        SLOT.checkInverse = ~SLOT.check;
                        func_80014230();
                    }
                    D_800DE2C8 = 0;
                    D_800DE294 = 0;
                    D_800DE2D8 = 0;
                }
                break;
            }
            if (D_800DE318 == 0 && (KEY(PAD_R) || KEY(PAD_L) || KEY(PAD_Z)) && D_8018D4E6 < 4
                && D_800DE2C4 == 0 && D_800DE2C0 < 0) {
                D_800DE2C0 = 0;
                D_800DE318 = 1;
            }
            if (D_800DE2C0 >= 0) {
                if ((KEY(PAD_UP) || KEY(PAD_DOWN) || D_800DE2AC > 1.0 || D_800DE2AC < -1.0)
                    && D_800DE318 == 0) {
                    D_800DE2C0 = -1;
                    D_800DE318 = 1;
                    MENU_CLICK();
                }
                if ((KEY(PAD_LEFT) || KEY(PAD_LEFT) /* tested twice in the original */ || STICK_X < -0.3) && D_800DE318 == 0) {
                    D_800DE2C0--;
                    D_800DE318 = 1;
                    if (D_800DE2C0 < 0) {
                        D_800DE2C0 = 2;
                    }
                    MENU_CLICK();
                }
                if ((KEY(PAD_RIGHT) || STICK_X > 0.3) && D_800DE318 == 0) {
                    D_800DE2C0++;
                    D_800DE318 = 1;
                    if (D_800DE2C0 > 2) {
                        D_800DE2C0 = 0;
                    }
                    MENU_CLICK();
                }
                if ((start || select) && D_800DE318 == 0) {
                    switch (D_800DE2C0) {
                    default:
                        D_800DE318 = 1;
                        break;
                    case 0:
                        D_800DE2B8 = 4;
                        D_800DE318 = 1;
                        break;
                    case 1:
                        D_800DE2C8 = 1;
                        D_8018D4C8 = 0;
                        D_8018D4FA = D_8018D4E6;
                        func_80036188(15, D_8018D4E8);
                        if (D_8018D2C8.data.slots[D_8018D4FA].unk3 & SLOT_USED) {
                            func_800BFFF0((char *)D_8018D4E8, (char *)D_8018D2C8.data.slots[D_8018D4FA].name);
                        } else {
                            func_800BFFF0((char *)D_8018D4E8, "              ");
                        }
                        D_8018D2C8.data.slots[D_8018D4FA].unk3 |= SLOT_USED;
                        D_800DE114 |= 1;
                        D_800DE2C0 = -1;
                        D_800DE318 = 1;
                        break;
                    case 2:
                        D_800DE2C0 = 3;
                        D_800DE318 = 1;
                        break;
                    case 3:
                        func_80013F84(D_8018D4E6);
                        func_80014230();
                        D_800DE2C0 = -1;
                        D_800DE318 = 1;
                        break;
                    }
                    MENU_CLICK();
                }
            }
            if ((start || select) && D_800DE318 == 0) {
                if (D_8018D4E6 < 4) {
                    switch (D_800DE2C4) {
                    default:
                        D_800DE318 = 1;
                        break;
                    case 1:
                        difficulty = SLOT.unk1;
                        if (difficulty >= 4) {
                            difficulty = 3;
                            D_800D5B30 = 1;
                        } else {
                            D_800D5B30 = 0;
                        }
                        D_80113100.difficulty = difficulty;
                        func_80035F74();
                        D_800DE2B8 = 2;
                        D_800DE298 = SLOT.unk2;
                        D_800DE2C4 = 0;
                        SLOT.check++;
                        SLOT.checkInverse = ~SLOT.check;
                        func_80014230();
                        D_800DE318 = 1; break;
                    case 0:
                        if (SLOT.unk1 == 0) {
                            if (SLOT.unk3 & SLOT_USED) {
                                SLOT.unk1 = 2;
                                D_800DE2C4 = 1;
                                func_80013ED8(D_8018D2C8.data.slot);
                            } else {
                                D_800DE2C8 = 1;
                                D_8018D4C8 = 0;
                                D_8018D4FA = D_8018D4E6;
                                func_80036188(15, D_8018D4E8);
                                if (D_8018D2C8.data.slots[D_8018D4FA].unk3 & SLOT_USED) {
                                    func_800BFFF0((char *)D_8018D4E8, (char *)D_8018D2C8.data.slots[D_8018D4FA].name);
                                } else {
                                    func_800BFFF0((char *)D_8018D4E8, "              ");
                                }
                                D_800DE114 |= 1;
                                D_800DE2C0 = -1;
                            }
                        } else {
                            difficulty = SLOT.unk1;
                            if (difficulty >= 4) {
                                difficulty = 3;
                                D_800D5B30 = 1;
                            } else {
                                D_800D5B30 = 0;
                            }
                            D_80113100.difficulty = difficulty;
                            func_80035F74();
                            D_800DE2B8 = 2;
                            D_800DE298 = SLOT.unk2;
                            D_800DE2C4 = 0;
                            SLOT.check++;
                            SLOT.checkInverse = ~SLOT.check;
                            func_80014230();
                        }
                        D_800DE318 = 1; break;
                    }
                } else {
                    D_800DE318 = 1;
                }
            }
            if (KEY(PAD_DOWN) || D_800DE2AC < -1.0) {
                if (D_800DE2B8 < 0) {
                    if (D_800DE2C4 == 1) {
                        SLOT.unk1++;
                        if (SLOT.unk1 > 4) {
                            SLOT.unk1 = 1;
                        }
                        MENU_CLICK();
                    } else {
                        func_80035A00();
                        D_800DE2C4 = 0;
                        D_8018D4E6++;
                        if (D_8018D4E6 >= 4) {
                            D_8018D4E6 = 3;
                        } else {
                            MENU_CLICK();
                        }
                        D_8018D2C8.data.slot = D_8018D4E6;
                        func_80035A00();
                    }
                }
                D_800DE318 = 1;
            }
            if (KEY(PAD_UP) || D_800DE2AC > 1.0) {
                if (D_800DE2B8 < 0) {
                    if (D_800DE2C4 == 1) {
                        SLOT.unk1--;
                        if (SLOT.unk1 <= 0) {
                            SLOT.unk1 = 4;
                        }
                        MENU_CLICK();
                    } else {
                        func_80035A00();
                        D_800DE2C4 = 0;
                        D_8018D4E6--;
                        if (D_8018D4E6 < 0) {
                            D_8018D4E6 = 0;
                        } else {
                            MENU_CLICK();
                        }
                        D_8018D2C8.data.slot = D_8018D4E6;
                        func_80035A00();
                    }
                }
                D_800DE318 = 1;
            }
            break;
        case 4:
            if (KEY(PAD_UP) || D_800DE2AC > 1.0) {
                D_800DE150--;
                if (D_800DE150 < 0) {
                    D_800DE150 = MENU_OPTION_ROWS - 1;
                }
                MENU_CLICK();
                D_800DE318 = 1;
            }
            if (KEY(PAD_DOWN) || D_800DE2AC < -1.0) {
                D_800DE150++;
                if (D_800DE150 > MENU_OPTION_ROWS - 1) {
                    D_800DE150 = 0;
                }
                MENU_CLICK();
                D_800DE318 = 1;
            }
            if (select || KEY(PAD_LEFT) || KEY(PAD_RIGHT)
                || ((STICK_X > 0.45 || -STICK_X > 0.45) && (STICK_X > STICK_Y || -STICK_X > STICK_Y))) {
                if (select || KEY(PAD_RIGHT) || STICK_X > 0.25) {
                    step = 1;
                } else {
                    step = -1;
                }
                line = D_800DE150;
                switch (line) {
                case 0:
                    start = 1;
                    D_800DE318 = 1;
                    break;
                case 1:
                case 2:
                case 3:
                case 4:
                case 5:
                case 6:
                    part = line / 2;
                    SET_OPTION(OPTION_OF_LINE + step);
                    /* PAL reads column 15 on backward wrap before it checks the
                       nibble. This can read beyond the row, even into D_800DE264. */
                    if (D_800DE1E4[line][OPTION_OF_LINE] == OPTION_END) {
                        SET_OPTION(0);
                    }
                    if (OPTION_OF_LINE < 0 || OPTION_OF_LINE >= 15) {
                        SET_OPTION(0);
                        while (D_800DE1E4[line][OPTION_OF_LINE + 1] != OPTION_END) {
                            SET_OPTION(OPTION_OF_LINE + 1);
                        }
                    }
                    func_80035F74();
                    MENU_CLICK();
                    D_800DE318 = 1;
                    break;
                default:
                    D_800DE318 = 1;
                    break;
                }
            }
            if (start) {
                MENU_CLICK();
                func_80035F74();
                func_80014230();
                D_8018D2C8.data.checkInverse = ~++D_8018D2C8.data.check;
                D_800DE2B8 = 3;
                D_800DE2C0 = -1;
                D_800DE318 = 1;
            }
            break;
        case 2:
            if (D_800DE29C == D_800DE2A0) {
                if (KEY(PAD_UP) || STICK_Y > 0.2) {
                    D_800DE298--;
                    if (D_800DE298 < -1) {
                        D_800DE298 = -1;
                    } else {
                        func_800072C0(20, 4, 0.25f, 32000, 0);
                    }
                }
                if (KEY(PAD_DOWN) || STICK_Y < -0.2) {
                    D_800DE298++;
                    if (D_800DE298 > 10) {
                        D_800DE298 = 10;
                    } else {
                        func_800072C0(20, 4, 0.25f, 32000, 0);
                    }
                }
            }
            if (start || select) {
                if (D_800DE298 < 0 || D_800DE298 >= LEVEL_COUNT) {
                    D_800DE2B8 = 3;
                } else {
                    D_800DE110 = D_800DE118[D_800DE298];
                    if (func_80035D98(D_800DE298) == 0) {
                        D_800DE2A8 = 1.0f;
                        func_800072C0(35, 4, 0.25f, 32000, 0);
                    } else {
                        D_800E2330 = SLOT.unk1D[D_800DE298];
                        D_800DDE20 = 5;
                        D_8018D2C0 = 1.0f;
                        func_800072C0(57, 4, 0.25f, 32000, 0);
                    }
                }
                D_800DE318 = 1;
            }
            break;
        }
    }
    if (D_800DE2AC > 1.0 || D_800DE2AC < -1.0) {
        D_800DE2AC = 0.0f;
    }
}

/* Moves the pictures of a menu along their paths and draws its text. */
void func_8003CFDC(Picture *picture)
{
    short value;
    PathStep *step;
    unsigned char *text;
    float full = 1.0f;

    if (picture->menu & 1) {
        if (picture->id == 0) {
            if (D_800DDE20 == 0) {
                D_800DE2B0 = 0.0f;
                D_800DE2A4 = 0.0f;
                D_800DE144 = 0.0f;
                D_800DE2B8 = 0;
                if (D_800DE280 >= 0) {
                    D_800DE2B8 = D_800DE280;
                    D_800DE280 = -1;
                }
                D_800DE298 = SLOT.unk2;
                D_800DE2B4 = -1;
                D_800DDE30 = 1;
                D_800DDE20 = 1;
                D_8018D2C0 = full = 1.0f;
                func_800093DC(-101, 0, 0);
                func_800093DC(-102, 0, 255);
            } else if (D_800DDE20 == 1) {
                D_8018D2C0 -= D_80190068;
                if (D_8018D2C0 > 0) {
                    func_800093DC(-101, 0, 0);
                    func_800093DC(-102, 0, 255.0f * D_8018D2C0 * full);
                } else {
                    D_800DDE20 = 2;
                    func_800093DC(-101, -1000, -1000);
                    func_800093DC(-102, -1000, -1000);
                }
            } else if (D_800DDE20 == 5) {
                D_8018D2C0 -= D_80190068;
                if (D_8018D2C0 > 0) {
                    func_800093DC(-101, 0, 0);
                    func_800093DC(-102, 0, (full - D_8018D2C0) * 255.0f * full);
                } else {
                    func_800093DC(-101, 0, 0);
                    func_800093DC(-102, 0, 255);
                    D_8018D2C0 = 0;
                    D_800DDE30 = 0;
                    if (D_800DE2DC == 1) {
                        D_800E2F9C = 1;
                        func_8001ACB0(31);
                    } else {
                        func_8001ACB0(D_800DE110);
                    }
                }
            }
        }
        if (picture->menu & 2) {
            func_8000948C(picture->sprite, 255, 255, 255, 255);
        } else {
            func_8000948C(picture->sprite, 64, 64, 64, 255);
        }
        if ((picture->menu & 0x10) && picture->unk2C == 2) {
            func_80036FFC();
        }
        if (D_800DDE20 == 2 && (picture->menu & 0x10) && picture->unk2C == 2) {
            func_8003B95C();
        }
        return;
    }
    if (picture->path == 0) {
        return;
    }
    if (picture->path != 0) {
        if (picture->step < 0) {
            picture->step = 0;
            value = picture->path[picture->step].frames;
            picture->time = 0;
            if (value == PATH_REPEAT) {
                picture->step = 0;
                value = picture->path[picture->step].frames;
            }
            if (value == PATH_END) {
                picture->x = PATH_HIDE;
            } else {
                picture->frames = value;
                if (value == PATH_PLACE) {
                    step = &picture->path[picture->step];
                    picture->x = step->x;
                    picture->y = step->y;
                } else if (picture->path[picture->step].x == PATH_HIDE) {
                    picture->x = PATH_HIDE;
                } else {
                    picture->x += picture->path[picture->step].x;
                    picture->y += picture->path[picture->step].y;
                }
            }
        }
        if (picture->path[picture->step].frames != PATH_END) {
            picture->time += D_80190068;
            while (picture->time > picture->duration) {
                picture->time -= picture->duration;
                if (picture->path[picture->step].frames != PATH_END) {
                    picture->frames--;
                    if (picture->frames == 1) {
                        step = &picture->path[picture->step];
                        value = step[1].frames;
                        if (value != PATH_PLACE && step[1].x == PATH_HIDE) {
                            text = (unsigned char *)func_80009594(picture->sprite);
                            if (text != 0 && *text != 0) {
                                func_800079A0(text, 0);
                            }
                        }
                    }
                    if (picture->frames <= 0) {
                        picture->step++;
                        value = picture->path[picture->step].frames;
                        if (value == PATH_REPEAT) {
                            picture->step = 0;
                            value = picture->path[picture->step].frames;
                        }
                        if (value == PATH_END) {
                            picture->x = PATH_HIDE;
                        } else {
                            picture->frames = value;
                            if (value == PATH_PLACE) {
                                step = &picture->path[picture->step];
                                picture->x = step->x;
                                picture->y = step->y;
                            } else if ((step = &picture->path[picture->step])->x == PATH_HIDE) {
                                picture->x = PATH_HIDE;
                            } else {
                                picture->x += step->x;
                                picture->y += step->y;
                            }
                        }
                    } else if ((step = &picture->path[picture->step])->x == PATH_HIDE) {
                        picture->x = PATH_HIDE;
                    } else {
                        picture->x += step->x;
                        picture->y += step->y;
                    }
                }
            }
        }
    }
}

void func_8003D6DC(Picture *picture)
{
}

/* Puts the sprite where the picture is. */
void func_8003D6E4(Picture *picture)
{
    if (!(picture->menu & 0x20)) {
        func_800093DC(picture->sprite, picture->x, picture->y);
    }
}
