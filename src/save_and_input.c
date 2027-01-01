#include "actor_kinds.h"
#include "angles.h"
#include "bike.h"
#include "control_layout.h"
#include "debug_display.h"
#include "frame_time.h"
#include "human.h"
#include "level.h"
#include "main_init.h"
#include "menu.h"
#include "node_matrices.h"
#include "numbers.h"
#include "options.h"
#include "pause.h"
#include "rail_player.h"
#include "render.h"
#include "resource.h"
#include "screen.h"
#include "ship.h"
#include "speeder.h"
#include "transform.h"
#include "view_setup.h"
#include "libc/print.h"

/*
 * The saved games in the EEPROM, the controller, and the input for the pause menu and the cheats.
 *
 * guess: controller input and the save and pause menus shared a file. The controller read and the pause loop start
 * inside 16-byte blocks. Keep the two separate ranges of initialized input data in pause_state.c and
 * control_layouts.c.
 */

#define CONTROLLER_NO_RESPONSE 8
#define SAVE_DEFAULT_LIVES 3
#define SAVE_RESCAN_LIMIT 5     /* number of times a mismatch can restart comparisons at word 1 */

/* Resolution modes cycled by CHEAT_SCREEN_RESOLUTION. All five give 320x240, because gMostPixels is no larger. */
#define RES_MODE_DEFAULT 0      /* 320x240 */
#define RES_MODE_4_3 1          /* 4:3 with as many pixels as the mean of 320x240 and gMostPixels */
#define RES_MODE_WIDE 2         /* as many pixels in 240 lines, or in more if that is wider than 640 */
#define RES_MODE_PRESET_1 3     /* gScreenSizePresets[0..1] */
#define RES_MODE_PRESET_2 4     /* gScreenSizePresets[2..3] */
#define RES_MODE_COUNT 5

typedef struct SlotNames {
    char *name[SLOT_COUNT];
} SlotNames;

/* guess: pause text and the save slot names were compiled together.
   Some cheat labels are rewritten in place by the debug menu. */
extern char gTextReallyQuit[];
extern char gTextGameSecrets[];
extern char gTextPauseNo[];
extern char gTextPauseOptions[];
extern char gTextPauseQuit[];
extern char gTextPauseResume[];
extern char gTextPauseYes[];
extern char gTextCheatNone[];
extern char gTextPauseEnd[];
extern char gTextQuitEnd[];
extern char gTextCheatGetAllStuff[];
extern char gTextCheatInvincibility[];
extern char gTextCheatDebugDisplay[];
extern char gTextCheat50Lives[];
extern char gTextCheatSleepyVillains[];
extern char gTextCheatKillDash[];
extern char gTextCheatTeleport[];
extern char gTextCheatNextLevel[];
extern char gTextCheatThisLevel[];
extern char gTextCheatPreviousLevel[];
extern char gTextCheatWallGhost[];
extern char gTextCheatJumpPower[];
extern char gTextCheatGravity[];
extern char gTextCheatTexture[];
extern char gTextCheatLighting[];
extern char gTextCheatFog[];
extern char gTextCheatAntialiasing[];
extern char gTextCheatScreenResolution[];
extern char gTextCheatFieldOfView[];
extern char gTextCheatAspect[];
extern char gTextCheatDither[];
extern char gTextCheatFogMax[];
extern char gTextCheatFogThick[];
extern char gTextCheatFogRed[];
extern char gTextCheatFogGreen[];
extern char gTextCheatFogBlue[];
extern char gTextCheatAmbientLightRed[];
extern char gTextCheatAmbientLightGreen[];
extern char gTextCheatAmbientLightBlue[];
extern char gTextCheatDirectLightRed[];
extern char gTextCheatDirectLightGreen[];
extern char gTextCheatDirectLightBlue[];
extern char gTextCheatDirLightVector[];
extern char gTextCheatRevertFogAndLights[];

/* Points to the three letters before the two empty strings. No indexed routine reads this word. */
char *D_800D3F08 = gTextCheatNone;
/* Menu labels shown on the pause screen, terminated by an empty string. */
char *gPauseLabels[5] = {
    gTextPauseResume, gTextPauseOptions, gTextPauseQuit, gTextGameSecrets, gTextPauseEnd
};
/* Labels for the pause quit-confirmation prompt, terminated by an empty string. */
char *gPauseQuitLabels[4] = {
    gTextReallyQuit, gTextPauseNo, gTextPauseYes, gTextQuitEnd
};
int gCheatMenuActive = 0;
/* shows the build version, level name on pause, and low-framerate turtle warning once cheat menu opens */
int gShowVersionOverlay = 0;
short gCheatCursor = CHEAT_ALL_STUFF; /* selected CHEAT_* entry in the debug cheat menu */
char *gCheatLabels[CHEAT_COUNT] = {
    gTextCheatGetAllStuff, gTextCheatInvincibility, gTextCheatDebugDisplay, gTextCheat50Lives,
    gTextCheatSleepyVillains, gTextCheatKillDash, gTextCheatTeleport, gTextCheatNextLevel,
    gTextCheatThisLevel, gTextCheatPreviousLevel, gTextCheatWallGhost, gTextCheatJumpPower,
    gTextCheatGravity, gTextCheatTexture, gTextCheatLighting, gTextCheatFog,
    gTextCheatAntialiasing, gTextCheatScreenResolution, gTextCheatFieldOfView, gTextCheatAspect,
    gTextCheatDither, gTextCheatFogMax, gTextCheatFogThick, gTextCheatFogRed,
    gTextCheatFogGreen, gTextCheatFogBlue, gTextCheatAmbientLightRed, gTextCheatAmbientLightGreen,
    gTextCheatAmbientLightBlue, gTextCheatDirectLightRed, gTextCheatDirectLightGreen,
    gTextCheatDirectLightBlue, gTextCheatDirLightVector, gTextCheatRevertFogAndLights
};
unsigned char gSaveDefaultOptions[OPTION_BYTE_COUNT] = { 1, 1, 0, 0 };
double gSaveWaitStart = 0.0;   /* saveWaitBriefly records both the start and end here */
int gSaveForceWrite = 0;       /* write every chunk, changed or not, and do not read it back */
/* The unused read test fills the first four words. */
int gSaveTestScratch[8] = { 2, 4, 6, 8, 10, 12, 14, 16 };
/* The unused fill test reads each chunk back into this same buffer. */
unsigned char gSaveFillPattern[SAVE_CHUNK] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};
SlotNames gSaveDefaultNames = { { "New Player 1", "New Player 2", "New Player 3", "New Player 4" } };
/* guess: the controller scan owns the input buffers. The fallback in
 * controllerReadInput clears the axes and buttons of a second input as well. */
int gControllerPort;            /* port index (0 to 3) of the first responding controller, or -1 if none */
unsigned short gControllerButtons;  /* last raw button bitmask read from the active controller; never read elsewhere */
ControllerStatus gControllerStatuses[MAX_CONTROLLERS];
unsigned char gConnectedControllers;    /* bitmask of controller ports that responded during initialization */
ControllerPad gControllerPads[MAX_CONTROLLERS];
InputState gController[2];

