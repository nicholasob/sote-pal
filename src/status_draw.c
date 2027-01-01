#include "actor.h"
#include "actor_kinds.h"
#include "actor_update.h"
#include "angles.h"
#include "area.h"
#include "camera.h"
#include "control_layout.h"
#include "debug_display.h"
#include "frame_time.h"
#include "level.h"
#include "level_state.h"
#include "menu.h"
#include "overlay.h"
#include "pause.h"
#include "render.h"
#include "screen.h"
#include "sprite_draw.h"
#include "stream.h"
#include "texts.h"
#include "libc/print.h"

/*
 * What is drawn over everything: the pause menu, the bonus screen, the keyboard for names and the displays for the
 * makers.
 *
 * guess: the frame queue and status display share one data section. The pointer table follows the three shorts.
 */

typedef struct Frame {
    short left, top, right, bottom;
} Frame;

#define FRAME_LIMIT 15

/* guess: the debug display settings belonged with the frame counter. */
short gDebugDisplayMode = DEBUG_DISPLAY_OFF; /* DEBUG_DISPLAY_* */
short gFrameRate = 30;          /* rounded frame rate */
short gStatusBoxCount = 0;      /* number of queued border boxes */

/* guess: these two words belong here. The renderer sets both. */
unsigned int gStarDrawCycles;   /* last cycle count around starsDraw, displayed as RSP time */
int gGraphicsBusy;              /* 1 if the chips were still drawing when renderFrameFinish came: shown as G, else L */
Frame gStatusBoxes[16];         /* queued border box rectangles drawn with # and $ glyphs */
/* guess: same capacity as the frames. Only the first 15 colors are written. */
Color gStatusBoxColors[16];

/* Resets the recorded drawing cycle counter during render setup. */
void statusInit(void)
{
    gStarDrawCycles = 0;
}

/* Queue a border for statusDrawBoxes if room remains. */
void statusQueueBox(short left, short top, short right, short bottom,
                    short red, short green, short blue, short alpha)
{
    if (gStatusBoxCount < FRAME_LIMIT) {
        gStatusBoxes[gStatusBoxCount].left = left;
        gStatusBoxes[gStatusBoxCount].top = top;
        gStatusBoxes[gStatusBoxCount].right = right;
        gStatusBoxes[gStatusBoxCount].bottom = bottom;
        gStatusBoxColors[gStatusBoxCount].red = red;
        gStatusBoxColors[gStatusBoxCount].green = green;
        gStatusBoxColors[gStatusBoxCount].blue = blue;
        gStatusBoxColors[gStatusBoxCount].alpha = alpha;
        gStatusBoxCount++;
    }
}

#define FRAME_COLUMN_WIDTH 32
#define FRAME_ROW_HEIGHT 16

/* Draws the frames with the characters # and $ and forgets them. */
void statusDrawBoxes(Gfx **gfx)
{
    int i;
    int j;
    int columns, rows;
    int x, y;
    char horizontal[256];       /* guess: same capacity as the menu text buffers. */
    unsigned char unused[0x200]; /* guess: PAL leaves this space below the string untouched. */

    for (i = 0; i < gStatusBoxCount; i++) {
        textSetColor(gStatusBoxColors[i].red, gStatusBoxColors[i].green,
                     gStatusBoxColors[i].blue, gStatusBoxColors[i].alpha);
        columns = (gStatusBoxes[i].right - gStatusBoxes[i].left) / FRAME_COLUMN_WIDTH;
        rows = (gStatusBoxes[i].bottom - gStatusBoxes[i].top) / FRAME_ROW_HEIGHT;

        /* Both horizontal edges use this string, even when no full column fits. */
        for (j = 0; j < columns; j++) horizontal[j] = '#';
        horizontal[j] = '\0';

        x = gStatusBoxes[i].left;
        y = gStatusBoxes[i].top - 1;
        textSetPosition((short)x, y - 1);
        textDraw(gfx, horizontal);
        y += rows * FRAME_ROW_HEIGHT;
        textSetPosition((short)x, y);
        textDraw(gfx, horizontal);

        x = gStatusBoxes[i].left - 1;
        y = gStatusBoxes[i].top;
        for (j = 0; j < rows; j++) {
            textSetPosition((short)(x - 1), (short)y);
            textDraw(gfx, "$");
            textSetPosition((short)(x + columns * FRAME_COLUMN_WIDTH), (short)y);
            textDraw(gfx, "$");
            y += FRAME_ROW_HEIGHT;
        }
    }
    gStatusBoxCount = 0;
}

#define CYCLES_TO_USEC_SIGNED(cycles) (((long long)(cycles) * 1000000) / gCounterRate)

#define PLAY_BONUS_SFX(a)                                                           \
    do {                                                                            \
        ratio = (a) / 255.0;                                                        \
        pitch = (float)(ratio * 0.25 + 0.5);                                        \
        vol = (int)((ratio + 0.5) * 25000.0);                                       \
        soundPlay(SOUND_MOTOR, 7, pitch, vol, 1);                                          \
    } while (0)

/* Each controller diagram label uses four bytes at 0x800DDDCC and onward. */
typedef struct ButtonLabel {
    unsigned char x;
    unsigned char y;
    unsigned char align;
    unsigned char bit;
} ButtonLabel;

/* Strings for the pause menu, bonus screen, keyboard and control diagram. */
extern char gBuildVersion[];    /* version string */

extern char gTextLife[];                /* "Life" */
extern char gTextLives[];               /* "Lives" */
extern char gTextLevelComplete[];       /* "~cLevel Complete" */
extern char gTextNo[];                  /* "~cNO" */
extern char gTextPressStartToUpdate[];  /* "~cPress Start to Update Player Data" */
extern char gTextSavedData[];           /* "~cPreviously Saved Data" */
extern char gTextUpdateData[];          /* "~cUpdate Data?           " */
extern char gTextUpperCaseHint[];       /* case toggle hint shown in lowercase mode */
extern char gTextLowerCaseHint[];       /* same text at another address, shown in uppercase mode */
extern char gTextLetterHint[];          /* choose a letter hint */
extern char gTextYes[];                 /* "~cYES" */
extern char gTextSpace[];               /* "~cspace" */
extern char gTextCancel[];              /* "~rcancel" */
extern char gTextEnd[];                 /* "~rend" */
extern char gTextTimeAllDay[];          /* "~s~cAll Day" */
extern char gTextChallengePointBonus[]; /* "~s~cChallenge Point Bonus:" */
extern char gTextChallengePoints[];     /* "~s~cChallenge Points:" */
extern char gTextDifficultyEasy[];      /* "~s~cDifficulty: Easy" */
extern char gTextDifficultyHard[];      /* "~s~cDifficulty: Hard" */
extern char gTextDifficultyJedi[];      /* "~s~cDifficulty: Jedi" */
extern char gTextDifficultyMedium[];    /* "~s~cDifficulty: Medium" */
extern char gTextIncreasingLives[];     /* "~s~cIncreasing lives to minimum" */
extern char gTextPlayer[];              /* "~s~cPlayer:" */
extern char gTextTime[];                /* "~s~cTime" */
extern char gTextTotalLives[];          /* "~s~cTotal Lives:" */
extern char gTextControlMove[];         /* "~~Move" */
extern char gTextNoController[];        /* "~o~cNo Controller" */
extern char gTextCompleteEchoBase[];
extern char gTextCompleteGall[];
extern char gTextCompleteFreighter[];
extern char gTextCompleteFreighter2[];
extern char gTextCompletePalace[];

