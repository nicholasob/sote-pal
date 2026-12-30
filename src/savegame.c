#include "input.h"
#include "pause.h"
#include "savegame.h"
#include "counter.h"
#include "actor.h"
#include "angles.h"
#include "camera.h"
#include "hud_state.h"
#include "human_update.h"
#include "level.h"
#include "libc/print.h"
#include "main_init.h"
#include "matrix.h"
#include "menu.h"
#include "node_matrices.h"
#include "node_state.h"
#include "object.h"
#include "racer_math.h"
#include "render.h"
#include "screen.h"
#include "sound_driver.h"
#include "transform.h"
#include "vector.h"
#include "view_setup.h"

/* guess: controller input and the save and pause menus shared a file.
 * The controller read and the pause loop start inside 16-byte blocks.
 * Keep the two separate ranges of initialized input data in pause_state.c
 * and control_layouts.c. */
#define CONTROLLER_NO_RESPONSE 8

typedef struct SlotNames {
    char *name[SLOT_COUNT];
} SlotNames;

/* guess: pause text and the save slot names were compiled together.
   Some cheat labels are rewritten in place by the debug menu. */
extern char D_800D4990[];
extern char D_800D4A68[];
extern char D_800D4AA8[];
extern char D_800D4AB0[];
extern char D_800D4AC8[];
extern char D_800D4AD4[];
extern char D_800D4B44[];
extern char D_800EA200[];
extern char D_800EA204[];
extern char D_800EA208[];
extern char D_800EA20C[];
extern char D_800EA21C[];
extern char D_800EA22C[];
extern char D_800EA23C[];
extern char D_800EA248[];
extern char D_800EA260[];
extern char D_800EA26C[];
extern char D_800EA278[];
extern char D_800EA284[];
extern char D_800EA290[];
extern char D_800EA29C[];
extern char D_800EA2AC[];
extern char D_800EA2C4[];
extern char D_800EA2D8[];
extern char D_800EA2E8[];
extern char D_800EA2F8[];
extern char D_800EA304[];
extern char D_800EA318[];
extern char D_800EA32C[];
extern char D_800EA340[];
extern char D_800EA354[];
extern char D_800EA360[];
extern char D_800EA374[];
extern char D_800EA388[];
extern char D_800EA39C[];
extern char D_800EA3B0[];
extern char D_800EA3C4[];
extern char D_800EA3DC[];
extern char D_800EA3F8[];
extern char D_800EA410[];
extern char D_800EA428[];
extern char D_800EA444[];
extern char D_800EA45C[];
extern char D_800EA480[];

/* guess: pointer to a three-character placeholder just before the two
   terminators in the string pool. No indexed routine reads this word. */
char *D_800D3F08 = D_800EA200;
char *D_800D3F0C[5] = {
    D_800D4AD4, D_800D4AB0, D_800D4AC8, D_800D4A68, D_800EA204
};
char *D_800D3F20[4] = {
    D_800D4990, D_800D4AA8, D_800D4B44, D_800EA208
};
int D_800D3F30 = 0;
int D_800D3F34 = 0;
short D_800D3F38 = 0;
char *D_800D3F3C[CHEAT_COUNT] = {
    D_800EA20C, D_800EA21C, D_800EA22C, D_800EA23C, D_800EA248, D_800EA260,
    D_800EA26C, D_800EA278, D_800EA284, D_800EA290, D_800EA29C, D_800EA2AC,
    D_800EA2C4, D_800EA2D8, D_800EA2E8, D_800EA2F8, D_800EA304, D_800EA318,
    D_800EA32C, D_800EA340, D_800EA354, D_800EA360, D_800EA374, D_800EA388,
    D_800EA39C, D_800EA3B0, D_800EA3C4, D_800EA3DC, D_800EA3F8, D_800EA410,
    D_800EA428, D_800EA444, D_800EA45C, D_800EA480
};
unsigned char D_800D3FC4[4] = { 1, 1, 0, 0 };
double D_800D3FC8 = 0.0;       /* time of the last wait */
int D_800D3FD0 = 0;            /* write every chunk, changed or not */
int D_800D3FD4[8] = { 2, 4, 6, 8, 10, 12, 14, 16 };
unsigned char D_800D3FF4[SAVE_CHUNK] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};
SlotNames D_800D4004 = { { "New Player 1", "New Player 2", "New Player 3", "New Player 4" } };
/* guess: the controller scan owns the input buffers. The fallback in
 * func_800145D4 clears the axes and buttons of a second input as well. */
int D_80114630;
unsigned short D_80114634;
ControllerStatus D_80114638[MAX_CONTROLLERS];
unsigned char D_80114648;
ControllerPad D_80114650[MAX_CONTROLLERS];
InputState D_80114668[2];

/* guess: unused input state between the second input and the save.
 * A block of 28 words also fits here. */
unsigned char D_80114698[112];
SaveFile D_80114708;            /* what the EEPROM holds */

extern double func_800B97D0(void);