/* guess: unused input state between the second input and the save.
 * A block of 28 words also fits here. */
unsigned char D_80114698[112];
SaveFile gSaveEepromCopy;       /* what the EEPROM should hold; saveWrite compares with it */

/* Check the save and reset whatever is damaged. */
void saveRepair(void)
{
    int i, j;
    int damaged;
    int terminated;
    int badName;
    int valid;
    unsigned char c;

    if (gSave.data.version != SAVE_VERSION || gSave.data.magic != SAVE_MAGIC
        || gSave.data.versionEnd != SAVE_VERSION || gSave.data.magicEnd != SAVE_MAGIC) {
        saveResetAll();
        return;
    }
    if (gSave.data.check != (unsigned char)~gSave.data.checkInverse) {
        saveResetAll();
        return;
    }
    for (i = 0; i < SLOT_COUNT; i++) {
        damaged = 0;
        if (gSave.data.slots[i].check != (unsigned char)~gSave.data.slots[i].checkInverse) {
            damaged = 1;
        }
        terminated = 0;
        badName = 0;
        for (j = 0; j < sizeof(gSave.data.slots[i].name) && !terminated; j++) {
            c = gSave.data.slots[i].name[j];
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
        if (gSave.data.slots[i].difficulty & SLOT_DIFFICULTY_INVALID) {
            damaged = 1;
        }
        if (gSave.data.slots[i].mission & SLOT_MISSION_INVALID) {
            damaged = 1;
        }
        for (j = 0; j < CONTROL_SLOT_COUNT; j++) {
            if (gSave.data.slots[i].controlLayouts[j] & SLOT_LAYOUT_INVALID) {
                damaged = 1;
            }
        }
        for (j = 0; j < MISSION_COUNT; j++) {
            if (gSave.data.slots[i].challengePoints[j] & SLOT_CHALLENGES_INVALID) {
                damaged = 1;
            }
        }
        if (damaged) {
            saveResetSlot(i);
        }
    }
    saveWrite();
}

/* Wait 0.02 seconds and keep the sound going. */
void saveWaitBriefly(void)
{
    double delay = 0.02;

    gSaveWaitStart = timeRead();
    while (timeRead() < gSaveWaitStart + delay) {
        audioKeepRunning();
    }
    gSaveWaitStart = timeRead();
}

/* Read the whole EEPROM. guess: a test, as nothing calls it and the last loop is empty. */
void saveTestRead(void)
{
    int i, j;
    int chunk = SAVE_CHUNK;

    for (i = 0; i < SAVE_SIZE; i += chunk) {
        gSaveTestScratch[0] = gSaveTestScratch[1] = gSaveTestScratch[2] = gSaveTestScratch[3] = 0x10101010;
        eepromRead(&gSerialQueue, i / EEPROM_BLOCK_SIZE, (unsigned char *)gSaveTestScratch, SAVE_CHUNK);
        saveWaitBriefly();
        saveWaitBriefly();
        saveWaitBriefly();
        saveWaitBriefly();
        saveWaitBriefly();
        saveWaitBriefly();
        for (j = 0; j < SAVE_CHUNK; j++) {
        }
    }
}

/* Fill the whole EEPROM with gSaveFillPattern and read it back. guess: a test, too. */
void saveTestFill(void)
{
    int i;
    unsigned char block;
    int chunk = SAVE_CHUNK;

    for (i = 0; i < SAVE_SIZE; i += chunk) {
        block = i / EEPROM_BLOCK_SIZE;
        eepromWrite(&gSerialQueue, block, gSaveFillPattern, SAVE_CHUNK);
        saveWaitBriefly();
        eepromRead(&gSerialQueue, block, gSaveFillPattern, SAVE_CHUNK);
        saveWaitBriefly();
    }
}

/* Writes everything, without reading it back. */
void saveWriteAll(void)
{
    gSaveForceWrite = 1;
    saveWrite();
    gSaveForceWrite = 0;
}

/* Clears the results of a slot. Its name, difficulty, flags and options stay. */
void saveClearProgress(int slot)
{
    int i, j;

    if (slot >= 0 && slot < SLOT_COUNT) {
        gSave.data.slots[slot].mission = MISSION_HOTH;
        for (i = 0; i < MISSION_COUNT; i++) {
            gSave.data.slots[slot].lives[i] = SAVE_DEFAULT_LIVES;
            /* The place of the stores depends on the statement being on the line of the loop. */
            for (j = 0; j < AMMO_SAVED_COUNT; j++) gSave.data.slots[slot].ammo[i][j] = 0;
            gSave.data.slots[slot].times[i] = 0;
            gSave.data.slots[slot].challengePoints[i] = 0;
        }
    }
}

/* Set up a slot as new. */
void saveResetSlot(int slot)
{
    int i;
    char *dst;
    SlotNames names = gSaveDefaultNames;

    if (slot >= 0 && slot < SLOT_COUNT) {
        gSave.data.slots[slot].check = SAVE_CHECK;
        gSave.data.slots[slot].checkInverse = ~gSave.data.slots[slot].check;
        dst = (char *)gSave.data.slots[slot].name;
        formatText(dst, names.name[slot]);
        for (i = 0; i < sizeof(gSaveDefaultOptions); i++) {
            gSave.data.slots[slot].options[i] = gSaveDefaultOptions[i];
        }
        for (i = 0; i < CONTROL_SLOT_COUNT; i++) {
            gSave.data.slots[slot].controlLayouts[i] = CONTROL_STANDARD;
        }
        gSave.data.slots[slot].difficulty = DIFFICULTY_NONE;
        gSave.data.slots[slot].flags = 0;
        saveClearProgress(slot);
    }
}

/* Set up the whole save as new and write it. */
void saveResetAll(void)
{
    int i;

    gSave.data.check = SAVE_CHECK;
    gSave.data.checkInverse = ~gSave.data.check;
    gSave.data.magic = SAVE_MAGIC;
    gSave.data.version = SAVE_VERSION;
    gSave.data.magicEnd = SAVE_MAGIC;
    gSave.data.versionEnd = SAVE_VERSION;
    gSave.data.slot = 0;
    for (i = 0; i < SLOT_COUNT; i++) {
        saveResetSlot(i);
    }
    saveWriteAll();
}

/* Loads the save once. */
void saveLoadOnce(void)
{
    static int loaded = 0;

    if (loaded == 0) {
        loaded = 1;
        saveWaitBriefly();
        if (eepromProbe(&gSerialQueue) == 0) {
            saveResetAll();
        } else {
            eepromRead(&gSerialQueue, 0, gSave.bytes, SAVE_SIZE);
            saveWaitBriefly();
            gSaveEepromCopy = gSave;
            saveRepair();
            gSaveEepromCopy = gSave;
        }
    }
}

/* Writes the chunks that differ from the last save. Each is read back, unless saveWriteAll asked for all of them. */
void saveWrite(void)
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

    saveWaitBriefly();
    if (eepromProbe(&gSerialQueue) != 0) {
        size = SAVE_SIZE;
        words = gSave.words;
        stored = gSaveEepromCopy.words;
        for (i = 0; i < size; i += chunk, words += chunk / 4, stored += chunk / 4) {
            changed = 0;
            for (j = 0; j < chunk / 4; j++) {
                if (words[j] != stored[j]) {
                    changed = 1;
                }
            }
            if (gSaveForceWrite != 0) {
                changed = 1;
            }
            if (changed) {
                eepromWrite(&gSerialQueue, i / EEPROM_BLOCK_SIZE, (unsigned char *)words, SAVE_CHUNK);
                saveWaitBriefly();
                if (gSaveForceWrite == 0) {
                    eepromRead(&gSerialQueue, i / EEPROM_BLOCK_SIZE, (unsigned char *)readBack, SAVE_CHUNK);
                    saveWaitBriefly();
                    retries = SAVE_RESCAN_LIMIT;
                    for (j = 0; j < chunk / 4; j++) {
                        if (readBack[j] != words[j]) {
                            saveWaitBriefly();
                            saveWaitBriefly();
                            saveWaitBriefly();
                            saveWaitBriefly();
                            eepromWrite(&gSerialQueue, i / EEPROM_BLOCK_SIZE, (unsigned char *)words, SAVE_CHUNK);
                            saveWaitBriefly();
                            saveWaitBriefly();
                            saveWaitBriefly();
                            saveWaitBriefly();
                            eepromRead(&gSerialQueue, i / EEPROM_BLOCK_SIZE, (unsigned char *)readBack, SAVE_CHUNK);
                            saveWaitBriefly();
                            saveWaitBriefly();
                            saveWaitBriefly();
                            saveWaitBriefly();
                            j = (retries-- > 0) ? 0 : j; /* j++ skips word 0 on each rescan */
                        }
                    }
                }
            }
        }
        gSaveEepromCopy = gSave;
    }
}