extern char gTextSecretOnFootCamera[];
extern char gTextSecretSkyhookCamera[];
extern char gTextSecretCrouch[];
extern char gTextSecretWampas[];
extern char gTextAdvancedFlight[];
extern char gTextInvertedFlight[];
extern char gTextViewLock[];
extern char gTextControlNothing[];
extern char gTextControlAccelerate[];
extern char gTextControlActivate[];
extern char gTextControlAimLook[];
extern char gTextControlAutolevel[];
extern char gTextControlBrakes[];
extern char gTextControlCamera[];
extern char gTextControlDecelerate[];
extern char gTextControlDuck[];
extern char gTextControlFire[];
extern char gTextControlHarpoon[];
extern char gTextControlJetpack[];
extern char gTextControlJump[];
extern char gTextControlLeftBrake[];
extern char gTextControlLeftKick[];
extern char gTextControlMissile[];
extern char gTextControlPause[];
extern char gTextControlRollLeft[];
extern char gTextControlRollRight[];
extern char gTextControlRoll[];
extern char gTextControlRightBrake[];
extern char gTextControlRightKick[];
extern char gTextControlStrafeLeft[];
extern char gTextControlStrafeRight[];
extern char gTextControlStrafe[];
extern char gTextControlThrust[];
extern char gTextControlWeapon[];

#define PAUSE_SECRET_COUNT 4    /* SECRET_VIEW through SECRET_WAMPAS */
#define DIAGRAM_BUTTON_COUNT 12 /* labeled controls on the pause controller diagram */

/* Indices into gDiagramActionLabels and ControlLayout.words by control group. */
#define DIAGRAM_LABEL_VIEW_LOCK 0
#define DIAGRAM_LABEL_INVERTED 1
#define DIAGRAM_LABEL_ADVANCED 2
#define DIAGRAM_LABEL_COMMON_FIRST 3
#define DIAGRAM_LABEL_HUMAN_FIRST 12
#define DIAGRAM_LABEL_SPEEDER_FIRST 24
#define DIAGRAM_LABEL_BIKE_FIRST 31
#define DIAGRAM_LABEL_TURRET_FIRST 36
#define DIAGRAM_LABEL_FIGHTER_FIRST 39

#define OPTION_VALUE(row) (((signed char)SLOT.options[(row) / 2] >> (((row) & 1) * 4)) & 0xF)
#define CONTROLS_OPTION ((signed char)SLOT.options[OPTION_BYTE_CONTROLS] & 0xF)

/* Four unlockable hints in secret number order. */
char *gPauseSecretLabels[PAUSE_SECRET_COUNT] = {
    gTextSecretOnFootCamera, gTextSecretSkyhookCamera, gTextSecretCrouch, gTextSecretWampas
};
/* Action label strings for the controller diagram, indexed like ControlLayout.words. */
char *gDiagramActionLabels[CONTROL_WORDS] = {
    gTextViewLock, gTextInvertedFlight, gTextAdvancedFlight,
    gTextControlPause, gTextControlMove, gTextControlNothing, gTextControlNothing, gTextControlNothing,
    gTextControlCamera, gTextControlNothing, gTextControlNothing, gTextControlNothing,
    /* on foot */
    gTextControlFire, gTextControlJump, gTextControlAimLook, gTextControlStrafe,
    gTextControlStrafeLeft, gTextControlStrafeRight, gTextControlActivate, gTextControlDuck,
    gTextControlJetpack, gTextControlThrust, gTextControlWeapon, gTextControlCamera,
    /* speeder */
    gTextControlBrakes, gTextControlLeftBrake, gTextControlRightBrake, gTextControlThrust,
    gTextControlHarpoon, gTextControlCamera, gTextControlFire,
    /* bike */
    gTextControlBrakes, gTextControlAccelerate, gTextControlCamera, gTextControlLeftKick, gTextControlRightKick,
    /* turret */
    gTextControlFire, gTextControlMissile, gTextControlCamera,
    /* fighter */
    gTextControlDecelerate, gTextControlAccelerate, gTextControlCamera, gTextControlFire, gTextControlMissile,
    gTextControlRoll, gTextControlRollLeft, gTextControlRollRight, gTextControlAutolevel
};

/* A value of 100 selects the fixed stick caption in place of a button index. */
#define FIXED_CAPTION 100
/* Position, alignment ('c' center, 'r' right, '~' left) and PAD_* bit or FIXED_CAPTION of each label in the diagram. */
ButtonLabel gDiagramButtonLabels[DIAGRAM_BUTTON_COUNT] = {
    {156,  47, 'c', PAD_START},     { 80,  59, 'r', PAD_L},         {235,  59, '~', PAD_R},
    {235,  86, '~', PAD_C_UP},      {235, 126, '~', PAD_C_DOWN},    {235, 101, '~', PAD_C_RIGHT},
    {193,  49, '~', PAD_C_LEFT},    { 53, 105, 'c', PAD_UP},        {235, 180, '~', PAD_A},
    {175, 205, '~', PAD_B},         {122, 205, 'c', PAD_Z},         { 75, 139, 'r', FIXED_CAPTION}
};