/* Check the save and reset whatever is damaged. */
void func_80013A50(void)
{
    int i, j;
    int damaged;
    int terminated;
    int badName;
    int valid;
    unsigned char c;

    if (D_8018D2C8.data.version != SAVE_VERSION || D_8018D2C8.data.magic != SAVE_MAGIC
        || D_8018D2C8.data.versionEnd != SAVE_VERSION || D_8018D2C8.data.magicEnd != SAVE_MAGIC) {
        func_800140A4();
        return;
    }
    if (D_8018D2C8.data.check != (unsigned char)~D_8018D2C8.data.checkInverse) {
        func_800140A4();
        return;
    }
    for (i = 0; i < SLOT_COUNT; i++) {
        damaged = 0;
        if (D_8018D2C8.data.slots[i].check != (unsigned char)~D_8018D2C8.data.slots[i].checkInverse) {
            damaged = 1;
        }
        terminated = 0;
        badName = 0;
        for (j = 0; j < sizeof(D_8018D2C8.data.slots[i].name) && !terminated; j++) {
            c = D_8018D2C8.data.slots[i].name[j];
            valid = 0;
            if (c >= 'A' && c <= 'Z') {
                valid = 1;
            }
            if (c >= 'a' && c <= 'z') {
                valid = 1;
            }
            if (c >= '0' && c <= '9') {
                valid = 1;
            }
            if (c == ' ' || c == 0) {
                valid = 1;
            }
            if (!valid) {
                badName = 1;
            }
            if (c == 0) {
                terminated = 1;
            }
        }
        if (!terminated || badName) {
            damaged = 1;
        }
        if (D_8018D2C8.data.slots[i].unk1 & 0xF8) {
            damaged = 1;
        }
        if (D_8018D2C8.data.slots[i].unk2 & 0xC0) {
            damaged = 1;
        }
        for (j = 0; j < 5; j++) {
            if (D_8018D2C8.data.slots[i].unk18[j] & 0xF0) {
                damaged = 1;
            }
        }
        for (j = 0; j < LEVEL_COUNT; j++) {
            if (D_8018D2C8.data.slots[i].unk6E[j] & 0xF0) {
                damaged = 1;
            }
        }
        if (damaged) {
            func_80013F84(i);
        }
    }
    func_80014230();
}

/* Wait 0.02 seconds and keep the scheduler going. */
void func_80013C88(void)
{
    double delay = 0.02;

    D_800D3FC8 = func_800B97D0();
    while (func_800B97D0() < D_800D3FC8 + delay) {
        func_800192D0();
    }
    D_800D3FC8 = func_800B97D0();
}

/* Read the whole EEPROM. guess: a test, as nothing calls it and the last loop is empty. */
void func_80013D1C(void)
{
    int i, j;
    int chunk = SAVE_CHUNK;

    for (i = 0; i < SAVE_SIZE; i += chunk) {
        D_800D3FD4[0] = D_800D3FD4[1] = D_800D3FD4[2] = D_800D3FD4[3] = 0x10101010;
        func_800C0CA0(&D_8013E360, i / EEPROM_BLOCK_SIZE, (unsigned char *)D_800D3FD4, SAVE_CHUNK);
        func_80013C88();
        func_80013C88();
        func_80013C88();
        func_80013C88();
        func_80013C88();
        func_80013C88();
        for (j = 0; j < SAVE_CHUNK; j++) {
        }
    }
}

/* Fill the whole EEPROM with D_800D3FF4 and read it back. guess: a test, too. */
void func_80013E04(void)
{
    int i;
    unsigned char block;
    int chunk = SAVE_CHUNK;

    for (i = 0; i < SAVE_SIZE; i += chunk) {
        block = i / EEPROM_BLOCK_SIZE;
        func_800C0DE0(&D_8013E360, block, D_800D3FF4, SAVE_CHUNK);
        func_80013C88();
        func_800C0CA0(&D_8013E360, block, D_800D3FF4, SAVE_CHUNK);
        func_80013C88();
    }
}

/* Write everything. */
void func_80013EAC(void)
{
    D_800D3FD0 = 1;
    func_80014230();
    D_800D3FD0 = 0;
}

/* Clear the progress of a slot. */
void func_80013ED8(int slot)
{
    int i, j;

    if (slot >= 0 && slot < SLOT_COUNT) {
        D_8018D2C8.data.slots[slot].unk2 = 0;
        for (i = 0; i < LEVEL_COUNT; i++) {
            D_8018D2C8.data.slots[slot].unk1D[i] = 3;
            /* The place of the stores depends on the statement being on the line of the loop. */
            for (j = 0; j < 5; j++) D_8018D2C8.data.slots[slot].unk27[i][j] = 0;
            D_8018D2C8.data.slots[slot].unk5A[i] = 0;
            D_8018D2C8.data.slots[slot].unk6E[i] = 0;
        }
    }
}

/* Set up a slot as new. */
void func_80013F84(int slot)
{
    int i;
    char *dst;
    SlotNames names = D_800D4004;

    if (slot >= 0 && slot < SLOT_COUNT) {
        D_8018D2C8.data.slots[slot].check = SAVE_CHECK;
        D_8018D2C8.data.slots[slot].checkInverse = ~D_8018D2C8.data.slots[slot].check;
        dst = (char *)D_8018D2C8.data.slots[slot].name;
        func_800BFFF0(dst, names.name[slot]);
        for (i = 0; i < sizeof(D_800D3FC4); i++) {
            D_8018D2C8.data.slots[slot].unk14[i] = D_800D3FC4[i];
        }
        for (i = 0; i < 5; i++) {
            D_8018D2C8.data.slots[slot].unk18[i] = 0;
        }
        D_8018D2C8.data.slots[slot].unk1 = 0;
        D_8018D2C8.data.slots[slot].unk3 = 0;
        func_80013ED8(slot);
    }
}

/* Set up the whole save as new and write it. */
void func_800140A4(void)
{
    int i;

    D_8018D2C8.data.check = SAVE_CHECK;
    D_8018D2C8.data.checkInverse = ~D_8018D2C8.data.check;
    D_8018D2C8.data.magic = SAVE_MAGIC;
    D_8018D2C8.data.version = SAVE_VERSION;
    D_8018D2C8.data.magicEnd = SAVE_MAGIC;
    D_8018D2C8.data.versionEnd = SAVE_VERSION;
    D_8018D2C8.data.slot = 0;
    for (i = 0; i < SLOT_COUNT; i++) {
        func_80013F84(i);
    }
    func_80013EAC();
}

/* Load the save once. */
void func_80014124(void)
{
    static int loaded = 0;

    if (loaded == 0) {
        loaded = 1;
        func_80013C88();
        if (func_800C0F20(&D_8013E360) == 0) {
            func_800140A4();
        } else {
            func_800C0CA0(&D_8013E360, 0, D_8018D2C8.bytes, SAVE_SIZE);
            func_80013C88();
            D_80114708 = D_8018D2C8;
            func_80013A50();
            D_80114708 = D_8018D2C8;
        }
    }
}