/* Find the first controller that answers. */
void controllerFindFirst(void)
{
    int i;
    int found = -1;

    for (i = 0; i < MAX_CONTROLLERS && found == -1; i++) {
        if ((gConnectedControllers & (1 << i)) && !(gControllerStatuses[i].error & CONTROLLER_NO_RESPONSE)) {
            found = i;
        }
    }
    gControllerPort = found;
    if (gControllerPort == -1) {
        gControllerPresent = 0;
    }
}

/* Read the selected controller. A failed transfer leaves the previous state intact. */
InputState *controllerReadInput(void)
{
    static unsigned char alternating;
    int i;
    int buttons;

    if (gControllerPort != -1) {
        controllerStartQuery(&gSerialQueue);
        messageReceive(&gSerialQueue, 0, QUEUE_WAIT);
        controllerGetStatus(gControllerStatuses);
        controllerStartRead(&gSerialQueue);
        messageReceive(&gSerialQueue, 0, QUEUE_WAIT);
        controllerGetPads(gControllerPads);
        if (gControllerPads[gControllerPort].error) {
            return gController;
        }
        gControllerButtons = gControllerPads[gControllerPort].buttons;
        gController[0].stickX = gControllerPads[gControllerPort].stickX;
        gController[0].stickY = gControllerPads[gControllerPort].stickY;
        gController[0].mask = buttons = gControllerPads[gControllerPort].buttons;
        for (i = 0; i < BUTTON_COUNT; i++) {
            gController[0].button[i] = ((unsigned int)buttons & (1 << i)) != 0;
        }
    } else {
        /* Simulate Right and Up plus alternating C-Left in the button array. The raw mask stays clear. */
        alternating = !alternating;
        gController[0].stickX = 0;
        gController[0].stickY = 0;
        gController[0].mask = 0;
        for (i = 0; i < BUTTON_COUNT; i++) {
            gController[0].button[i] = 0;
        }
        gController[0].button[PAD_RIGHT] = 1;
        gController[0].button[PAD_UP] = 1;
        if (alternating) {
            gController[0].button[PAD_C_LEFT] = 1;
        }
        gController[1].stickX = 0;
        gController[1].stickY = 0;
        for (i = 0; i < BUTTON_COUNT; i++) {
            gController[1].button[i] = 0;
        }
    }
    return gController;
}

/* frame countdown debouncing button input in the pause and pause-options menus */
unsigned char gPauseRepeatDelay = 0;
/* guess: an unused word after the repeat delay and three bytes of
 * alignment. A zero float also fits before the start-button latch. */
int D_800D401C = 0;

#define DABS(x) ((x) < 0 ? -(x) : (x))

#define OPTION_SHIFT(line) (((line) & 1) * 4)
#define OPTION_GET(line) (((signed char)SLOT.options[(line) / 2] >> OPTION_SHIFT(line)) & 0xF)
#define OPTION_SET(line, val) \
    SLOT.options[(line) / 2] = \
        ((signed char)SLOT.options[(line) / 2] & (0xF0 >> OPTION_SHIFT(line))) | \
        (((val) & 0xF) << OPTION_SHIFT(line))

extern Node gDefaultDebugNode;  /* guess: a fixed place in the level file, where some level once had a node */

/*
 * Processes controller input for attract-mode skip, menu directional repeat,
 * debug node editing, the cheat menu, pause/options screens, and the
 * Wampa Stompa cheat code.
 */