/* Draws the pause menu, game secrets, quit prompt, pause options, and controller diagram. */
void pauseDraw(Gfx **gfx)
{
    int i;
    int j;
    int diff;
    int count;
    int hours;
    int mins;
    int secs;
    int match;
    float x;
    char *levelName;
    char **labels;
    int bit;
    int kind;
    int alpha;
    float fy;
    float slide;
    char buf[256];
    char scratchBuf[256];
    int xPos;
    int yPos;

    /* Darken the paused scene, fading to solid black as the controls diagram appears. */
    alpha = (int)(55.0f * gDiagramSlide + 200.0f);
    if (alpha < 200) {
        alpha = 200;
    }
    if (alpha > 255) {
        alpha = 255;
    }
    overlaySetPosition(COVER_RED_GREEN, 0, 0);
    overlaySetPosition(COVER_BLUE_ALPHA, 0, (short)alpha);
    if (gPauseMenuActive != 0) {
        if (gPauseCursor == PAUSE_SECRETS) {
            /* Draw the four Game Secrets cards (bright when unlocked, dim when locked). */
            fy = 22.0f;
            for (i = 0; i < PAUSE_SECRET_COUNT; i++) {
                float nextY = fy + 52.0f;   /* guess: a name of its own */

                if (secretIsUnlocked(i + SECRET_VIEW) != 0) {
                    x = 160.0f;
                    textSetColor(255, 255, 0, 255);
                    textSetPosition((short)x, (short)fy);
                    textDraw(gfx, gPauseSecretLabels[i]);
                    overlayAddBox(32, (short)(fy - 4.0f), 288, (short)(nextY - 8.0f),
                                  255, 255, 0, 255);
                } else {
                    overlayAddBox(32, (short)(fy - 4.0f), 288, (short)(nextY - 8.0f),
                                  128, 128, 0, 255);
                }
                fy += 52.0f;
            }
        } else {
            /* Draw player name, difficulty, elapsed time, and challenge points summary box. */
            overlayAddBox(64, 35, 256, 83, 80, 160, 80, 255);
            textSetColor(80, 160, 80, 255);
            xPos = 160;
            yPos = 36;
            textSetPosition(xPos, yPos);
            formatText(buf, "%s %s", gTextPlayer, SLOT.name);
            textDraw(gfx, buf);
            diff = SLOT.difficulty;
            if (diff == DIFFICULTY_NONE) {
                diff = MEDIUM;
            }
            textSetPosition(160, 48);
            if (diff == EASY) {
                formatText(buf, gTextDifficultyEasy);
            } else if (diff == MEDIUM) {
                formatText(buf, gTextDifficultyMedium);
            } else if (diff == HARD) {
                formatText(buf, gTextDifficultyHard);
            } else if (diff == JEDI) {
                formatText(buf, gTextDifficultyJedi);
            }
            textDraw(gfx, buf);
            if (gLevelTime > 0.0) {
                hours = (int)gLevelTime / 3600;
                mins = ((int)gLevelTime - hours * 3600) / 60;
                secs = (int)gLevelTime - mins * 60 - hours * 3600;
                mins %= 60;
                secs %= 60;
                textSetColor(80, 160, 80, 255);
                textSetPosition(160, 60);
                formatText(scratchBuf, "%d:%d%d:%d%d", hours, mins / 10, mins % 10, secs / 10, secs % 10);
                formatText(buf, "%s  %s", gTextTime, scratchBuf);
                textDraw(gfx, buf);
            }
            if (gChallengePointsTotal > 0) {
                textSetColor(80, 160, 80, 255);
                textSetPosition(160, 71);
                formatText(buf, "%s %d", gTextChallengePoints, gChallengePoints);
                textDraw(gfx, buf);
            }
        }
        /* The version display uses the same rows as the player name and difficulty. */
        if (gShowVersionOverlay != 0) {
            textSetColor(80, 160, 160, 255);
            textSetPosition(160, 48);
            formatText(buf, "~o~c%s", gBuildVersion);
            textDraw(gfx, buf);
            levelName = (char *)levelGetName(gLevel);
            if (levelName != 0 && levelName[0] != '\0') {
                textSetColor(80, 160, 160, 255);
                textSetPosition(160, 36);
                formatText(buf, "~o~c%s", levelName);
                textDraw(gfx, buf);
            }
        }
        /* Show the quit prompt or the regular pause choices, highlighting the selection. */
        if (gQuitAsked != 0) {
            for (i = 0; gPauseQuitLabels[i][0] != '\0'; i++) {
                if (i == gPauseCursor) {
                    textSetColor((short)(int)(RANDOM_RANGE(0.5, 1.0) * 150.0),
                                 (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                                 (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                                 255);
                } else {
                    textSetColor(64, 128, 128, 255);
                }
                textSetPosition(160, (short)(i * 240 * 0.075 + 96.0));
                textDraw(gfx, gPauseQuitLabels[i]);
            }
        } else if (gPauseCursor != PAUSE_SECRETS) {
            for (i = 0; gPauseLabels[i][0] != '\0'; i++) {
                if (i == PAUSE_SECRETS) {
                    textSetColor(200, 200, 0, 255);
                } else if (i == gPauseCursor) {
                    textSetColor((short)(int)(RANDOM_RANGE(0.5, 1.0) * 150.0),
                                 (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                                 (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                                 255);
                } else {
                    textSetColor(64, 128, 128, 255);
                }
                x = 160.0f;
                fy = i * 240 * 0.075 + 96.0;
                textSetPosition((short)x, (short)fy);
                if (i < PAUSE_SECRETS || secretIsUnlocked(SECRET_LIST) != 0) {
                    textDraw(gfx, gPauseLabels[i]);
                }
            }
        }
    } else if (gPauseOptionsActive != 0) {
        /* Fade in the diagram and move the Controls label and value when its row is highlighted. */
        if (gOptionsCursor == OPTION_ROW_CONTROLS) {
            gDiagramSlide += gFrameSeconds * 2.0f;
        } else {
            gDiagramSlide -= gFrameSeconds * 2.0f;
        }
        if (gDiagramSlide > 1.0) {
            gDiagramSlide = 1.0f;
        }
        if (gDiagramSlide < 0.0) {
            gDiagramSlide = 0.0f;
        }
        if (gDiagramSlide >= 1.0) {
            /* Identify the current vehicle, defaulting to the on-foot layout. */
            kind = KIND_HUMAN;
            if (actorCount(KIND_BIKE) > 0) {
                kind = KIND_BIKE;
            } else if (actorCount(KIND_SPEEDER) > 0) {
                kind = KIND_SPEEDER;
            } else if (actorCount(KIND_SHIP_TURRET) > 0) {
                kind = KIND_SHIP_TURRET;
            } else if (actorCount(KIND_SHIP) > 0) {
                kind = KIND_SHIP;
            }
            /* Wrap layouts that the vehicle cannot use. The turret offers fewer choices. */
            if (kind == KIND_BIKE && CONTROLS_OPTION > CONTROL_STRAFE) {
                SET_CONTROLS_OPTION(CONTROL_ALTERNATE_ALT);
            }
            if (kind == KIND_SPEEDER && CONTROLS_OPTION > CONTROL_STRAFE) {
                SET_CONTROLS_OPTION(CONTROL_ALTERNATE_ALT);
            }
            if (kind == KIND_SHIP_TURRET && CONTROLS_OPTION > CONTROL_STRAFE) {
                SET_CONTROLS_OPTION(CONTROL_TRADITIONAL_ALT);
            }
            if (kind == KIND_SHIP && CONTROLS_OPTION > CONTROL_STRAFE) {
                SET_CONTROLS_OPTION(CONTROL_ALTERNATE_ALT);
            }
            if (kind == KIND_BIKE && CONTROLS_OPTION > CONTROL_ALTERNATE_ALT) {
                SLOT.options[OPTION_BYTE_CONTROLS] =
                    ((signed char)SLOT.options[OPTION_BYTE_CONTROLS] & 0xF0);
            }
            if (kind == KIND_SPEEDER && CONTROLS_OPTION > CONTROL_ALTERNATE_ALT) {
                SLOT.options[OPTION_BYTE_CONTROLS] =
                    ((signed char)SLOT.options[OPTION_BYTE_CONTROLS] & 0xF0);
            }
            if (kind == KIND_SHIP_TURRET && CONTROLS_OPTION > CONTROL_TRADITIONAL_ALT) {
                SLOT.options[OPTION_BYTE_CONTROLS] =
                    ((signed char)SLOT.options[OPTION_BYTE_CONTROLS] & 0xF0);
            }
            if (kind == KIND_SHIP && CONTROLS_OPTION > CONTROL_ALTERNATE_ALT) {
                SLOT.options[OPTION_BYTE_CONTROLS] =
                    ((signed char)SLOT.options[OPTION_BYTE_CONTROLS] & 0xF0);
            }
        }
        /* Fade the controller in while the option dividers and inactive rows fade out. */
        alpha = (int)(255.0f * gDiagramSlide);
        if (alpha > 0) {
            overlayDrawSprite(gfx, ENTRY_CONTROLLER, 80, 32, 255, 255, 255, alpha);
        }
        slide = gDiagramSlide;
        alpha = 255 - alpha;
        textSetPosition(64, 54);
        textSetColor(64, 64, 128, alpha);
        textDraw(gfx, "#");
        textSetPosition(256, 54);
        textSetColor(64, 64, 128, alpha);
        textDraw(gfx, "~r#");
        textSetPosition(160, 170);
        textSetColor(64, 64, 128, alpha);
        textDraw(gfx, "~c######");
        for (i = 0; gOptionRowLabels[i][0] != '\0'; i++) {
            if (i == gOptionsCursor) {
                textSetColor(128, 255, 255, 255);
            } else if (i == OPTION_ROW_CONTROLS) {
                textSetColor(64, 128, 128, 255);
            } else {
                textSetColor(64, 128, 128, alpha);
            }
            x = gOptionRowPositions[i].x;
            fy = gOptionRowPositions[i].y;
            if (i == OPTION_ROW_CONTROLS) {
                x += 10.0f * slide;
                fy += 50.0f * slide;
            }
            textSetPosition((short)x, (short)fy);
            if (alpha > 0 || i == gOptionsCursor) {
                textDraw(gfx, gOptionRowLabels[i]);
            }
            /* Move the Controls value toward its label and keep the selected value flashing. */
            if (i == gOptionsCursor) {
                textSetColor((short)(int)(RANDOM_RANGE(0.5, 1.0) * 150.0),
                             (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                             (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                             255);
            } else if (i == OPTION_ROW_CONTROLS) {
                textSetColor(64, 128, 128, 255);
            } else {
                textSetColor(64, 128, 128, alpha);
            }
            x = gOptionRowPositions[i].x;
            fy = gOptionRowPositions[i].y;
            if (i == OPTION_ROW_CONTROLS) {
                x -= 25.0f * slide;
                fy += 50.0f * slide;
            }
            textSetPosition((short)(x + 110.0f), (short)fy);
            if (alpha > 0 || i == gOptionsCursor) {
                if (i == OPTION_ROW_RETURN) {
                    textDraw(gfx, gOptionValueLabels[gOptionChoices[i][1]]);
                } else {
                    textDraw(gfx, gOptionValueLabels[gOptionChoices[i][OPTION_VALUE(i)]]);
                }
            }
        }
        if (gDiagramSlide >= 1.0) {
            /* Store the selected layout for the current player or vehicle in the slot. */
            if (kind == KIND_BIKE) {
                SLOT.controlLayouts[LAYOUT_OF_BIKE] = CONTROLS_OPTION;
            }
            if (kind == KIND_SPEEDER) {
                SLOT.controlLayouts[LAYOUT_OF_SPEEDER] = CONTROLS_OPTION;
            }
            if (kind == KIND_SHIP_TURRET) {
                SLOT.controlLayouts[LAYOUT_OF_TURRET] = CONTROLS_OPTION;
            }
            if (kind == KIND_SHIP) {
                SLOT.controlLayouts[LAYOUT_OF_SHIP] = CONTROLS_OPTION;
            }
            if (kind == KIND_HUMAN) {
                SLOT.controlLayouts[LAYOUT_OF_HUMAN] = CONTROLS_OPTION;
            }
            /* Give locked missions a traditional or standard layout based on the current choice. */
            if ((CONTROLS_OPTION == CONTROL_TRADITIONAL) ||
                (CONTROLS_OPTION == CONTROL_TRADITIONAL_ALT)) {
                if (missionIsUnlocked(MISSION_ECHO_BASE) == 0) {
                    SLOT.controlLayouts[LAYOUT_OF_HUMAN] = CONTROL_TRADITIONAL;
                }
                if (missionIsUnlocked(MISSION_ASTEROIDS) == 0) {
                    SLOT.controlLayouts[LAYOUT_OF_TURRET] = CONTROL_TRADITIONAL;
                }
                if (missionIsUnlocked(MISSION_BIKE_RACE) == 0) {
                    SLOT.controlLayouts[LAYOUT_OF_BIKE] = CONTROL_TRADITIONAL;
                }
                if (missionIsUnlocked(MISSION_SKYHOOK) == 0) {
                    SLOT.controlLayouts[LAYOUT_OF_SHIP] = CONTROL_TRADITIONAL;
                }
            } else {
                if (missionIsUnlocked(MISSION_ECHO_BASE) == 0) {
                    SLOT.controlLayouts[LAYOUT_OF_HUMAN] = CONTROL_STANDARD;
                }
                if (missionIsUnlocked(MISSION_ASTEROIDS) == 0) {
                    SLOT.controlLayouts[LAYOUT_OF_TURRET] = CONTROL_STANDARD;
                }
                if (missionIsUnlocked(MISSION_BIKE_RACE) == 0) {
                    SLOT.controlLayouts[LAYOUT_OF_BIKE] = CONTROL_STANDARD;
                }
                if (missionIsUnlocked(MISSION_SKYHOOK) == 0) {
                    SLOT.controlLayouts[LAYOUT_OF_SHIP] = CONTROL_STANDARD;
                }
            }
            /* Show the applicable view or flight setting in the middle of the diagram. */
            labels = gDiagramActionLabels;
            if (kind == KIND_HUMAN &&
                gControlLayouts[CONTROLS_OPTION].keys.viewLock != 0) {
                textSetPosition(160, 130);
                textSetColor(130, 115, 200, 255);
                textDraw(gfx, labels[DIAGRAM_LABEL_VIEW_LOCK]);
            }
            if (kind != KIND_HUMAN && kind != KIND_BIKE) {
                if (kind == KIND_SHIP) {
                    if (gControlLayouts[CONTROLS_OPTION].keys.advancedFlight != 0) {
                        textSetPosition(160, 130);
                        textSetColor(0, 128, 255, 255);
                        textDraw(gfx, labels[DIAGRAM_LABEL_ADVANCED]);
                    } else if (gControlLayouts[CONTROLS_OPTION].keys.invertedFlight != 0) {
                        textSetPosition(160, 130);
                        textSetColor(255, 128, 0, 255);
                        textDraw(gfx, labels[DIAGRAM_LABEL_INVERTED]);
                    }
                } else if (gControlLayouts[CONTROLS_OPTION].keys.invertedFlight != 0) {
                    textSetPosition(160, 130);
                    textSetColor(255, 128, 0, 255);
                    textDraw(gfx, labels[DIAGRAM_LABEL_INVERTED]);
                }
            }
            /* Find up to two common or vehicle-specific actions for each button. The stick has a fixed caption. */
            for (i = 0; i < DIAGRAM_BUTTON_COUNT; i++) {
                buf[0] = '\0';
                count = 0;
                bit = gDiagramButtonLabels[i].bit;
                if (bit == FIXED_CAPTION) {
                    formatText(buf, gTextControlMove);
                } else {
                    bit = 1 << bit;
                    for (j = DIAGRAM_LABEL_COMMON_FIRST; j < CONTROL_WORDS && count < 2; j++) {
                        match = 0;
                        if (kind == KIND_HUMAN &&
                            (j < DIAGRAM_LABEL_HUMAN_FIRST ||
                             (j >= DIAGRAM_LABEL_HUMAN_FIRST && j < DIAGRAM_LABEL_SPEEDER_FIRST))) {
                            match = 1;
                        }
                        if (kind == KIND_BIKE &&
                            (j < DIAGRAM_LABEL_HUMAN_FIRST ||
                             (j >= DIAGRAM_LABEL_BIKE_FIRST && j < DIAGRAM_LABEL_TURRET_FIRST))) {
                            match = 1;
                        }
                        if (kind == KIND_SPEEDER &&
                            (j < DIAGRAM_LABEL_HUMAN_FIRST ||
                             (j >= DIAGRAM_LABEL_SPEEDER_FIRST && j < DIAGRAM_LABEL_BIKE_FIRST))) {
                            match = 1;
                        }
                        if (kind == KIND_SHIP_TURRET &&
                            (j < DIAGRAM_LABEL_HUMAN_FIRST ||
                             (j >= DIAGRAM_LABEL_TURRET_FIRST && j < DIAGRAM_LABEL_FIGHTER_FIRST))) {
                            match = 1;
                        }
                        if (kind == KIND_SHIP &&
                            (j < DIAGRAM_LABEL_HUMAN_FIRST ||
                             (j >= DIAGRAM_LABEL_FIGHTER_FIRST && j < CONTROL_WORDS))) {
                            match = 1;
                        }
                        /* Put a second action on its own line. The ship places the slash on that line too. */
                        if (match && (gControlLayouts[CONTROLS_OPTION].words[j] & bit)) {
                            if (count == 0) {
                                formatText(buf, labels[j]);
                            } else {
                                formatText(scratchBuf, buf);
                                if (kind == KIND_SHIP) {
                                    formatText(buf, "%s~n /%s", scratchBuf, labels[j]);
                                } else {
                                    formatText(buf, "%s/~n %s", scratchBuf, labels[j]);
                                }
                            }
                            count++;
                        }
                    }
                }
                if (buf[0] != '\0') {
                    textSetPosition((short)((float)gDiagramButtonLabels[i].x + 2.0f),
                                    (short)((float)gDiagramButtonLabels[i].y + -31.0f));
                    textSetColor(0, 200, 0, 255);
                    buf[1] = gDiagramButtonLabels[i].align;
                    textDraw(gfx, buf);
                }
            }
        }
    }
}

/* Draws the timed Level Complete bonus screen and save-update prompt. */
void statusDrawBonusScreen(Gfx **gfx)
{
    float elapsed;
    float threshold;
    int x;
    int y;
    int r;
    int g;
    int b;
    int alpha;
    short headerAlpha;
    char buf[256];
    char timeText[256];
    int xPos;
    int yPos;
    int rawAlpha;
    double ratio;
    float pitch;
    int vol;
    int minsTens;
    int minsOnes;
    int mins;
    int secs;
    int hours;
    int lives;
    int minLives;
    int savedTime;
    int savedLives;
    int savedPoints;

    /* Fade in the heading and horizontal dividers over the first two seconds. */
    elapsed = 9.5 - gBonusScreenTime;
    threshold = 0.0f;
    x = 160;
    if (elapsed > threshold) {
        alpha = (int)((elapsed - threshold) * 0.5 * 255.0);
        if (alpha > 255) {
            alpha = 255;
        }
        headerAlpha = alpha;
        r = 128;
        g = 32;
        b = 32;
        textSetColor(r, g, b, headerAlpha);
        formatText(buf, "~c_______________________________________");
        textSetPosition(x, 20);
        textDraw(gfx, buf);
        formatText(buf, "~c_______________________________________");
        textSetPosition(x, 60);
        textDraw(gfx, buf);
        textSetColor(r, g, b, headerAlpha);
        formatText(buf, "~c__________________________________");
        textSetPosition(x, 40);
        textDraw(gfx, buf);
        textSetColor(255, 16, 64, headerAlpha);
        textSetPosition(x, 30);
        formatText(buf, gTextLevelComplete);
        textDraw(gfx, buf);
        textSetColor(r, g, b, headerAlpha);
        formatText(buf, "~c_____________________________________");
        textSetPosition(x, 135);
        textDraw(gfx, buf);
    }
    /* Reveal the player name first, then the elapsed level time if available. */
    threshold = 1.0;
    if (elapsed > threshold) {
        alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
        if (alpha > 255) {
            alpha = 255;
        } else if (alpha < 128) {
            PLAY_BONUS_SFX(alpha);
        }
        textSetColor(255, 64, 64, (short)alpha);
        textSetPosition(160, 50);
        formatText(buf, "%s %s", gTextMenuPlayer, SLOT.name);
        textDraw(gfx, buf);
    }
    y = 55;
    if (gLevelTime > 0.0) {
        threshold += 1.0;
        y += 20;
        if (elapsed > threshold) {
            alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
            if (alpha > 255) {
                alpha = 255;
            } else if (alpha < 128) {
                PLAY_BONUS_SFX(alpha);
            }
            hours = (int)gLevelTime / 3600;
            mins = ((int)gLevelTime - hours * 3600) / 60;
            secs = (int)gLevelTime - mins * 60 - hours * 3600;
            mins %= 60;
            secs %= 60;
            textSetColor(100, 100, 255, (short)alpha);
            textSetPosition(160, (short)y);
            minsTens = mins / 10;
            minsOnes = mins % 10;
            formatText(timeText, "%d:%d%d:%d%d", hours, minsTens, minsOnes, secs / 10, secs % 10);
            formatText(buf, "%s  %s", gTextTime, timeText);
            textDraw(gfx, buf);
        }
    }
    /* Only levels with challenge points show the tally and the bonus lives row. */
    if (gChallengePointsTotal > 0) {
        y += 15;
        threshold += 1.0;
        if (elapsed > threshold) {
            alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
            if (alpha > 255) {
                alpha = 255;
            } else if (alpha < 128) {
                PLAY_BONUS_SFX(alpha);
            }
            textSetColor(165, 165, 190, (short)alpha);
            textSetPosition(160, (short)y);
            formatText(buf, "%s %d %s %d", gTextChallengePoints, gChallengePoints, gTextOf, gChallengePointsTotal);
            textDraw(gfx, buf);
        }
        threshold += 1.0f;
        y += 15;
        if (elapsed > threshold) {
            alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
            if (alpha > 255) {
                alpha = 255;
            } else if (alpha < 128) {
                PLAY_BONUS_SFX(alpha);
            }
            if (gBonusLives > 0) {
                textSetColor(0, (short)(int)(RANDOM() * 122.0f + 128.0f), 0, (short)alpha);
            } else {
                textSetColor(0, 180, 0, (short)alpha);
            }
            textSetPosition(160, (short)y);
            if (gBonusLives == 1) {
                formatText(buf, "%s %ld %s", gTextChallengePointBonus, gBonusLives, gTextLife);
            } else {
                formatText(buf, "%s %ld %s", gTextChallengePointBonus, gBonusLives, gTextLives);
            }
            textDraw(gfx, buf);
        }
    }
    /* Preview the bonus and difficulty minimum until the actual lives count has been updated. */
    threshold += 1.0f;
    y += 15;
    if (elapsed > threshold) {
        alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
        if (alpha > 255) {
            alpha = 255;
        } else if (alpha < 128) {
            PLAY_BONUS_SFX(alpha);
        }
        textSetColor(0, 200, 0, (short)alpha);
        textSetPosition(160, (short)y);
        if (gBonusScreenTime <= 1.5) {
            lives = gLives;
        } else {
            lives = gLives + gBonusLives;
            if (gLevelState.difficulty == EASY) {
                minLives = 4;
            }
            if (gLevelState.difficulty == MEDIUM) {
                minLives = 3;
            }
            if (gLevelState.difficulty == HARD) {
                minLives = 2;
            }
            if (lives < minLives) {
                lives = minLives;
                textSetPosition(160, (short)(y - 4));
                textDraw(gfx, gTextIncreasingLives);
                textSetPosition(160, (short)(y + 8));
            }
            if (lives > 99) {
                lives = 99;
            }
        }
        formatText(buf, "%s %d", gTextTotalLives, lives + 1);
        textDraw(gfx, buf);
    }
    /* Shorten the wait once the prompt has faded in. The level logic holds the timer for input. */
    threshold += 1.5;
    if (elapsed > threshold) {
        rawAlpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
        alpha = rawAlpha;
        if (rawAlpha > 255 && gBonusScreenTime > 3.0) {
            gBonusScreenTime = 2.6f;
        }
        if (gBonusScreenTime > 2.4) {
            /* Show previously saved mission results and YES/NO update prompt if already cleared. */
            if (missionWasFinished() != 0) {
                savedTime = SLOT.times[missionSelectByLevel(gLevel)];
                savedPoints = SLOT.challengePoints[missionSelectByLevel(gLevel)];
                savedLives = SLOT.lives[missionSelectByLevel(gLevel) + 1];
                if (rawAlpha > 255) {
                    alpha = 255;
                } else if (rawAlpha < 128) {
                    PLAY_BONUS_SFX(rawAlpha);
                }
                y = 145;
                textSetColor(255, 64, 64, (short)alpha);
                textSetPosition(160, (short)y);
                formatText(buf, gTextSavedData);
                textDraw(gfx, buf);
                /* Show the saved time and points for this mission, and the lives carried into the next one. */
                y += 18;
                if (savedTime > MAX_LEVEL_SECONDS) {
                    formatText(buf, gTextTimeAllDay);
                } else {
                    hours = savedTime / 3600;
                    mins = (savedTime - hours * 3600) / 60;
                    secs = savedTime - mins * 60 - hours * 3600;
                    mins %= 60;
                    secs %= 60;
                    formatText(timeText, "%d:%d%d:%d%d", hours, mins / 10, mins % 10, secs / 10, secs % 10);
                    formatText(buf, "%s  %s", gTextTime, timeText);
                }
                textSetColor(100, 100, 255, (short)alpha);
                textSetPosition(160, (short)y);
                textDraw(gfx, buf);
                y += 15;
                textSetColor(165, 165, 190, (short)alpha);
                textSetPosition(160, (short)y);
                formatText(buf, "%s %d %s %d", gTextChallengePoints, savedPoints, gTextOf, gChallengePointsTotal);
                textDraw(gfx, buf);
                y += 15;
                textSetPosition(160, (short)y);
                textSetColor(0, 200, 0, (short)alpha);
                formatText(buf, "%s %d", gTextTotalLives, savedLives + 1);
                textDraw(gfx, buf);
                /* Flash the selected answer to the save replacement question. */
                y += 15;
                textSetColor(255, 64, 64, (short)alpha);
                textSetPosition(160, (short)y);
                formatText(buf, gTextUpdateData);
                textDraw(gfx, buf);
                if (gReplaceSave != 0) {
                    textSetColor((short)(int)(RANDOM() * 127.0f + 128.0f),
                                 (short)(int)(RANDOM() * 127.0f + 128.0f),
                                 (short)(int)(RANDOM() * 127.0f + 128.0f),
                                 (short)alpha);
                } else {
                    textSetColor(128, 64, 64, (short)alpha);
                }
                textSetPosition(193, (short)y);
                textDraw(gfx, gTextYes);
                if (gReplaceSave == 0) {
                    textSetColor((short)(int)(RANDOM() * 127.0f + 128.0f),
                                 (short)(int)(RANDOM() * 127.0f + 128.0f),
                                 (short)(int)(RANDOM() * 127.0f + 128.0f),
                                 (short)alpha);
                } else {
                    textSetColor(128, 64, 64, (short)alpha);
                }
                textSetPosition(220, (short)y);
                textDraw(gfx, gTextNo);
            } else {
                if (rawAlpha > 255) {
                    alpha = 255;
                } else if (rawAlpha < 128) {
                    PLAY_BONUS_SFX(rawAlpha);
                }
                textSetColor(255, 64, 64, (short)alpha);
                textSetPosition(160, 175);
                formatText(buf, gTextPressStartToUpdate);
                textDraw(gfx, buf);
            }
        }
    }
}

/* Letters and digits share the same cursor attraction and highlight tests. */
#define PULL_TO_KEY(keyX, keyY)                                                 \
    {                                                                           \
        if ((keyX) < gKeyboardCursor.x) {                                       \
            pullX = -30.0f;                                                     \
        }                                                                       \
        if ((keyX) > gKeyboardCursor.x + 1.0f) {                                \
            pullX = 30.0f;                                                      \
        }                                                                       \
        if ((keyY) < gKeyboardCursor.y) {                                       \
            pullY = -30.0f;                                                     \
        }                                                                       \
        if ((keyY) > gKeyboardCursor.y + 1.0f) {                                \
            pullY = 30.0f;                                                      \
        }                                                                       \
    }

#define HIGHLIGHT_KEY(key)                                                      \
    do {                                                                        \
        g = (int)(RANDOM() * 255.0f);                                           \
        b = (int)(RANDOM() * 255.0f);                                           \
        gKeyboardHoveredKey = (key);                                            \
    } while (0)

#define DRAW_TEXT_KEY(upper, first, other)                                      \
    do {                                                                        \
        if (upper) {                                                            \
            formatText(buf, "~c%c", (first) + i);                               \
        } else {                                                                \
            formatText(buf, "~c%c", (other) + i);                               \
        }                                                                       \
        g = 127;                                                                \
        b = 120;                                                                \
        dx = x - gKeyboardCursor.x;                                             \
        baseY = (short)y;                                                       \
        label.x = x;                                                            \
        label.y = baseY;                                                        \
        if (dx < 9.0f && -dx < 9.0f &&                                          \
            (dy = (y - 4) - gKeyboardCursor.y) < 9.0f && -dy < 9.0f) {          \
            PULL_TO_KEY(x, y - 3);                                              \
        }                                                                       \
        if (dx < 6.0f && -dx < 6.0f &&                                          \
            (dy = (y - 4) - gKeyboardCursor.y) < 6.0f && -dy < 6.0f) {          \
            HIGHLIGHT_KEY(buf[2]);                                              \
        }                                                                       \
        textSetPosition(label.x, label.y);                                      \
        textSetColor(36, (short)g, (short)b, 255);                              \
        textDraw(&dl, buf);                                                     \
    } while (0)

#define NEXT_KEY_ROW()                                                          \
    do {                                                                        \
        y = lineY + 15;                                                         \
        lineY = y;                                                              \
    } while (0)

#define OVER_KEY(keyX, halfWidth, halfHeight)                                                       \
    (((keyX) - gKeyboardCursor.x) < (halfWidth) && -((keyX) - gKeyboardCursor.x) < (halfWidth) &&   \
     ((y - 4) - gKeyboardCursor.y) < (halfHeight) && -((y - 4) - gKeyboardCursor.y) < (halfHeight))

/* Updates frame rate and draws debug, keyboard, bonus, stage-complete, pause, cheat, and box overlays. */
void statusDrawOverlays(Gfx **gfx, int statusCycles, int starCycles, int rdpCycles, int frameCycles)
{
    static int gStatusFrameCount = 0;       /* frames drawn */
    static float gStatusFrameRateCopy1 = 0; /* all three copies take the same new value */
    static float gStatusFrameRateCopy2 = 0;
    static float gStatusFrameRateCopy3 = 0;
    static float gStatusFrameRate = 0;      /* frames per second plus 0.5 */
    Gfx *dl;
    int hz;
    short mode;
    int rounded;
    int frameGroups;
    int i;
    int r;
    int g;
    int b;
    int a;
    int x;
    int y;
    int lineY;                              /* baseline of the current keyboard row */
    int col;
    int row;
    int cursorOffset;
    float pullX;
    float pullY;
    float sinVal;
    float cosVal;
    char buf[80];
    double sx;
    double sy;
    float dx;
    float dy;
    int columnX;
    int baseY;                              /* label baseline in glyph coordinates */
    Point label;                            /* position in glyph coordinates */
    int sector;
    Point upperLeft;                        /* opposite corners for each group of four dots */
    Point lowerRight;

    /* guess: one structure for the displayed microsecond counts and frame rate in Hz. */
    struct {
        unsigned long long dlTime;
        unsigned long long rspTime;
        unsigned long long rdpTime;
        unsigned long long frameTime;
        double rate;
    } timing;

    dl = *gfx;
    textSetMode(3);
    /* Keep an even rate for the position display. The timing display computes its own rate. */
    if ((int)CYCLES_TO_USEC_SIGNED(frameCycles) > 0) {
        gStatusFrameRate = 1000000.0f / CYCLES_TO_USEC_SIGNED(frameCycles) + 0.5;
        gStatusFrameRateCopy3 = gStatusFrameRate;
        gStatusFrameRateCopy2 = gStatusFrameRate;
        gStatusFrameRateCopy1 = gStatusFrameRate;
    }
    rounded = (int)(gStatusFrameRate + 0.5) + 1;
    hz = rounded & ~1;
    gFrameRate = hz;
    /* Draw debug timing or position overlay when enabled. */
    switch (gDebugDisplayMode) {
    case DEBUG_DISPLAY_TIMES:
        textSetColor(55, 255, 155, 255);
        textSetPosition(180, 200);
        /* The clock groups frames in sixties. The first three timings are status draw time, star draw time and zero. */
        frameGroups = gStatusFrameCount / 3600;
        formatText(buf, "time %02d:%02d:%02d", frameGroups, (gStatusFrameCount / 60) % 60, gStatusFrameCount % 60);
        textDraw(&dl, buf);
        textSetColor(255, 255, 255, 255);
        textSetPosition(150, 40);
        timing.dlTime = CYCLES_TO_USEC_SIGNED(statusCycles);
        formatText(buf, " dl time %d usec", (int)timing.dlTime);
        textDraw(&dl, buf);
        textSetPosition(150, 60);
        timing.rspTime = CYCLES_TO_USEC_SIGNED(starCycles);
        formatText(buf, "rsp time %d usec", (int)timing.rspTime);
        textDraw(&dl, buf);
        textSetPosition(150, 80);
        timing.rdpTime = CYCLES_TO_USEC_SIGNED(rdpCycles);
        formatText(buf, "rdp time %d usec", (int)timing.rdpTime);
        textDraw(&dl, buf);
        textSetPosition(150, 100);
        timing.frameTime = CYCLES_TO_USEC_SIGNED(frameCycles);
        formatText(buf, "frm time %d usec", (int)timing.frameTime);
        textDraw(&dl, buf);
        if ((int)CYCLES_TO_USEC_SIGNED(frameCycles) > 0) {
            textSetPosition(150, 120);
            timing.rate = 1000000.0f / (int)CYCLES_TO_USEC_SIGNED(frameCycles);
            formatText(buf, "frm rate %.0f Hz", timing.rate);
            textDraw(&dl, buf);
        }
        break;
    case DEBUG_DISPLAY_PLACE:
        {
            float fc = 128.0f;
            short c = (short)fc;
            textSetColor(c, 0, c, 255);
            textSetPosition(24, 60);
            formatText(buf, "%dx%d %d Hz %c", gScreenModes[gScreenMode].width, gScreenModes[gScreenMode].height, hz,
                       gGraphicsBusy != 0 ? 'G' : 'L');
            textDraw(&dl, buf);
            textSetColor(c, 0, c, 255);
            textSetPosition(24, 72);
            formatText(buf, "pos %.0f,%.0f,%.0f", gLevelState.camera.position[0], gLevelState.camera.position[1],
                       gLevelState.camera.position[2]);
            textDraw(&dl, buf);
            if (gCamera->area != 0 && *gCamera->area != 0) {
                textSetColor(c, 0, c, 255);
                textSetPosition(24, 84);
                sector = (*gCamera->area)->id;
                formatText(buf, "sector %d", sector);
                textDraw(&dl, buf);
            }
        }
        break;
    }
    /* Pulse the controller warning when disconnected; flag slow frames if debug and version displays are on. */
    if (gNoController != 0) {
        sinCosDegrees((float)(gPreviousTime * 180.0), &sinVal, &cosVal);
        sinVal = (sinVal + 1.0) * 0.5;
        cosVal = (cosVal + 1.0) * 0.5;
        r = (int)(255.0f * sinVal);
        g = (int)(255.0f * cosVal);
        sinCosDegrees((float)(gPreviousTime * 177.0), &sinVal, &cosVal);
        sinVal = (sinVal + 1.0) * 0.5;
        b = (int)(255.0f * sinVal);
        a = (int)(255.0f * cosVal);
        if (a < 0) {
            a = 0;
        }
        textSetColor((short)r, (short)g, (short)b, (short)a);
        textSetPosition(160, 180);
        textDraw(&dl, gTextNoController);
    }
    mode = gDebugDisplayMode;
    if (mode != DEBUG_DISPLAY_OFF && gameIsPaused() == PAUSE_OFF && gShowVersionOverlay != 0 && hz < 13) {
        textSetColor(255, 0, 0, 255);
        textSetPosition(160, 24);
        formatText(buf, "~cturtle %d %c", hz, gGraphicsBusy != 0 ? 'G' : 'L');
        textDraw(&dl, buf);
    }
    /* Lay out the letters in three rows. Only the full keyboard includes a row of digits. */
    if (gEnteringName != 0) {
        gKeyboardHoveredKey = '\0';
        overlayAddBox(64, 124, 256, 204, 64, 64, 128, 255);
        pullY = 0.0f;
        pullX = 0.0f;
        for (i = 0; i < 26; i++) {
            col = i % 9;
            columnX = col * 15;
            x = columnX + 98;
            row = i / 9;
            y = gKeyboardOrigin.y + row * 15;
            lineY = y;
            if (row == 2) {
                x += 7;
            }
            DRAW_TEXT_KEY(gKeyboardLettersOnly != 0 || gKeyboardUppercase != 0, 'A', 'a');
        }
        if (gKeyboardLettersOnly == 0) {
            NEXT_KEY_ROW();
            for (i = 0, x = 102; i < 10; i++) {
                DRAW_TEXT_KEY(gKeyboardUppercase != 0, '0', '0');
                x += 13;
            }
        }
        /* Build the two editing arrows from punctuation and give each its own hit area. */
        NEXT_KEY_ROW();
        baseY = y;
        label.y = baseY;
        x = 90;
        if (OVER_KEY(x, 9.0f, 9.0f)) {
            PULL_TO_KEY(x + 3, baseY - 1);
        }
        g = 180;
        b = 97;
        if (OVER_KEY(x, 6.0f, 6.0f)) {
            HIGHLIGHT_KEY(KEYBOARD_KEY_LEFT);
        }
        textSetColor(36, (short)g, (short)b, 255);
        label.x = x;
        textSetPosition(label.x, label.y);
        textDraw(&dl, "<");
        label.x = x + 2;
        textSetPosition(label.x, label.y);
        textDraw(&dl, "-");
        textSetPosition(label.x, (short)(y + 1));
        textDraw(&dl, "-");

        x += 20;
        g = 180;
        b = 97;
        if (OVER_KEY(x, 9.0f, 9.0f)) {
            PULL_TO_KEY(x + 2, baseY - 1);
        }
        if (OVER_KEY(x, 6.0f, 6.0f)) {
            HIGHLIGHT_KEY(KEYBOARD_KEY_RIGHT);
        }
        textSetColor(36, (short)g, (short)b, 255);
        label.x = x + 2;
        textSetPosition(label.x, label.y);
        textDraw(&dl, ">");
        label.x = x - 2;
        textSetPosition(label.x, label.y);
        textDraw(&dl, "-");
        textSetPosition(label.x, (short)(y + 1));
        textDraw(&dl, "-");

        /* Only the full keyboard accepts spaces. The last key reads Cancel in letters-only mode. */
        if (gKeyboardLettersOnly == 0) {
            x = 160;
            g = 180;
            b = 97;
            if (OVER_KEY(x, 25.0f, 9.0f)) {
                PULL_TO_KEY(x, baseY - 1);
            }
            if (OVER_KEY(x, 25.0f, 6.0f)) {
                HIGHLIGHT_KEY(' ');
            }
            textSetColor(36, (short)g, (short)b, 255);
            label.x = x;
            textSetPosition(label.x, label.y);
            textDraw(&dl, gTextSpace);
        }

        x = 230;
        g = 180;
        b = 97;
        if (OVER_KEY(x, 25.0f, 9.0f)) {
            PULL_TO_KEY(x - 10, baseY - 1);
        }
        if (OVER_KEY(x - 15, 15.0f, 6.0f)) {
            HIGHLIGHT_KEY(KEYBOARD_KEY_END);
        }
        if (gKeyboardDisabledKey == KEYBOARD_KEY_END) {
            g = 32;
            b = 32;
            if (gKeyboardDisabledKey == gKeyboardHoveredKey) {
                gKeyboardHoveredKey = '\0';
            }
        }
        textSetColor(36, (short)g, (short)b, 255);
        label.x = x;
        textSetPosition(label.x, label.y);
        if (gKeyboardLettersOnly != 0) {
            textDraw(&dl, gTextCancel);
        } else {
            textDraw(&dl, gTextEnd);
        }
        /* Show case and selection hints where available, then pull a resting cursor toward a nearby key. */
        textSetColor(64, 64, 64, 255);
        textSetPosition(160, 210);
        if (gKeyboardLettersOnly == 0) {
            if (gKeyboardUppercase != 0) {
                textDraw(&dl, gTextLowerCaseHint);
            } else {
                textDraw(&dl, gTextUpperCaseHint);
            }
            textSetPosition(160, 30);
            textDraw(&dl, gTextLetterHint);
        }
        sx = STICK_X;
        if (sx < 0.2 && -sx < 0.2) {
            sy = STICK_Y;
            if (sy < 0.2 && -sy < 0.2) {
                gKeyboardCursor.x += pullX * gFrameSeconds * gKeyboardIdleTime;
                gKeyboardCursor.y += pullY * gFrameSeconds * gKeyboardIdleTime;
            }
        }
        /* Draw four dots at each of four distances from the cursor center. */
        r = (int)(RANDOM() * 191.0f + 64.0f);
        g = (int)(RANDOM() * 191.0f + 64.0f);
        b = (int)(RANDOM() * 191.0f + 64.0f);
        for (i = 0; i < 4; i++) {
            cursorOffset = i + 4;
            x = (int)gKeyboardCursor.x;
            y = (int)gKeyboardCursor.y;
            formatText(buf, ".");
            textSetColor((short)r, (short)g, (short)b, 128);
            lowerRight.x = x + cursorOffset;
            lowerRight.y = y + cursorOffset;
            textSetPosition(lowerRight.x, lowerRight.y);
            textDraw(&dl, buf);
            upperLeft.y = y - cursorOffset;
            textSetPosition(lowerRight.x, upperLeft.y);
            textDraw(&dl, buf);
            upperLeft.x = x - cursorOffset;
            textSetPosition(upperLeft.x, lowerRight.y);
            textDraw(&dl, buf);
            textSetPosition(upperLeft.x, upperLeft.y);
            textDraw(&dl, buf);
        }
    }
    /* Draw level-end bonus screen, stage-complete banner, pause menu, and debug cheat line. */
    if (gGameState == GAME_WON && gBonusScreenTime > 0.0f) {
        statusDrawBonusScreen(&dl);
    }
    if (gGameState == GAME_LEFT) {
        textSetColor(128, 255, 255, 255);
        textSetPosition(160, 48);
        switch (gLevel) {
        case LEVEL_ECHO_BASE:
            formatText(buf, gTextCompleteEchoBase);
            break;
        case LEVEL_GALL:
            formatText(buf, gTextCompleteGall);
            break;
        case LEVEL_FREIGHTER:
            formatText(buf, gTextCompleteFreighter);
            break;
        case LEVEL_FREIGHTER_2:
            formatText(buf, gTextCompleteFreighter2);
            break;
        case LEVEL_PALACE:
            formatText(buf, gTextCompletePalace);
            break;
        default:
            formatText(buf, gTextStageComplete);
            break;
        }
        textDraw(&dl, buf);
    }
    /* Draw the pause and cheat menus before flushing the queued borders. */
    if (gameIsPaused() == PAUSE_ON) {
        if (gCheatMenuActive != 0) {
            gShowVersionOverlay = 1;
        }
        pauseDraw(&dl);
    }
    if (gCheatMenuActive != 0) {
        textSetColor(255, 0, 255, 255);
        textSetPosition(160, 24);
        formatText(buf, "~c~o%s", gCheatLabels[gCheatCursor]);
        textDraw(&dl, buf);
    }
    statusDrawBoxes(&dl);
    *gfx = dl;
    gStatusFrameCount++;
}

/* guess: one structure, because PAL counts frames without keeping the address */
struct {
    int frames;
    int cycles;                         /* that statusDraw took last time, 0x800DDE14 */
} gStatusTiming = {0, 0};

/* Time at entry to the previous status draw. */

unsigned long long gStatusDrawStart;

/* Draws the overlays. Measures the time since the last call, and how long the drawing takes, for the next call. */
void statusDraw(Gfx **gfx)
{
    Gfx *dl;
    unsigned long long now;
    int elapsed;

    if (gStatusTiming.cycles > 0) {
        now = counterRead();
        elapsed = now - gStatusDrawStart;
    } else {
        elapsed = 0;
        now = counterRead();
    }
    gStatusDrawStart = now;
    dl = *gfx;
    spriteModeBegin(&dl);
    statusDrawOverlays(&dl, gStatusTiming.cycles, gStarDrawCycles, 0, elapsed);
    spriteModeEnd(&dl);
    dl--;
    *gfx = dl;
    gStatusTiming.frames++;
    gStatusTiming.cycles = counterRead() - gStatusDrawStart;
}