/* Write the chunks that differ from the EEPROM and read each one back. */
void func_80014230(void)
{
    int i;
    int size;
    int j;
    int changed;
    int chunk = SAVE_CHUNK;
    int *words;
    int *stored;
    int readBack[256];          /* only the first four words are used */
    int retries;

    func_80013C88();
    if (func_800C0F20(&D_8013E360) != 0) {
        size = SAVE_SIZE;
        words = D_8018D2C8.words;
        stored = D_80114708.words;
        for (i = 0; i < size; i += chunk, words += chunk / 4, stored += chunk / 4) {
            changed = 0;
            for (j = 0; j < chunk / 4; j++) {
                if (words[j] != stored[j]) {
                    changed = 1;
                }
            }
            if (D_800D3FD0 != 0) {
                changed = 1;
            }
            if (changed) {
                func_800C0DE0(&D_8013E360, i / EEPROM_BLOCK_SIZE, (unsigned char *)words, SAVE_CHUNK);
                func_80013C88();
                if (D_800D3FD0 == 0) {
                    func_800C0CA0(&D_8013E360, i / EEPROM_BLOCK_SIZE, (unsigned char *)readBack, SAVE_CHUNK);
                    func_80013C88();
                    retries = 5;
                    for (j = 0; j < chunk / 4; j++) {
                        if (readBack[j] != words[j]) {
                            func_80013C88();
                            func_80013C88();
                            func_80013C88();
                            func_80013C88();
                            func_800C0DE0(&D_8013E360, i / EEPROM_BLOCK_SIZE, (unsigned char *)words, SAVE_CHUNK);
                            func_80013C88();
                            func_80013C88();
                            func_80013C88();
                            func_80013C88();
                            func_800C0CA0(&D_8013E360, i / EEPROM_BLOCK_SIZE, (unsigned char *)readBack, SAVE_CHUNK);
                            func_80013C88();
                            func_80013C88();
                            func_80013C88();
                            func_80013C88();
                            j = (retries-- > 0) ? 0 : j; /* after j++ word 0 is not compared again */
                        }
                    }
                }
            }
        }
        D_80114708 = D_8018D2C8;
    }
}

/* Find the first controller that answers. */
void func_80014550(void)
{
    int i;
    int found = -1;

    for (i = 0; i < MAX_CONTROLLERS && found == -1; i++) {
        if ((D_80114648 & (1 << i)) && !(D_80114638[i].error & CONTROLLER_NO_RESPONSE)) {
            found = i;
        }
    }
    D_80114630 = found;
    if (D_80114630 == -1) {
        D_800D3EE8 = 0;
    }
}

/* Read the selected controller. A failed transfer leaves the previous state intact. */
InputState *func_800145D4(void)
{
    static unsigned char alternating;
    int i;
    int buttons;

    if (D_80114630 != -1) {
        func_800C0F90(&D_8013E360);
        func_800BE6E0(&D_8013E360, 0, 1);
        func_800C1014(D_80114638);
        func_800C1040(&D_8013E360);
        func_800BE6E0(&D_8013E360, 0, 1);
        func_800C1104(D_80114650);
        if (D_80114650[D_80114630].error) {
            return D_80114668;
        }
        D_80114634 = D_80114650[D_80114630].buttons;
        D_80114668[0].stickX = D_80114650[D_80114630].stickX;
        D_80114668[0].stickY = D_80114650[D_80114630].stickY;
        D_80114668[0].mask = buttons = D_80114650[D_80114630].buttons;
        for (i = 0; i < BUTTON_COUNT; i++) {
            D_80114668[0].button[i] = ((unsigned int)buttons & (1 << i)) != 0;
        }
    } else {
        /* With no controller, two fixed bits and one alternating bit are set. */
        alternating = !alternating;
        D_80114668[0].stickX = 0;
        D_80114668[0].stickY = 0;
        D_80114668[0].mask = 0;
        for (i = 0; i < BUTTON_COUNT; i++) {
            D_80114668[0].button[i] = 0;
        }
        D_80114668[0].button[PAD_RIGHT] = 1;
        D_80114668[0].button[PAD_UP] = 1;
        if (alternating) {
            D_80114668[0].button[PAD_C_LEFT] = 1;
        }
        D_80114668[1].stickX = 0;
        D_80114668[1].stickY = 0;
        for (i = 0; i < BUTTON_COUNT; i++) {
            D_80114668[1].button[i] = 0;
        }
    }
    return D_80114668;
}

unsigned char D_800D4018 = 0;
/* guess: an unused word after the repeat delay and three bytes of
 * alignment. A zero float also fits before the start-button latch. */
int D_800D401C = 0;

#define KEY(name) D_80114668[0].button[name]
#define STICK_X ((float)D_80114668[0].stickX / 100.0)
#define STICK_Y ((float)D_80114668[0].stickY / 100.0)
#define DABS(x) ((x) < 0 ? -(x) : (x))

#define KIND_HUMN 0x48756D6E
#define KIND_HUMT 0x48756D54

#define OPTION_SHIFT(line) (((line) & 1) * 4)
#define OPTION_GET(line) (((signed char)SLOT.unk14[(line) / 2] >> OPTION_SHIFT(line)) & 0xF)
#define OPTION_SET(line, val) \
    SLOT.unk14[(line) / 2] = \
        ((signed char)SLOT.unk14[(line) / 2] & (0xF0 >> OPTION_SHIFT(line))) | \
        (((val) & 0xF) << OPTION_SHIFT(line))

extern unsigned char D_800D5B4C;
extern unsigned char D_800D5B58;

extern int D_800DDE34;
extern short D_800DDE40;

extern float D_800E2220;
extern float D_800E2224;
extern short D_800E2FA0;
extern int D_800E2FAC;
extern short D_800E2FD4;

extern Node D_8019BE38;