void inputHandlePauseAndCheats(void)
{
    static unsigned char gPauseStartHeld = 0;
    static Node *gDebugEditNode = 0;
    static unsigned char gCheatRepeatDelay = 0;
    static float gCheatToggleSlider = 0.0f;     /* shared by the on/off entries that the stick changes */
    static int gCheatResolutionMode = RES_MODE_DEFAULT;
    Vec3 dir;
    Vec3 angles;
    Mat4 mat;
    /* guess: five locals account for 0x1C4..0x1D7 above dirStep */
    int j;
    Human *player;
    Actor *actor;
    Bike *bike;
    int layoutPair;
    int dirStep;
    int exitOptions;
    Mat4 nodeMat;
    NodeEdit edit;
    float posX, posY, posZ;
    float yaw, pitch, roll;
    float scale;
    int i;
    int pixels;
    int root;
    int wideWidth, wideHeight;
    int sizes[2][2];

    if (gNoController) {
        gController[0].mask = 0;
        gController[0].stickX = 0;
        gController[0].stickY = 0;
        for (i = 0; i < BUTTON_COUNT; i++) {
            gController[0].button[i] = 0;
        }
    }

    /* End the demo on timeout, a stick deflection beyond 0.1 or a button other than Z. */
    if (gDemoTime > 0.0) {
        gDemoTime -= gFrameSeconds;
        if (gDemoTime <= 0.0 || KEY(PAD_START) || KEY(PAD_UP) || KEY(PAD_DOWN)
            || KEY(PAD_LEFT) || KEY(PAD_RIGHT) || KEY(PAD_A) || KEY(PAD_B)
            || KEY(PAD_C_UP) || KEY(PAD_C_DOWN) || KEY(PAD_C_RIGHT) || KEY(PAD_C_LEFT)
            || KEY(PAD_L) || KEY(PAD_R)
            || STICK_Y > 0.1 || -STICK_Y > 0.1
            || STICK_X > 0.1 || -STICK_X > 0.1) {
            gDemoTime = 0.0f;
            gScreenBlackFrames = 4;
            levelRequest(LEVEL_MENU);
        }
        gController[0].mask = 0;
        for (j = 0; j < BUTTON_COUNT; j++) {
            gController[0].button[j] = 0;
        }
    }

    /* Generate one step per direction press. Holding either axis restarts repeat on both. */
    gControllerRepeatSteps[REPEAT_AXIS_X] = 0;
    if (KEY(PAD_LEFT) || STICK_X < -0.3) {
        if (!gControllerRepeatHeld[REPEAT_AXIS_X]) {
            gControllerRepeatSteps[REPEAT_AXIS_X] = -1;
        }
        gControllerRepeatHeld[REPEAT_AXIS_X] = 1;
    } else if (KEY(PAD_RIGHT) || STICK_X > 0.3) {
        if (!gControllerRepeatHeld[REPEAT_AXIS_X]) {
            gControllerRepeatSteps[REPEAT_AXIS_X] = 1;
        }
        gControllerRepeatHeld[REPEAT_AXIS_X] = 1;
    } else {
        gControllerRepeatHeld[REPEAT_AXIS_X] = 0;
        gControllerRepeatTimers[REPEAT_AXIS_X] = 0.0f;
    }

    gControllerRepeatSteps[REPEAT_AXIS_Y] = 0;
    if (KEY(PAD_DOWN) || STICK_Y < -0.3) {
        if (!gControllerRepeatHeld[REPEAT_AXIS_Y]) {
            gControllerRepeatSteps[REPEAT_AXIS_Y] = 1;
        }
        gControllerRepeatHeld[REPEAT_AXIS_Y] = 1;
    } else if (KEY(PAD_UP) || STICK_Y > 0.3) {
        if (!gControllerRepeatHeld[REPEAT_AXIS_Y]) {
            gControllerRepeatSteps[REPEAT_AXIS_Y] = -1;
        }
        gControllerRepeatHeld[REPEAT_AXIS_Y] = 1;
    } else {
        gControllerRepeatHeld[REPEAT_AXIS_Y] = 0;
        gControllerRepeatTimers[REPEAT_AXIS_Y] = 0.0f;
    }

    if (gControllerRepeatTimers[REPEAT_AXIS_X] > 0.5 || gControllerRepeatTimers[REPEAT_AXIS_Y] > 0.5) {
        gControllerRepeatHeld[REPEAT_AXIS_X] = 0;
        gControllerRepeatHeld[REPEAT_AXIS_Y] = 0;
        gControllerRepeatTimers[REPEAT_AXIS_X] = 0.4f;
        gControllerRepeatTimers[REPEAT_AXIS_Y] = 0.4f;
    }
    gControllerRepeatTimers[REPEAT_AXIS_X] += gFrameSeconds;
    gControllerRepeatTimers[REPEAT_AXIS_Y] += gFrameSeconds;

    /* The debug editor rotates and scales the node around its own origin. */
    if (gDebugNodeIsEdited == 1) {
        yaw = 0.0f;
        pitch = 0.0f;
        roll = 0.0f;
        scale = 1.0f;
        if (!gDebugEditNode) {
            gDebugEditNode = &gDefaultDebugNode;
        }
        if (gDebugEditNode) {
            nodeGetMatrix(gDebugEditNode, nodeMat);
            posX = nodeMat[3][0];
            posY = nodeMat[3][1];
            posZ = nodeMat[3][2];
            nodeMat[3][0] = 0.0f;
            nodeMat[3][1] = 0.0f;
            nodeMat[3][2] = 0.0f;
            if (STICK_X > 0.2 || STICK_X < -0.2) {
                yaw = STICK_X * 3.0;
            }
            if (STICK_Y > 0.2 || STICK_Y < -0.2) {
                pitch = STICK_Y * -3.0;
            }
            if (KEY(PAD_L)) {
                roll -= 2.0;
            }
            if (KEY(PAD_R)) {
                roll += 2.0;
            }
            /* Move along all three axes with the D-pad and face buttons. C-Up and C-Down change scale. */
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
            mat4FromAngles(edit.parentRotation, yaw, pitch, roll);
            mat4PostMultiply(nodeMat, edit.parentRotation);
            mat4Scaling(edit.scale, scale, scale, scale);
            mat4PostMultiply(nodeMat, edit.scale);
            nodeMat[3][0] = posX;
            nodeMat[3][1] = posY;
            nodeMat[3][2] = posZ;
            nodeSetMatrix(gDebugEditNode, nodeMat);
        }
    }

    /* Scroll through cheats with the shoulder buttons, Z or the horizontal D-pad. */
    if (gCheatMenuActive) {
        if (KEY(PAD_L) || KEY(PAD_Z) || KEY(PAD_LEFT)) {
            if (!gCheatRepeatDelay) {
                gCheatCursor--;
                if (gCheatCursor < 0) {
                    gCheatCursor = CHEAT_COUNT - 1;
                }
            }
            gCheatRepeatDelay = 2;
        }
        if (KEY(PAD_R) || KEY(PAD_RIGHT)) {
            if (!gCheatRepeatDelay) {
                gCheatCursor++;
                if (gCheatCursor > CHEAT_COUNT - 1) {
                    gCheatCursor = CHEAT_ALL_STUFF;
                }
            }
            gCheatRepeatDelay = 2;
        }
        /* A, B and Start leave the menu and apply one-shot cheats. */
        if (KEY(PAD_A) || KEY(PAD_B) || KEY(PAD_START)) {
            if (!gCheatRepeatDelay) {
                gamePause(PAUSE_OFF);
                gCheatMenuActive = 0;
                switch (gCheatCursor) {
                case CHEAT_ALL_STUFF:
                    humanApplyCheat(0, PLAYER_CHEAT_ALL_STUFF);
                    railPlayerApplyCheat(0, PLAYER_CHEAT_ALL_STUFF);
                    gMissilesLeft = 1000;
                    break;
                case CHEAT_INVINCIBILITY:
                    humanApplyCheat(0, PLAYER_CHEAT_INVINCIBILITY);
                    railPlayerApplyCheat(0, PLAYER_CHEAT_INVINCIBILITY);
                    speederToggleInvincible(0, 1);
                    if (gShipInvincible) {
                        gShipInvincible = 0;
                    } else {
                        gShipInvincible = 1;
                    }
                    break;
                case CHEAT_KILL_DASH:
                    player = (Human *)actorFind(KIND_HUMAN, 0);
                    humanDamage(player, 1000000.0f, 1, HURT_NO_COLOR);
                    actor = actorFind(KIND_RAIL_PLAYER, 0);
                    railPlayerDamage((Rider *)actor, 1000000.0f, 0);
                    break;
                case CHEAT_TELEPORT:
                    if (actorFind(KIND_HUMAN, 0)) {
                        humanTeleportToNextStart((Human *)actorFind(KIND_HUMAN, 0));
                    }
                    if (actorFind(KIND_RAIL_PLAYER, 0)) {
                        railPlayerTeleportToNextCheckpoint((Rider *)actorFind(KIND_RAIL_PLAYER, 0));
                    }
                    if (actorFind(KIND_BIKE, 0)) {
                        bike = (Bike *)actorFind(KIND_BIKE, 0);
                        bikeTeleportToNextCheckpoint(bike);
                    }
                    break;
                case CHEAT_NEXT_LEVEL:
                    levelRequest(gLevel + 1);
                    break;
                case CHEAT_THIS_LEVEL:
                    levelRequest(gLevel);
                    break;
                case CHEAT_PREV_LEVEL:
                    levelRequest(gLevel - 1);
                    break;
                case CHEAT_DEBUG_DISPLAY:
                    if (gDebugDisplayMode == DEBUG_DISPLAY_PLACE) {
                        gDebugDisplayMode = DEBUG_DISPLAY_OFF;
                    } else {
                        gDebugDisplayMode = DEBUG_DISPLAY_PLACE;
                    }
                    break;
                case CHEAT_FIFTY_LIVES:
                    gLives = 50;
                    break;
                case CHEAT_SCREEN_RESOLUTION:
                    gCheatResolutionMode = (gCheatResolutionMode + 1) % RES_MODE_COUNT;
                    /* Fit both calculated sizes to the same pixel budget before choosing the requested mode. */
                    pixels = ((gMostPixels + 76800) / 2) & ~7;
                    root = sqrtf((float)pixels / 12.0f);
                    sizes[0][0] = (root * 4) & ~7;
                    sizes[0][1] = (root * 3) & ~3;
                    wideWidth = pixels / 240;
                    wideHeight = 240;
                    if (wideWidth > 640) {
                        wideWidth = 640;
                        wideHeight = pixels / 640;
                        if (wideHeight > 480) {
                            wideHeight = 480;
                        }
                    }
                    sizes[1][0] = wideWidth & ~7;
                    sizes[1][1] = wideHeight & ~3;
                    if (gCheatResolutionMode == RES_MODE_DEFAULT) {
                        screenRequestSize(320, 240);
                    } else if (gCheatResolutionMode == RES_MODE_4_3) {
                        screenRequestSize(sizes[0][0], sizes[0][1]);
                    } else if (gCheatResolutionMode == RES_MODE_WIDE) {
                        screenRequestSize(sizes[1][0], sizes[1][1]);
                    } else if (gCheatResolutionMode == RES_MODE_PRESET_1) {
                        screenRequestSize(gScreenSizePresets[0], gScreenSizePresets[1]);
                    } else if (gCheatResolutionMode == RES_MODE_PRESET_2) {
                        screenRequestSize(gScreenSizePresets[2], gScreenSizePresets[3]);
                    }
                    break;
                case CHEAT_REVERT_FOG_LIGHTS:
                    /* The usual field of view again. The scene may set projection, fog and light again. */
                    gView.fieldOfView = 67.5f;
                    gView.aspect = 4.0f / 3.0f;
                    gView.fieldOfView = viewPixelAspect() * gView.fieldOfView;
                    gView.aspect /= viewPixelAspect();
                    gRenderSettingsLocked = 0;
                    break;
                default:
                    break;
                }
            }
            gCheatRepeatDelay = 2;
        }
        if (gCheatRepeatDelay > 0) {
            gCheatRepeatDelay--;
        }

        /* The stick edits the highlighted entry even without a confirmation press. */
        switch (gCheatCursor) {
        case CHEAT_SLEEPY_VILLAINS:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gCheatToggleSlider += 4.0 * STICK_Y * gFrameSeconds;
                if (gCheatToggleSlider < 0.0f) {
                    gCheatToggleSlider = 0.0f;
                }
                if (gCheatToggleSlider > 1.0f) {
                    gCheatToggleSlider = 1.0f;
                }
                gActorsStopped = (gCheatToggleSlider > 0.5);
                formatText(gCheatLabels[gCheatCursor], "Villains are%s sleepy",
                           (gCheatToggleSlider > 0.5) ? "" : "n't");
            }
            break;
        case CHEAT_WALL_GHOST:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gCheatToggleSlider += 4.0 * STICK_Y * gFrameSeconds;
                if (gCheatToggleSlider < 0.0f) {
                    gCheatToggleSlider = 0.0f;
                }
                if (gCheatToggleSlider > 1.0f) {
                    gCheatToggleSlider = 1.0f;
                }
                if (gCheatToggleSlider > 0.5) {
                    gLevelState.options &= ~LEVEL_WALLS;
                } else {
                    gLevelState.options |= LEVEL_WALLS;
                }
                formatText(gCheatLabels[gCheatCursor], "Wall Ghost %s",
                           (gCheatToggleSlider > 0.5) ? "ON" : "OFF");
            }
            break;
        /* The graphics toggles reuse the slider position from the last toggle. */
        case CHEAT_DITHER:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gCheatToggleSlider += 4.0 * STICK_Y * gFrameSeconds;
                if (gCheatToggleSlider < 0.0f) {
                    gCheatToggleSlider = 0.0f;
                }
                if (gCheatToggleSlider > 1.0f) {
                    gCheatToggleSlider = 1.0f;
                }
                gScreenModes[gScreenMode].dither = (gCheatToggleSlider > 0.5);
                formatText(gCheatLabels[gCheatCursor], "dither: %s",
                           (gCheatToggleSlider > 0.5) ? "ON" : "OFF");
            }
            break;
        case CHEAT_TEXTURE:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gCheatToggleSlider += 4.0 * STICK_Y * gFrameSeconds;
                if (gCheatToggleSlider < 0.0f) {
                    gCheatToggleSlider = 0.0f;
                }
                if (gCheatToggleSlider > 1.0f) {
                    gCheatToggleSlider = 1.0f;
                }
                gNoTextures = !(gCheatToggleSlider > 0.5);
                formatText(gCheatLabels[gCheatCursor], "Texture %s",
                           (gCheatToggleSlider > 0.5) ? "ON" : "OFF");
            }
            break;
        case CHEAT_LIGHTING:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gCheatToggleSlider += 4.0 * STICK_Y * gFrameSeconds;
                if (gCheatToggleSlider < 0.0f) {
                    gCheatToggleSlider = 0.0f;
                }
                if (gCheatToggleSlider > 1.0f) {
                    gCheatToggleSlider = 1.0f;
                }
                gNoLighting = !(gCheatToggleSlider > 0.5);
                formatText(gCheatLabels[gCheatCursor], " Lighting %s ",
                           (gCheatToggleSlider > 0.5) ? "ON" : "OFF");
            }
            break;
        case CHEAT_FOG:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gCheatToggleSlider += 4.0 * STICK_Y * gFrameSeconds;
                if (gCheatToggleSlider < 0.0f) {
                    gCheatToggleSlider = 0.0f;
                }
                if (gCheatToggleSlider > 1.0f) {
                    gCheatToggleSlider = 1.0f;
                }
                gNoFog = !(gCheatToggleSlider > 0.5);
                formatText(gCheatLabels[gCheatCursor], "Fog %s",
                           (gCheatToggleSlider > 0.5) ? "ON" : "OFF");
            }
            break;
        case CHEAT_ANTIALIASING:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gCheatToggleSlider += 4.0 * STICK_Y * gFrameSeconds;
                if (gCheatToggleSlider < 0.0f) {
                    gCheatToggleSlider = 0.0f;
                }
                if (gCheatToggleSlider > 1.0f) {
                    gCheatToggleSlider = 1.0f;
                }
                gAntialiasing = (gCheatToggleSlider > 0.5);
                screenApplySize();
                formatText(gCheatLabels[gCheatCursor], "Antialiasing %s",
                           (gCheatToggleSlider > 0.5) ? "ON" : "OFF");
            }
            break;
        /* Jump and gravity change by a fixed amount per unit of stick travel each update. */
        case CHEAT_JUMP_POWER:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gCheatJumpPower += STICK_Y * 0.1;
                if (gCheatJumpPower < 0.1) {
                    gCheatJumpPower = 0.1f;
                }
                if (gCheatJumpPower > 3.0) {
                    gCheatJumpPower = 3.0f;
                }
            }
            formatText(gCheatLabels[gCheatCursor], "Jump Power: %.3f", gCheatJumpPower);
            break;
        case CHEAT_GRAVITY:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gCheatGravity += STICK_Y * 0.1;
                if (gCheatGravity < 0.1) {
                    gCheatGravity = 0.1f;
                }
                if (gCheatGravity > 3.0) {
                    gCheatGravity = 3.0f;
                }
            }
            formatText(gCheatLabels[gCheatCursor], "Gravity: %.3f", gCheatGravity);
            break;
        /* Temporarily release the projection lock to apply changes to the view. */
        case CHEAT_FIELD_OF_VIEW:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gView.fieldOfView += STICK_Y * 10.0;
                if (gView.fieldOfView < 4.0f) {
                    gView.fieldOfView = 4.0f;
                }
                if (gView.fieldOfView > 120.0f) {
                    gView.fieldOfView = 120.0f;
                }
                gRenderSettingsLocked = 0;
                viewSetProjection(gView.fieldOfView, -1.0f, -1.0f, -1.0f);
                gRenderSettingsLocked = 1;
            }
            formatText(gCheatLabels[gCheatCursor], "vertFOV %d", (int)gView.fieldOfView);
            break;
        case CHEAT_ASPECT:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gView.aspect += STICK_Y;
                if (gView.aspect < 0.1) {
                    gView.aspect = 0.1f;
                }
                if (gView.aspect > 10.0) {
                    gView.aspect = 10.0f;
                }
                gRenderSettingsLocked = 0;
                viewSetProjection(-1.0f, gView.aspect, -1.0f, -1.0f);
                gRenderSettingsLocked = 1;
            }
            formatText(gCheatLabels[gCheatCursor], "aspect %.2f", gView.aspect);
            break;
        case CHEAT_FOG_MAX:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gView.far += STICK_Y * 10.0;
                if (gView.far < 10.0f) {
                    gView.far = 10.0f;
                }
                if (gView.far > 999.0f) {
                    gView.far = 999.0f;
                }
                gRenderSettingsLocked = 0;
                viewSetProjection(-1.0f, -1.0f, -1.0f, gView.far);
                gRenderSettingsLocked = 1;
            }
            formatText(gCheatLabels[gCheatCursor], "Fog Max %d", (int)gView.far);
            break;
        case CHEAT_FOG_THICK:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gFogNear += STICK_Y * 10.0;
                if (gFogNear < 10) {
                    gFogNear = 10;
                }
                if (gFogNear > 996) {
                    gFogNear = 996;
                }
                gRenderSettingsLocked = 1;
            }
            formatText(gCheatLabels[gCheatCursor], "Fog Thick %d", gFogNear);
            break;
        /* Keep the background colour in step with the fog while adjusting individual channels. */
        case CHEAT_FOG_RED:
        case CHEAT_FOG_GREEN:
        case CHEAT_FOG_BLUE:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gFogColor[gCheatCursor - CHEAT_FOG_RED] += STICK_Y * 5.0;
                if (gFogColor[gCheatCursor - CHEAT_FOG_RED] < 0) {
                    gFogColor[gCheatCursor - CHEAT_FOG_RED] = 0;
                }
                if (gFogColor[gCheatCursor - CHEAT_FOG_RED] > 255) {
                    gFogColor[gCheatCursor - CHEAT_FOG_RED] = 255;
                }
                gBackgroundColor[gCheatCursor - CHEAT_FOG_RED] = gFogColor[gCheatCursor - CHEAT_FOG_RED];
                gRenderSettingsLocked = 1;
            }
            formatText(gCheatLabels[gCheatCursor], "Fog %s %d",
                       gCheatCursor == CHEAT_FOG_RED ? "Red" : (gCheatCursor == CHEAT_FOG_GREEN ? "Green" : "Blue"),
                       gFogColor[gCheatCursor - CHEAT_FOG_RED]);
            break;
        case CHEAT_AMBIENT_RED:
        case CHEAT_AMBIENT_GREEN:
        case CHEAT_AMBIENT_BLUE:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gAmbientLightColor[gCheatCursor - CHEAT_AMBIENT_RED] += STICK_Y * 5.0;
                if (gAmbientLightColor[gCheatCursor - CHEAT_AMBIENT_RED] < 0) {
                    gAmbientLightColor[gCheatCursor - CHEAT_AMBIENT_RED] = 0;
                }
                if (gAmbientLightColor[gCheatCursor - CHEAT_AMBIENT_RED] > 255) {
                    gAmbientLightColor[gCheatCursor - CHEAT_AMBIENT_RED] = 255;
                }
                gRenderSettingsLocked = 1;
            }
            formatText(gCheatLabels[gCheatCursor], "Amb Light %s %d",
                       gCheatCursor == CHEAT_AMBIENT_RED
                           ? "Red" : (gCheatCursor == CHEAT_AMBIENT_GREEN ? "Green" : "Blue"),
                       gAmbientLightColor[gCheatCursor - CHEAT_AMBIENT_RED]);
            break;
        case CHEAT_DIRECT_RED:
        case CHEAT_DIRECT_GREEN:
        case CHEAT_DIRECT_BLUE:
            if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                gDirectLightColor[gCheatCursor - CHEAT_DIRECT_RED] += STICK_Y * 5.0;
                if (gDirectLightColor[gCheatCursor - CHEAT_DIRECT_RED] < 0) {
                    gDirectLightColor[gCheatCursor - CHEAT_DIRECT_RED] = 0;
                }
                if (gDirectLightColor[gCheatCursor - CHEAT_DIRECT_RED] > 255) {
                    gDirectLightColor[gCheatCursor - CHEAT_DIRECT_RED] = 255;
                }
                gRenderSettingsLocked = 1;
            }
            formatText(gCheatLabels[gCheatCursor], "Dir Light %s %d",
                       gCheatCursor == CHEAT_DIRECT_RED
                           ? "Red" : (gCheatCursor == CHEAT_DIRECT_GREEN ? "Green" : "Blue"),
                       gDirectLightColor[gCheatCursor - CHEAT_DIRECT_RED]);
            break;
        case CHEAT_DIRECT_VECTOR:
            /* Turn the light with the stick and rebuild its direction at a fixed length. */
            if (STICK_Y > 0.1 || -STICK_Y > 0.1 || STICK_X > 0.1 || -STICK_X > 0.1) {
                /* Both vector calls use all twelve bytes, then the menu prints three shorts. */
                vec3Copy(dir, gLightDirection.vector);
                vec3Normalize(dir);
                angles[0] = atan2Degrees(-dir[0], dir[1]);
                angles[1] = asinDegrees(dir[2]);
                angles[2] = 0.0f;
                if (STICK_X > 0.1 || -STICK_X > 0.1) {
                    angles[0] += gFrameSeconds * STICK_X * 90.0;
                }
                if (STICK_Y > 0.1 || -STICK_Y > 0.1) {
                    angles[1] += gFrameSeconds * STICK_Y * 90.0;
                }
                mat4FromAngles(mat, angles[0], angles[1], 0.0f);
                vec3Scale(gLightDirection.vector, 120.0f, mat[1]);
                gRenderSettingsLocked = 1;
            }
            formatText(gCheatLabels[gCheatCursor], "Dir Light Vec %d %d %d",
                       gLightDirection.axis[0][0], gLightDirection.axis[0][1], gLightDirection.axis[0][2]);
            break;
        }
    } else {
        /* Pause navigation uses accumulated vertical stick input alongside the D-pad. */
        if (gameIsPaused() == PAUSE_ON) {
            if ((STICK_Y > 0.45 || -STICK_Y > 0.45) && (STICK_Y > STICK_X || -STICK_Y > STICK_X)) {
                gStickYSum += gFrameSeconds * 8.0 * STICK_Y;
            } else {
                gStickYSum = 0.0f;
            }
            if (gPauseMenuActive) {
                if (!KEY(PAD_START)) {
                    gPauseStartHeld = 0;
                }
                /* Moving the cursor cancels an unfinished code. Only downward navigation can wrap through Secrets. */
                if (KEY(PAD_UP) || gStickYSum > 1.0) {
                    if (gCheatCodeStep != WAMPA_STOMPA_STEPS) {
                        gCheatCodeStep = 0;
                    }
                    gPauseCheatHoldTime = 0.0f;
                    if (!gPauseRepeatDelay) {
                        gPauseCursor--;
                        if (gQuitAsked) {
                            if (gPauseCursor < PAUSE_QUIT_NO) {
                                gPauseCursor = PAUSE_QUIT_YES;
                            }
                        } else if (gPauseCursor < PAUSE_RESUME) {
                            gPauseCursor = PAUSE_QUIT;
                        }
                        MENU_CLICK();
                    }
                    gPauseRepeatDelay = 2;
                }
                if (KEY(PAD_DOWN) || gStickYSum < -1.0) {
                    if (gCheatCodeStep != WAMPA_STOMPA_STEPS) {
                        gCheatCodeStep = 0;
                    }
                    gPauseCheatHoldTime = 0.0f;
                    if (!gPauseRepeatDelay) {
                        gPauseCursor++;
                        if (gQuitAsked) {
                            if (gPauseCursor > PAUSE_QUIT_YES) {
                                gPauseCursor = PAUSE_QUIT_NO;
                            }
                        } else if (secretIsUnlocked(SECRET_LIST)) {
                            if (gPauseCursor > PAUSE_SECRETS) {
                                gPauseCursor = PAUSE_RESUME;
                            }
                        } else if (gPauseCursor > PAUSE_QUIT) {
                            gPauseCursor = PAUSE_RESUME;
                        }
                        MENU_CLICK();
                    }
                    gPauseRepeatDelay = 2;
                }
                /* The quit prompt reuses the Options and Quit positions for No and Yes. */
                if (KEY(PAD_A) || KEY(PAD_B) || (KEY(PAD_START) && !gPauseStartHeld)) {
                    if (!gPauseRepeatDelay) {
                        switch (gPauseCursor) {
                        case PAUSE_RESUME:
                            gamePause(PAUSE_OFF);
                            MENU_CLICK();
                            gPauseStartHeld = 1;
                            gPauseCursor = PAUSE_RESUME;
                            break;
                        case PAUSE_QUIT: /* also PAUSE_QUIT_YES */
                            if (gQuitAsked) {
                                gQuitAsked = 0;
                                gScreenBlackFrames = 2;
                                levelRequest(LEVEL_MENU);
                                menuRequestMissions();
                                gPauseCursor = PAUSE_RESUME;
                            } else {
                                gQuitAsked = 1;
                                gPauseCursor = PAUSE_QUIT_NO;
                                MENU_CLICK();
                            }
                            break;
                        case PAUSE_SECRETS:
                            gPauseCursor = PAUSE_RESUME;
                            MENU_CLICK();
                            break;
                        case PAUSE_OPTIONS: /* also PAUSE_QUIT_NO */
                            if (gQuitAsked) {
                                gQuitAsked = 0;
                                gPauseCursor = PAUSE_RESUME;
                            } else {
                                gPauseOptionsActive = 1;
                                gDiagramSlide = 0.0f;
                                gPauseMenuActive = 0;
                                gOptionsCursor = OPTION_ROW_HUD;
                                gPauseCursor = PAUSE_RESUME;
                            }
                            MENU_CLICK();
                            break;
                        }
                    }
                    gPauseRepeatDelay = 2;
                }
                /* A separate button combination changes the craft used over the Skyhook. */
                if (KEY(PAD_LEFT) && KEY(PAD_C_DOWN) && KEY(PAD_C_RIGHT) && KEY(PAD_C_LEFT)
                    && KEY(PAD_L) && KEY(PAD_R)) {
                    if (gStickYSum > 1.0) {
                        gShipCraft++;
                        if (gShipCraft > CRAFT_TIE) {
                            gShipCraft = CRAFT_TIE;
                        }
                    }
                    if (gStickYSum < -1.0) {
                        gShipCraft--;
                        if (gShipCraft < CRAFT_OUTRIDER) {
                            gShipCraft = CRAFT_OUTRIDER;
                        }
                    }
                }
                if (gPauseRepeatDelay > 0) {
                    gPauseRepeatDelay--;
                }
                /* The Wampa Stompa code: these buttons and the stick half way to one side, 5 s each, right first.
                 * When the code is complete, or during the opening (LEVEL_TITLE), they open the cheat menu. */
                if (KEY(PAD_C_UP) && KEY(PAD_C_DOWN) && KEY(PAD_C_RIGHT) && KEY(PAD_C_LEFT)
                    && KEY(PAD_Z) && KEY(PAD_L) && KEY(PAD_R) && KEY(PAD_LEFT)
                    && DABS(STICK_X) > 0.25 && DABS(STICK_X) < 0.75) {
                    gPauseCheatHoldTime += gFrameSeconds;
                    if (gPauseCheatHoldTime > 5.0) {
                        if (STICK_X < 0) {
                            if (gCheatCodeStep & 1) {
                                gCheatCodeStep++;
                            }
                            MENU_CLICK();
                        } else {
                            if (!(gCheatCodeStep & 1)) {
                                gCheatCodeStep++;
                            }
                            MENU_CLICK();
                        }
                        gPauseCheatHoldTime = 0.0f;
                    } else if (playerApplySecretName() || gLevel == LEVEL_TITLE) {
                        gamePause(PAUSE_ON);
                        gCheatMenuActive = 1;
                        return;
                    }
                } else {
                    gPauseCheatHoldTime = 0.0f;
                }
                if (gStickYSum > 1.0 || gStickYSum < -1.0) {
                    gStickYSum = 0.0f;
                }
                return;
            } else if (gPauseOptionsActive) {
                /* The pause menu adds a controls row to the usual options. */
                exitOptions = 0;
                if (KEY(PAD_UP) || gStickYSum > 1.0) {
                    if (!gPauseRepeatDelay) {
                        gOptionsCursor--;
                        if (gOptionsCursor < 0) {
                            gOptionsCursor = OPTION_ROWS - 1;
                        }
                        MENU_CLICK();
                    }
                    gPauseRepeatDelay = 2;
                }
                if (KEY(PAD_DOWN) || gStickYSum < -1.0) {
                    if (!gPauseRepeatDelay) {
                        gOptionsCursor++;
                        if (gOptionsCursor > OPTION_ROWS - 1) {
                            gOptionsCursor = OPTION_ROW_RETURN;
                        }
                        MENU_CLICK();
                    }
                    gPauseRepeatDelay = 2;
                }
                /* Use A or right to advance and B or left to go back. */
                if (KEY(PAD_A) || KEY(PAD_B) || KEY(PAD_LEFT) || KEY(PAD_RIGHT)
                    || ((STICK_X > 0.45 || -STICK_X > 0.45) && (STICK_X > STICK_Y || -STICK_X > STICK_Y))) {
                    if (!gPauseRepeatDelay) {
                        if (KEY(PAD_A) || KEY(PAD_RIGHT) || STICK_X > 0.25) {
                            dirStep = 1;
                        } else {
                            dirStep = -1;
                        }
                        switch (gOptionsCursor) {
                        case OPTION_ROW_RETURN:
                            exitOptions = 1;
                            MENU_CLICK();
                            break;
                        case OPTION_ROW_HUD:
                        case OPTION_ROW_SEEKER:
                        case OPTION_ROW_SFX:
                        case OPTION_ROW_MUSIC:
                        case OPTION_ROW_PANNING:
                        case OPTION_ROW_CONTROLS:
                            /* On the bike, cycle only Standard, Traditional and Alternate. For the other vehicles
                             * pauseDraw in status_draw.c limits the choice, when it shows the diagram. */
                            if (actorCount(KIND_BIKE) > 0 && gOptionsCursor == OPTION_ROW_CONTROLS) {
                                if (dirStep > 0) {
                                    layoutPair = OPTION_GET(gOptionsCursor) / 2;
                                    if (layoutPair == 0) {
                                        OPTION_SET(gOptionsCursor, CONTROL_TRADITIONAL);
                                    } else if (layoutPair == 1) {
                                        OPTION_SET(gOptionsCursor, CONTROL_ALTERNATE);
                                    } else if (layoutPair == 2) {
                                        OPTION_SET(gOptionsCursor, CONTROL_STANDARD);
                                    } else {
                                        OPTION_SET(gOptionsCursor, CONTROL_STANDARD);
                                    }
                                } else if (dirStep < 0) {
                                    layoutPair = OPTION_GET(gOptionsCursor) / 2;
                                    if (layoutPair == 0) {
                                        OPTION_SET(gOptionsCursor, CONTROL_ALTERNATE);
                                    } else if (layoutPair == 1) {
                                        OPTION_SET(gOptionsCursor, CONTROL_STANDARD);
                                    } else if (layoutPair == 2) {
                                        OPTION_SET(gOptionsCursor, CONTROL_TRADITIONAL);
                                    } else {
                                        OPTION_SET(gOptionsCursor, CONTROL_ALTERNATE);
                                    }
                                }
                            } else {
                                OPTION_SET(gOptionsCursor, OPTION_GET(gOptionsCursor) + dirStep);
                                /* As in the main menu, PAL reads column 15 before wrapping. */
                                if (gOptionChoices[gOptionsCursor][OPTION_GET(gOptionsCursor)] == OPTION_END) {
                                    OPTION_SET(gOptionsCursor, 0);
                                }
                                if (OPTION_GET(gOptionsCursor) < 0 || OPTION_GET(gOptionsCursor) >= 15) {
                                    OPTION_SET(gOptionsCursor, 0);
                                    while (gOptionChoices[gOptionsCursor][OPTION_GET(gOptionsCursor) + 1]
                                           != OPTION_END) {
                                        OPTION_SET(gOptionsCursor, OPTION_GET(gOptionsCursor) + 1);
                                    }
                                }
                            }
                            optionsApply();
                            MENU_CLICK();
                            break;
                        }
                    }
                    gPauseRepeatDelay = 2;
                }
                /* Start also leaves options. Apply and save the settings before restoring the pause menu. */
                if (KEY(PAD_START)) {
                    if (!gPauseRepeatDelay) {
                        exitOptions = 1;
                        MENU_CLICK();
                    }
                    gPauseRepeatDelay = 2;
                }
                if (exitOptions) {
                    optionsApply();
                    gSave.data.checkInverse = ~++gSave.data.check;
                    saveWrite();
                    gPauseCursor = PAUSE_RESUME;
                    gPauseMenuActive = 1;
                    gPauseOptionsActive = 0;
                    gDiagramSlide = 0.0f;
                }
                if (gPauseRepeatDelay > 0) {
                    gPauseRepeatDelay--;
                }
                if (gStickYSum > 1.0 || gStickYSum < -1.0) {
                    gStickYSum = 0.0f;
                }
                return;
            }
        }
        /* A new press of Start pauses the game, unless a text covers the screen. */
        if (!gOverlayKind && gameIsPaused() != PAUSE_ON && gGameState == GAME_RUNS) {
            if (KEY(PAD_START)) {
                if (!gPauseStartHeld) {
                    gPauseStartHeld = 1;
                    gamePause(PAUSE_TOGGLE);
                    if (gPauseRule != PAUSE_RULE_NEVER) {
                        MENU_CLICK();
                    }
                }
            } else {
                gPauseStartHeld = 0;
            }
        }
    }
}