void func_800359F0(void);
void func_80088C9C(int index, int mode);
void func_800AA0E8(int index, int mode);
void func_800AA348(Actor *actor, float damage, int unk);
void func_800AB594(Actor *actor);

/*
 * Processes controller input for attract-mode skip, menu directional repeat,
 * debug node editing, the cheat menu, pause/options screens, and the
 * Wampa Stompa cheat code.
 */
void func_800147C4(void)
{
    static unsigned char D_800D4020 = 0;    /* guess: pause START latch */
    static Node *D_800D4024 = 0;            /* guess: selected debug node */
    static unsigned char D_800D4028 = 0;    /* guess: cheat menu repeat delay */
    static float D_800D402C = 0.0f;         /* guess: cheat toggle slider */
    static int D_800D4030 = 0;              /* guess: resolution mode cycle */
    Vec3 dir;
    Vec3 angles;
    Mat4 mat;
    /* guess: five locals account for 0x1C4..0x1D7 above dirStep */
    int j;
    Human *player;
    Actor *actor;
    Racer *racer;
    int v;
    int dirStep;
    int exitOptions;
    Mat4 nodeMat;
    NodeEdit edit;
    float posX, posY, posZ;
    float rotX, rotY, rotZ;
    float scale;
    int i;
    int pixels;
    int root;
    int w2, h2;
    int res[2][2];

    if (D_800D5BAC) {
        D_80114668[0].mask = 0;
        D_80114668[0].stickX = 0;
        D_80114668[0].stickY = 0;
        for (i = 0; i < BUTTON_COUNT; i++) {
            D_80114668[0].button[i] = 0;
        }
    }

    if (D_800DE134 > 0.0) {
        D_800DE134 -= D_80190068;
        if (D_800DE134 <= 0.0 || KEY(PAD_START) || KEY(PAD_UP) || KEY(PAD_DOWN)
            || KEY(PAD_LEFT) || KEY(PAD_RIGHT) || KEY(PAD_A) || KEY(PAD_B)
            || KEY(PAD_C_UP) || KEY(PAD_C_DOWN) || KEY(PAD_C_RIGHT) || KEY(PAD_C_LEFT)
            || KEY(PAD_L) || KEY(PAD_R)
            || STICK_Y > 0.1 || -STICK_Y > 0.1
            || STICK_X > 0.1 || -STICK_X > 0.1) {
            D_800DE134 = 0.0f;
            D_800DE124 = 4;
            func_8001ACB0(2);
        }
        D_80114668[0].mask = 0;
        for (j = 0; j < BUTTON_COUNT; j++) {
            D_80114668[0].button[j] = 0;
        }
    }

    D_800D3ED4[0] = 0;
    if (KEY(PAD_LEFT) || STICK_X < -0.3) {
        if (!D_800D3ED8[0]) {
            D_800D3ED4[0] = -1;
        }
        D_800D3ED8[0] = 1;
    } else if (KEY(PAD_RIGHT) || STICK_X > 0.3) {
        if (!D_800D3ED8[0]) {
            D_800D3ED4[0] = 1;
        }
        D_800D3ED8[0] = 1;
    } else {
        D_800D3ED8[0] = 0;
        D_800D3EE0[0] = 0.0f;
    }

    D_800D3ED4[1] = 0;
    if (KEY(PAD_DOWN) || STICK_Y < -0.3) {
        if (!D_800D3ED8[1]) {
            D_800D3ED4[1] = 1;
        }
        D_800D3ED8[1] = 1;
    } else if (KEY(PAD_UP) || STICK_Y > 0.3) {
        if (!D_800D3ED8[1]) {
            D_800D3ED4[1] = -1;
        }
        D_800D3ED8[1] = 1;
    } else {
        D_800D3ED8[1] = 0;
        D_800D3EE0[1] = 0.0f;
    }

    if (D_800D3EE0[0] > 0.5 || D_800D3EE0[1] > 0.5) {
        D_800D3ED8[0] = 0;
        D_800D3ED8[1] = 0;
        D_800D3EE0[0] = 0.4f;
        D_800D3EE0[1] = 0.4f;
    }
    D_800D3EE0[0] += D_80190068;
    D_800D3EE0[1] += D_80190068;

    if (D_800D5B58 == 1) {
        rotX = 0.0f;
        rotY = 0.0f;
        rotZ = 0.0f;
        scale = 1.0f;
        if (!D_800D4024) {
            D_800D4024 = &D_8019BE38;
        }
        if (D_800D4024) {
            func_800113E8(D_800D4024, nodeMat);
            posX = nodeMat[3][0];
            posY = nodeMat[3][1];
            posZ = nodeMat[3][2];
            nodeMat[3][0] = 0.0f;
            nodeMat[3][1] = 0.0f;
            nodeMat[3][2] = 0.0f;
            if (STICK_X > 0.2 || STICK_X < -0.2) {
                rotX = STICK_X * 3.0;
            }
            if (STICK_Y > 0.2 || STICK_Y < -0.2) {
                rotY = STICK_Y * -3.0;
            }
            if (KEY(PAD_L)) {
                rotZ -= 2.0;
            }
            if (KEY(PAD_R)) {
                rotZ += 2.0;
            }
            if (KEY(PAD_LEFT)) {
                posX -= 2.0;
            }
            if (KEY(PAD_RIGHT)) {
                posX += 2.0;
            }
            if (KEY(PAD_UP)) {
                posZ += 2.0;
            }
            if (KEY(PAD_DOWN)) {
                posZ -= 2.0;
            }
            if (KEY(PAD_A)) {
                posY -= 2.0;
            }
            if (KEY(PAD_B)) {
                posY += 2.0;
            }
            if (KEY(PAD_C_UP)) {
                scale += 0.1;
            }
            if (KEY(PAD_C_DOWN)) {
                scale -= 0.1;
            }
            func_80010AF8(edit.worldRotation, rotX, rotY, rotZ);
            mat4PostMultiply(nodeMat, edit.worldRotation);
            func_80010BBC(edit.scale, scale, scale, scale);
            mat4PostMultiply(nodeMat, edit.scale);
            nodeMat[3][0] = posX;
            nodeMat[3][1] = posY;
            nodeMat[3][2] = posZ;
            func_80011378(D_800D4024, nodeMat);
        }
    }

    if (D_800D3F30) {
        if (KEY(PAD_L) || KEY(PAD_Z) || KEY(PAD_LEFT)) {
            if (!D_800D4028) {
                D_800D3F38--;
                if (D_800D3F38 < 0) {
                    D_800D3F38 = CHEAT_COUNT - 1;
                }
            }
            D_800D4028 = 2;
        }
        if (KEY(PAD_R) || KEY(PAD_RIGHT)) {
            if (!D_800D4028) {
                D_800D3F38++;
                if (D_800D3F38 > CHEAT_COUNT - 1) {
                    D_800D3F38 = 0;
                }
            }
            D_800D4028 = 2;
        }
        if (KEY(PAD_A) || KEY(PAD_B) || KEY(PAD_START)) {
            if (!D_800D4028) {
                func_800264D0(0);
                D_800D3F30 = 0;
                switch (D_800D3F38) {
                case 0:
                    func_80073888(0, 3);
                    func_800AA0E8(0, 3);
                    D_800E2FD4 = 1000;
                    break;
                case 1:
                    func_80073888(0, 2);
                    func_800AA0E8(0, 2);
                    func_80088C9C(0, 1);
                    if (D_800E2FAC) {
                        D_800E2FAC = 0;
                    } else {
                        D_800E2FAC = 1;
                    }
                    break;
                case 5:
                    player = (Human *)func_800265F0(KIND_HUMN, 0);
                    func_80073C9C(player, 1000000.0f, 1, 0);
                    actor = func_800265F0(KIND_HUMT, 0);
                    func_800AA348(actor, 1000000.0f, 0);
                    break;
                case 6:
                    if (func_800265F0(KIND_HUMN, 0)) {
                        func_800756A4((Human *)func_800265F0(KIND_HUMN, 0));
                    }
                    if (func_800265F0(KIND_HUMT, 0)) {
                        func_800AB594(func_800265F0(KIND_HUMT, 0));
                    }
                    if (func_800265F0(KIND_BIKE, 0)) {
                        racer = (Racer *)func_800265F0(KIND_BIKE, 0);
                        func_80029570(racer);
                    }
                    break;
                case 7:
                    func_8001ACB0(D_8013E4E6 + 1);
                    break;
                case 8:
                    func_8001ACB0(D_8013E4E6);
                    break;
                case 9:
                    func_8001ACB0(D_8013E4E6 - 1);
                    break;
                case 2:
                    if (D_800DDCF0 == 2) {
                        D_800DDCF0 = 0;
                    } else {
                        D_800DDCF0 = 2;
                    }
                    break;
                case 3:
                    D_800E2330 = 50;
                    break;
                case 17:
                    D_800D4030 = (D_800D4030 + 1) % 5;
                    pixels = ((D_800D5C08 + 76800) / 2) & ~7;
                    root = sqrtf((float)pixels / 12.0f);
                    res[0][0] = (root * 4) & ~7;
                    res[0][1] = (root * 3) & ~3;
                    w2 = pixels / 240;
                    h2 = 240;
                    if (w2 > 640) {
                        w2 = 640;
                        h2 = pixels / 640;
                        if (h2 > 480) {
                            h2 = 480;
                        }
                    }
                    res[1][0] = w2 & ~7;
                    res[1][1] = h2 & ~3;
                    if (D_800D4030 == 0) {
                        func_8001C244(320, 240);
                    } else if (D_800D4030 == 1) {
                        func_8001C244(res[0][0], res[0][1]);
                    } else if (D_800D4030 == 2) {
                        func_8001C244(res[1][0], res[1][1]);
                    } else if (D_800D4030 == 3) {
                        func_8001C244(D_800D5C00[0], D_800D5C00[1]);
                    } else if (D_800D4030 == 4) {
                        func_8001C244(D_800D5C00[2], D_800D5C00[3]);
                    }
                    break;
                case 33:
                    D_801944E0.fieldOfView = 67.5f;
                    D_801944E0.aspect = 4.0f / 3.0f;
                    D_801944E0.fieldOfView = func_800BAE60() * D_801944E0.fieldOfView;
                    D_801944E0.aspect /= func_800BAE60();
                    D_80194608 = 0;
                    break;
                default:
                    break;
                }
            }
            D_800D4028 = 2;
        }
        if (D_800D4028 > 0) {
            D_800D4028--;
        }

        switch (D_800D3F38) {
        case 4:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800D402C += 4.0 * STICK_Y * D_80190068;
                if (D_800D402C < 0.0f) {
                    D_800D402C = 0.0f;
                }
                if (D_800D402C > 1.0f) {
                    D_800D402C = 1.0f;
                }
                D_800DDE34 = (D_800D402C > 0.5);
                func_800BFFF0(D_800D3F3C[D_800D3F38], "Villains are%s sleepy",
                              (D_800D402C > 0.5) ? "" : "n't");
            }
            break;
        case 10:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800D402C += 4.0 * STICK_Y * D_80190068;
                if (D_800D402C < 0.0f) {
                    D_800D402C = 0.0f;
                }
                if (D_800D402C > 1.0f) {
                    D_800D402C = 1.0f;
                }
                if (D_800D402C > 0.5) {
                    D_80113100.unkCF4 &= ~1;
                } else {
                    D_80113100.unkCF4 |= 1;
                }
                func_800BFFF0(D_800D3F3C[D_800D3F38], "Wall Ghost %s",
                              (D_800D402C > 0.5) ? "ON" : "OFF");
            }
            break;
        case 20:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800D402C += 4.0 * STICK_Y * D_80190068;
                if (D_800D402C < 0.0f) {
                    D_800D402C = 0.0f;
                }
                if (D_800D402C > 1.0f) {
                    D_800D402C = 1.0f;
                }
                D_800D5BD4[D_800D5BD0].dither = (D_800D402C > 0.5);
                func_800BFFF0(D_800D3F3C[D_800D3F38], "dither: %s",
                              (D_800D402C > 0.5) ? "ON" : "OFF");
            }
            break;
        case 13:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800D402C += 4.0 * STICK_Y * D_80190068;
                if (D_800D402C < 0.0f) {
                    D_800D402C = 0.0f;
                }
                if (D_800D402C > 1.0f) {
                    D_800D402C = 1.0f;
                }
                D_800D5B4C = !(D_800D402C > 0.5);
                func_800BFFF0(D_800D3F3C[D_800D3F38], "Texture %s",
                              (D_800D402C > 0.5) ? "ON" : "OFF");
            }
            break;
        case 14:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800D402C += 4.0 * STICK_Y * D_80190068;
                if (D_800D402C < 0.0f) {
                    D_800D402C = 0.0f;
                }
                if (D_800D402C > 1.0f) {
                    D_800D402C = 1.0f;
                }
                D_800D5B50 = !(D_800D402C > 0.5);
                func_800BFFF0(D_800D3F3C[D_800D3F38], " Lighting %s ",
                              (D_800D402C > 0.5) ? "ON" : "OFF");
            }
            break;
        case 15:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800D402C += 4.0 * STICK_Y * D_80190068;
                if (D_800D402C < 0.0f) {
                    D_800D402C = 0.0f;
                }
                if (D_800D402C > 1.0f) {
                    D_800D402C = 1.0f;
                }
                D_800D5B54 = !(D_800D402C > 0.5);
                func_800BFFF0(D_800D3F3C[D_800D3F38], "Fog %s",
                              (D_800D402C > 0.5) ? "ON" : "OFF");
            }
            break;
        case 16:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800D402C += 4.0 * STICK_Y * D_80190068;
                if (D_800D402C < 0.0f) {
                    D_800D402C = 0.0f;
                }
                if (D_800D402C > 1.0f) {
                    D_800D402C = 1.0f;
                }
                D_800D5BFC = (D_800D402C > 0.5);
                func_8001C2F0();
                func_800BFFF0(D_800D3F3C[D_800D3F38], "Antialiasing %s",
                              (D_800D402C > 0.5) ? "ON" : "OFF");
            }
            break;
        case 11:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800E2220 += STICK_Y * 0.1;
                if (D_800E2220 < 0.1) {
                    D_800E2220 = 0.1f;
                }
                if (D_800E2220 > 3.0) {
                    D_800E2220 = 3.0f;
                }
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "Jump Power: %.3f", D_800E2220);
            break;
        case 12:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800E2224 += STICK_Y * 0.1;
                if (D_800E2224 < 0.1) {
                    D_800E2224 = 0.1f;
                }
                if (D_800E2224 > 3.0) {
                    D_800E2224 = 3.0f;
                }
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "Gravity: %.3f", D_800E2224);
            break;
        case 18:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_801944E0.fieldOfView += STICK_Y * 10.0;
                if (D_801944E0.fieldOfView < 4.0f) {
                    D_801944E0.fieldOfView = 4.0f;
                }
                if (D_801944E0.fieldOfView > 120.0f) {
                    D_801944E0.fieldOfView = 120.0f;
                }
                D_80194608 = 0;
                func_800BAFFC(D_801944E0.fieldOfView, -1.0f, -1.0f, -1.0f);
                D_80194608 = 1;
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "vertFOV %d", (int)D_801944E0.fieldOfView);
            break;
        case 19:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_801944E0.aspect += STICK_Y;
                if (D_801944E0.aspect < 0.1) {
                    D_801944E0.aspect = 0.1f;
                }
                if (D_801944E0.aspect > 10.0) {
                    D_801944E0.aspect = 10.0f;
                }
                D_80194608 = 0;
                func_800BAFFC(-1.0f, D_801944E0.aspect, -1.0f, -1.0f);
                D_80194608 = 1;
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "aspect %.2f", D_801944E0.aspect);
            break;
        case 21:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_801944E0.far += STICK_Y * 10.0;
                if (D_801944E0.far < 10.0f) {
                    D_801944E0.far = 10.0f;
                }
                if (D_801944E0.far > 999.0f) {
                    D_801944E0.far = 999.0f;
                }
                D_80194608 = 0;
                func_800BAFFC(-1.0f, -1.0f, -1.0f, D_801944E0.far);
                D_80194608 = 1;
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "Fog Max %d", (int)D_801944E0.far);
            break;
        case 22:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800E8F58 += STICK_Y * 10.0;
                if (D_800E8F58 < 10) {
                    D_800E8F58 = 10;
                }
                if (D_800E8F58 > 996) {
                    D_800E8F58 = 996;
                }
                D_80194608 = 1;
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "Fog Thick %d", D_800E8F58);
            break;
        case 23:
        case 24:
        case 25:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_80194600[D_800D3F38 - 23] += STICK_Y * 5.0;
                if (D_80194600[D_800D3F38 - 23] < 0) {
                    D_80194600[D_800D3F38 - 23] = 0;
                }
                if (D_80194600[D_800D3F38 - 23] > 255) {
                    D_80194600[D_800D3F38 - 23] = 255;
                }
                D_800E8F50[D_800D3F38 - 23] = D_80194600[D_800D3F38 - 23];
                D_80194608 = 1;
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "Fog %s %d",
                          D_800D3F38 == 23 ? "Red" : (D_800D3F38 == 24 ? "Green" : "Blue"),
                          D_80194600[D_800D3F38 - 23]);
            break;
        case 26:
        case 27:
        case 28:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800E8F2C[D_800D3F38 - 26] += STICK_Y * 5.0;
                if (D_800E8F2C[D_800D3F38 - 26] < 0) {
                    D_800E8F2C[D_800D3F38 - 26] = 0;
                }
                if (D_800E8F2C[D_800D3F38 - 26] > 255) {
                    D_800E8F2C[D_800D3F38 - 26] = 255;
                }
                D_80194608 = 1;
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "Amb Light %s %d",
                          D_800D3F38 == 26 ? "Red" : (D_800D3F38 == 27 ? "Green" : "Blue"),
                          D_800E8F2C[D_800D3F38 - 26]);
            break;
        case 29:
        case 30:
        case 31:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                D_800E8F34[D_800D3F38 - 29] += STICK_Y * 5.0;
                if (D_800E8F34[D_800D3F38 - 29] < 0) {
                    D_800E8F34[D_800D3F38 - 29] = 0;
                }
                if (D_800E8F34[D_800D3F38 - 29] > 255) {
                    D_800E8F34[D_800D3F38 - 29] = 255;
                }
                D_80194608 = 1;
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "Dir Light %s %d",
                          D_800D3F38 == 29 ? "Red" : (D_800D3F38 == 30 ? "Green" : "Blue"),
                          D_800E8F34[D_800D3F38 - 29]);
            break;
        case 32:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1 || STICK_X > 0.1 || -STICK_X > 0.1) {
                /* Both vector calls use all twelve bytes, then the menu prints three shorts. */
                vec3Copy(dir, D_800E8F44.vector);
                vec3Normalize(dir);
                angles[0] = atan2Degrees(-dir[0], dir[1]);
                angles[1] = asinDegrees(dir[2]);
                angles[2] = 0.0f;
                if (STICK_X > 0.1 || -STICK_X > 0.1) {
                    angles[0] += D_80190068 * STICK_X * 90.0;
                }
                if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                    angles[1] += D_80190068 * STICK_Y * 90.0;
                }
                func_80010AF8(mat, angles[0], angles[1], 0.0f);
                vec3Scale(D_800E8F44.vector, 120.0f, mat[1]);
                D_80194608 = 1;
            }
            func_800BFFF0(D_800D3F3C[D_800D3F38], "Dir Light Vec %d %d %d",
                          D_800E8F44.axis[0][0], D_800E8F44.axis[0][1], D_800E8F44.axis[0][2]);
            break;
        }
    } else {
        if (func_800265E4() == 1) {
            if ((STICK_Y > 0.45 || -STICK_Y > 0.45) && (STICK_Y > STICK_X || -STICK_Y > STICK_X)) {
                D_800DE2AC += D_80190068 * 8.0 * STICK_Y;
            } else {
                D_800DE2AC = 0.0f;
            }
            if (D_800D3EF0) {
                if (!KEY(PAD_START)) {
                    D_800D4020 = 0;
                }
                if (KEY(PAD_UP) || D_800DE2AC > 1.0) {
                    if (D_800DE2E8 != 4) {
                        D_800DE2E8 = 0;
                    }
                    D_800D3ED0 = 0.0f;
                    if (!D_800D4018) {
                        D_800D3EEC--;
                        if (D_800D3EF4) {
                            if (D_800D3EEC < 1) {
                                D_800D3EEC = 2;
                            }
                        } else if (D_800D3EEC < 0) {
                            D_800D3EEC = 2;
                        }
                        MENU_CLICK();
                    }
                    D_800D4018 = 2;
                }
                if (KEY(PAD_DOWN) || D_800DE2AC < -1.0) {
                    if (D_800DE2E8 != 4) {
                        D_800DE2E8 = 0;
                    }
                    D_800D3ED0 = 0.0f;
                    if (!D_800D4018) {
                        D_800D3EEC++;
                        if (D_800D3EF4) {
                            if (D_800D3EEC > 2) {
                                D_800D3EEC = 1;
                            }
                        } else if (func_80035EC0(0)) {
                            if (D_800D3EEC > 3) {
                                D_800D3EEC = 0;
                            }
                        } else if (D_800D3EEC > 2) {
                            D_800D3EEC = 0;
                        }
                        MENU_CLICK();
                    }
                    D_800D4018 = 2;
                }
                if (KEY(PAD_A) || KEY(PAD_B) || (KEY(PAD_START) && !D_800D4020)) {
                    if (!D_800D4018) {
                        switch (D_800D3EEC) {
                        case 0:
                            func_800264D0(0);
                            MENU_CLICK();
                            D_800D4020 = 1;
                            D_800D3EEC = 0;
                            break;
                        case 2:
                            if (D_800D3EF4) {
                                D_800D3EF4 = 0;
                                D_800DE124 = 2;
                                func_8001ACB0(2);
                                func_800359F0();
                                D_800D3EEC = 0;
                            } else {
                                D_800D3EF4 = 1;
                                D_800D3EEC = 1;
                                MENU_CLICK();
                            }
                            break;
                        case 3:
                            D_800D3EEC = 0;
                            MENU_CLICK();
                            break;
                        case 1:
                            if (D_800D3EF4) {
                                D_800D3EF4 = 0;
                                D_800D3EEC = 0;
                            } else {
                                D_800DE154 = 1;
                                D_800D3EFC = 0.0f;
                                D_800D3EF0 = 0;
                                D_800DE150 = 1;
                                D_800D3EEC = 0;
                            }
                            MENU_CLICK();
                            break;
                        }
                    }
                    D_800D4018 = 2;
                }
                if (KEY(PAD_LEFT) && KEY(PAD_C_DOWN) && KEY(PAD_C_RIGHT) && KEY(PAD_C_LEFT)
                    && KEY(PAD_L) && KEY(PAD_R)) {
                    if (D_800DE2AC > 1.0) {
                        D_800E2FA0++;
                        if (D_800E2FA0 > 2) {
                            D_800E2FA0 = 2;
                        }
                    }
                    if (D_800DE2AC < -1.0) {
                        D_800E2FA0--;
                        if (D_800E2FA0 < 0) {
                            D_800E2FA0 = 0;
                        }
                    }
                }
                if (D_800D4018 > 0) {
                    D_800D4018--;
                }
                if (KEY(PAD_C_UP) && KEY(PAD_C_DOWN) && KEY(PAD_C_RIGHT) && KEY(PAD_C_LEFT)
                    && KEY(PAD_Z) && KEY(PAD_L) && KEY(PAD_R) && KEY(PAD_LEFT)
                    && DABS(STICK_X) > 0.25 && DABS(STICK_X) < 0.75) {
                    D_800D3ED0 += D_80190068;
                    if (D_800D3ED0 > 5.0) {
                        if (STICK_X < 0) {
                            if (D_800DE2E8 & 1) {
                                D_800DE2E8++;
                            }
                            MENU_CLICK();
                        } else {
                            if (!(D_800DE2E8 & 1)) {
                                D_800DE2E8++;
                            }
                            MENU_CLICK();
                        }
                        D_800D3ED0 = 0.0f;
                    } else if (func_80035A00() || D_8013E4E6 == 0) {
                        func_800264D0(1);
                        D_800D3F30 = 1;
                        return;
                    }
                } else {
                    D_800D3ED0 = 0.0f;
                }
                if (D_800DE2AC > 1.0 || D_800DE2AC < -1.0) {
                    D_800DE2AC = 0.0f;
                }
                return;
            } else if (D_800DE154) {
                exitOptions = 0;
                if (KEY(PAD_UP) || D_800DE2AC > 1.0) {
                    if (!D_800D4018) {
                        D_800DE150--;
                        if (D_800DE150 < 0) {
                            D_800DE150 = OPTION_ROWS - 1;
                        }
                        MENU_CLICK();
                    }
                    D_800D4018 = 2;
                }
                if (KEY(PAD_DOWN) || D_800DE2AC < -1.0) {
                    if (!D_800D4018) {
                        D_800DE150++;
                        if (D_800DE150 > OPTION_ROWS - 1) {
                            D_800DE150 = 0;
                        }
                        MENU_CLICK();
                    }
                    D_800D4018 = 2;
                }
                if (KEY(PAD_A) || KEY(PAD_B) || KEY(PAD_LEFT) || KEY(PAD_RIGHT)
                    || ((STICK_X > 0.45 || -STICK_X > 0.45) && (STICK_X > STICK_Y || -STICK_X > STICK_Y))) {
                    if (!D_800D4018) {
                        if (KEY(PAD_A) || KEY(PAD_RIGHT) || STICK_X > 0.25) {
                            dirStep = 1;
                        } else {
                            dirStep = -1;
                        }
                        switch (D_800DE150) {
                        case 0:
                            exitOptions = 1;
                            MENU_CLICK();
                            break;
                        case 1:
                        case 2:
                        case 3:
                        case 4:
                        case 5:
                        case 6:
                            if (func_80026684(KIND_BIKE) > 0 && D_800DE150 == 6) {
                                if (dirStep > 0) {
                                    v = OPTION_GET(D_800DE150) / 2;
                                    if (v == 0) {
                                        OPTION_SET(D_800DE150, 2);
                                    } else if (v == 1) {
                                        OPTION_SET(D_800DE150, 4);
                                    } else if (v == 2) {
                                        OPTION_SET(D_800DE150, 0);
                                    } else {
                                        OPTION_SET(D_800DE150, 0);
                                    }
                                } else if (dirStep < 0) {
                                    v = OPTION_GET(D_800DE150) / 2;
                                    if (v == 0) {
                                        OPTION_SET(D_800DE150, 4);
                                    } else if (v == 1) {
                                        OPTION_SET(D_800DE150, 0);
                                    } else if (v == 2) {
                                        OPTION_SET(D_800DE150, 2);
                                    } else {
                                        OPTION_SET(D_800DE150, 4);
                                    }
                                }
                            } else {
                                OPTION_SET(D_800DE150, OPTION_GET(D_800DE150) + dirStep);
                                /* As in the main menu, PAL reads column 15 before wrapping. */
                                if (D_800DE1E4[D_800DE150][OPTION_GET(D_800DE150)] == OPTION_END) {
                                    OPTION_SET(D_800DE150, 0);
                                }
                                if (OPTION_GET(D_800DE150) < 0 || OPTION_GET(D_800DE150) >= 15) {
                                    OPTION_SET(D_800DE150, 0);
                                    while (D_800DE1E4[D_800DE150][OPTION_GET(D_800DE150) + 1] != OPTION_END) {
                                        OPTION_SET(D_800DE150, OPTION_GET(D_800DE150) + 1);
                                    }
                                }
                            }
                            func_80035F74();
                            MENU_CLICK();
                            break;
                        }
                    }
                    D_800D4018 = 2;
                }
                if (KEY(PAD_START)) {
                    if (!D_800D4018) {
                        exitOptions = 1;
                        MENU_CLICK();
                    }
                    D_800D4018 = 2;
                }
                if (exitOptions) {
                    func_80035F74();
                    D_8018D2C8.data.checkInverse = ~++D_8018D2C8.data.check;
                    func_80014230();
                    D_800D3EEC = 0;
                    D_800D3EF0 = 1;
                    D_800DE154 = 0;
                    D_800D3EFC = 0.0f;
                }
                if (D_800D4018 > 0) {
                    D_800D4018--;
                }
                if (D_800DE2AC > 1.0 || D_800DE2AC < -1.0) {
                    D_800DE2AC = 0.0f;
                }
                return;
            }
        }
        if (!D_800DDE40 && func_800265E4() != 1 && D_800DDE20 == GAME_RUNS) {
            if (KEY(PAD_START)) {
                if (!D_800D4020) {
                    D_800D4020 = 1;
                    func_800264D0(-1);
                    if (D_800DDE30 != 1) {
                        MENU_CLICK();
                    }
                }
            } else {
                D_800D4020 = 0;
            }
        }
    }
}
