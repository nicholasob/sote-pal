#include "actor_kinds.h"
#include "control_layout.h"
#include "frame_time.h"
#include "human.h"
#include "level.h"
#include "level_state.h"
#include "menu.h"
#include "options.h"
#include "overlay.h"
#include "render.h"
#include "render_nodes.h"
#include "texts.h"
#include "transform.h"
#include "view_setup.h"
#include "libc/print.h"

/* The menu before the game: players and their names, missions, secrets and options, and the pictures that it shows. */

/* Sets the colour of the next text or box in menuDraw. guess: a macro. The code shows a block
   boundary behind the first colour of each slot, and an exact match needs it there. */
#define SET_COLOR(r, g, b, a) \
    do { \
        red = (r); \
        green = (g); \
        blue = (b); \
        alpha = (a); \
    } while (0)

#define MAX_LEVEL_TIME 64800.0  /* MAX_LEVEL_SECONDS for gLevelTime */
#define TIME_ALL_DAY 64801      /* stored when gLevelTime >= MAX_LEVEL_TIME */

#define NODE_SELECT_NONE (-2)   /* hides all children of a NODE_CHOICE background model */

/* Overlay sprite and text slot indices used by menuDraw. */
#define MENU_SPRITE_TITLE_PAINTING 30   /* the picture in the red frame on the title page */
#define MENU_SPRITE_TITLE_LETTERING 31  /* the title of the game over it, after 5 seconds */
#define MENU_SPRITE_FRAME_TOP 32        /* top border of the mission thumbnail frame */
#define MENU_SPRITE_FRAME_BOTTOM 33     /* bottom border (flipped vertically) */
#define MENU_SPRITE_FRAME_LEFT 34       /* left border */
#define MENU_SPRITE_FRAME_RIGHT 35      /* right border */
#define MENU_SPRITE_TEAM_PHOTO 36       /* hidden: a player named " Credits" and the stick to the upper right */
#define MENU_SPRITE_MISSION_FIRST 40    /* 10 mission thumbnails, 40..49 */

#define MENU_TEXT_HEADER 50             /* page header or selected mission title */
#define MENU_TEXT_FIRST 51              /* Press Start, Access Denied, slot names, option rows */
#define MENU_TEXT_MISSION_PLAYER 52
#define MENU_TEXT_MISSION_LINE_TOP 53
#define MENU_TEXT_MISSION_LINE_BOTTOM 54
#define MENU_TEXT_MISSION_DIFFICULTY 55
#define MENU_TEXT_MISSION_STATS_FIRST 56
#define MENU_TEXT_HINT_1 67
#define MENU_TEXT_HINT_2 68
#define MENU_TEXT_DIFFICULTY_ARROW 69
#define MENU_TEXT_SLOT_DIFFICULTY_FIRST 70
#define MENU_TEXT_ACTION_OPTIONS 76
#define MENU_TEXT_ACTION_RENAME 77
#define MENU_TEXT_ACTION_CLEAR 78

/* Initialized menu state and level-to-mission table (0x800DE2C0..0x800DE30B). */
short gMenuSlotAction = SLOT_ACTION_NONE;
short gMenuChoosingDifficulty = 0;      /* 1 while choosing difficulty for a slot */
int gMenuEditingName = 0;
float gMenuModelYaw = 0.0f;             /* rotation about Z */
float gMenuModelPitch = 0.0f;           /* rotation about X */
int gPlayerNameCursor = 0;              /* character index being edited */
unsigned char *gPlayerNameTarget = 0;   /* buffer receiving the entered name */
short gNameIsCredits = 0;               /* slot name begins with " Credits" */
short gNameIsWolfy = 0;                 /* slot name begins with " Wolfy" */
short gNameIsWampaStompa = 0;           /* stays set once a name begins with " Wampa  Stompa" */
/* Alternating stick holds. The name check needs exactly WAMPA_STOMPA_STEPS. */
int gCheatCodeStep = 0;
unsigned char gLevelMissions[32] = {
    MISSION_HOTH, MISSION_HOTH, MISSION_HOTH, MISSION_HOTH,
    MISSION_ECHO_BASE, MISSION_ECHO_BASE, MISSION_ASTEROIDS,
    MISSION_JUNKYARD, MISSION_JUNKYARD, MISSION_JUNKYARD, MISSION_JUNKYARD,
    MISSION_GALL, MISSION_GALL, MISSION_GALL, MISSION_GALL, MISSION_GALL,
    MISSION_BIKE_RACE, MISSION_BIKE_RACE,
    MISSION_FREIGHTER, MISSION_FREIGHTER, MISSION_FREIGHTER, MISSION_FREIGHTER, MISSION_FREIGHTER,
    MISSION_SEWERS, MISSION_SEWERS, MISSION_SEWERS,
    MISSION_PALACE, MISSION_PALACE,
    MISSION_SKYHOOK, MISSION_SKYHOOK, MISSION_SKYHOOK, MISSION_SKYHOOK
};

/* Fade timer, active save and name entry. */
float gMenuFadeTime;
SaveFile gSave;
/* Would show only uppercase letters and end entry at the last character. Both entry paths leave it off. */
int gKeyboardLettersOnly;
int gKeyboardUppercase;
/* origin of the on-screen name-entry keyboard (only y is read when placing letter rows) */
TextPoint gKeyboardOrigin;
ScreenPoint gKeyboardCursor;    /* screen position of the pointer cursor over the on-screen name-entry keyboard */
/* Stick movement resets the pull toward a key. The D-pad restores it immediately. */
float gKeyboardIdleTime;
/* character currently under the keyboard cursor (letter, digit, space, '<', '>', or '@') */
unsigned char gKeyboardHoveredKey;
/* Only the end key can be disabled. Name entry leaves it enabled. */
unsigned char gKeyboardDisabledKey;
short gMenuSlotCursor;          /* selected save slot index (0 to 3) on the save-slots menu page */
/* guess: the edit buffer has the same capacity as the slot name copied into it. */
unsigned char gPlayerNameDraft[NAME_LENGTH];
/*
 * guess: storage that nothing refers to, between the buffer and the short at 0x8018D4FA. The buffer
 * could also have 17 or 18 bytes.
 */
short D_8018D4F8;
short gPlayerNameSlot;          /* save slot index currently being renamed */
int gPlayerNameMaxLength;
int gPlayerNameHasText;         /* set to 1 if the submitted player name contained a non-space character; never read */

extern char gTextClear[];
extern char gTextDifficultySetting[];
extern char gTextOptions[];
extern char gTextReally[];
extern char gTextRename[];
extern char gTextAccessDenied[];
extern char gTextBattleOfHoth[];
extern char gTextTimeColumn[];
extern char gTextChallengePts[];
extern char gTextEchoBase[];
extern char gTextGallSpaceport[];
extern char gTextFreighter[];
extern char gTextLivesColumn[];
extern char gTextMosEisley[];
extern char gTextOrdMantell[];
extern char gTextPressStart[];
extern char gTextReturnToMainMenu[];
extern char gTextSewers[];
extern char gTextSkyhookBattle[];
extern char gTextAsteroidField[];
extern char gTextXizorsPalace[];
extern char gTextAllDay[];
extern char gTextSelectHint[];
extern char gTextChooseDifficulty[];
extern char gTextConfirmHint[];
extern char gTextModifyHint[];

/* Looks for the secret names of a player. They set a flag, erase all saves or play a sound.
 * Returns 1 only for Wampa Stompa, and only when the code of the buttons is complete. */
int playerApplySecretName(void)
{
    unsigned char *testers = (unsigned char *)"R Testers ROCK";
    unsigned char *credits = (unsigned char *)" Credits";
    unsigned char *wolfy = (unsigned char *)" Wolfy";
    unsigned char *wampa = (unsigned char *)" Wampa  Stompa";
    unsigned char *wipe = (unsigned char *)" WIPE ALL DATA";
    int i;

    gNameIsCredits = 0;
    gNameIsWolfy = 0;
    for (i = 0; credits[i] != 0 && credits[i] == SLOT.name[i]; i++) {
    }
    if (credits[i] == 0) {
        gNameIsCredits = 1;
    } else {
        for (i = 0; wolfy[i] != 0 && wolfy[i] == SLOT.name[i]; i++) {
        }
        if (wolfy[i] == 0) {
            gNameIsWolfy = 1;
        } else {
            for (i = 0; wampa[i] != 0 && wampa[i] == SLOT.name[i]; i++) {
            }
            if (wampa[i] == 0) {
                gNameIsWampaStompa = 1;
                if (gCheatCodeStep == WAMPA_STOMPA_STEPS) return 1;
            } else {
                for (i = 0; wipe[i] != 0 && wipe[i] == SLOT.name[i]; i++) {
                }
                if (wipe[i] == 0) {
                    saveResetAll();
                    return 0;
                }
            }
        }
    }
    for (i = 0; testers[i] != 0 && testers[i] == SLOT.name[i]; i++) {
    }
    if (testers[i] == 0) {
        soundPlay(SOUND_WAMPA, 4, (RANDOM_SIGNED() * 0.3 + 1.0) * 0.25, 30000, 0);
    }
    return 0;
}

/* Returns 1 if every mission before this one is completed (or Wampa Stompa is active). */
int missionIsUnlocked(int mission)
{
    int i;

    if (playerApplySecretName()) {
        return 1;
    }
    for (i = 0; i < mission; i++) {
        if (SLOT.times[i] == 0) {
            return 0;
        }
    }
    return 1;
}

/* Returns 1 if the game secret for this difficulty (0 for the secrets menu) is unlocked. */
int secretIsUnlocked(int difficulty)
{
    if (playerApplySecretName() && difficulty < JEDI) return 1;
    if (gLevel == LEVEL_TITLE && difficulty < JEDI) return 1;
    if (!(SLOT.flags & SLOT_ALL_CHALLENGES)) {
        return 0;
    }
    if (SLOT.difficulty < difficulty) {
        return 0;
    }
    return 1;
}

#define OPTION(part, shift) (((signed char)SLOT.options[part] >> (shift)) & 0xF)
#define OPTION_VALUE(row) OPTION((row) / 2, ((row) & 1) * 4)

/* Applies the active save slot's audio, display, seeker-camera, and control options. */
void optionsApply(void)
{
    int setting;

    switch (OPTION_VALUE(OPTION_ROW_SFX)) {
    case OPTION_VOLUME_LOUD:
        gEffectVolume = 1.0f;
        break;
    case OPTION_VOLUME_MEDIUM:
        gEffectVolume = 0.65f;
        break;
    case OPTION_VOLUME_SOFT:
        gEffectVolume = 0.3f;
        break;
    case OPTION_VOLUME_OFF:
        gEffectVolume = 0.0f;
        break;
    }
    switch (OPTION_VALUE(OPTION_ROW_MUSIC)) {
    case OPTION_VOLUME_LOUD:
        gMusicVolume = 1.0f;
        break;
    case OPTION_VOLUME_MEDIUM:
        gMusicVolume = 0.65f;
        break;
    case OPTION_VOLUME_SOFT:
        gMusicVolume = 0.3f;
        break;
    case OPTION_VOLUME_OFF:
        gMusicVolume = 0.0f;
        break;
    }
    switch (OPTION_VALUE(OPTION_ROW_PANNING)) {
    case OPTION_PANNING_STEREO:
        gStereo = 1;
        break;
    case OPTION_PANNING_MONO:
        gStereo = 0;
        break;
    }
    gControlLayout = OPTION_VALUE(OPTION_ROW_CONTROLS);
    setting = OPTION_VALUE(OPTION_ROW_HUD);
    gHideDisplay = setting != 0;
    setting = OPTION_VALUE(OPTION_ROW_SEEKER);
    if (setting != 0) {
        gLevelState.options &= ~LEVEL_MISSILE_CAMERA;
    } else {
        gLevelState.options |= LEVEL_MISSILE_CAMERA;
    }
}

/* Clears the name with blanks. */
void playerNameClear(void)
{
    int i;

    for (i = 0; i < gPlayerNameMaxLength; i++) {
        gPlayerNameTarget[i] = ' ';
    }
    gPlayerNameTarget[i] = 0;
    gPlayerNameCursor = 0;
}

/* Starts to enter a name of up to size - 1 characters. */
void playerNameBegin(int size, unsigned char *name)
{
    gPlayerNameTarget = name;
    gPlayerNameMaxLength = size - 1;
    playerNameClear();
    gEnteringName = 1;
    gKeyboardUppercase = 1;
    gKeyboardOrigin.x = 100;
    gKeyboardOrigin.y = 130;
    gKeyboardCursor.x = 97.0f;
    gKeyboardCursor.y = 126.0f;
    gKeyboardIdleTime = 1.0f;
    gKeyboardHoveredKey = 0;
    gKeyboardDisabledKey = 0;
}

/* Returns the mission to which a level belongs. Outside a demo the slot remembers it. */
int missionSelectByLevel(int level)
{
    int entry = gLevelMissions[level];

    if (gDemoTime <= 0.0) {
        SLOT.mission = entry;
    }
    return entry;
}

/* Store the mission result and carry lives and ammunition into the following mission. */
void missionSaveResult(int level)
{
    int i;
    int entry;
    int all;
    short found;
    Human *player;

    if (level != LEVEL_TITLE) {
        entry = missionSelectByLevel(level);
        SLOT.times[entry] = gLevelTime;
        if (gLevelTime >= MAX_LEVEL_TIME) {
            SLOT.times[entry] = TIME_ALL_DAY;
        }
        found = gChallengePoints;
        SLOT.challengePoints[entry] = found;
        all = 1;
        for (i = 0; i < MISSION_COUNT; i++) {
            if (SLOT.times[i] == 0) {
                all = 0;
            }
            if (SLOT.challengePoints[i] < gMissionChallengePoints[i]) {
                all = 0;
            }
        }
        if (all) {
            SLOT.flags |= SLOT_ALL_CHALLENGES;
        }
        if (entry < MISSION_COUNT - 1) {
            SLOT.lives[entry + 1] = gLives;
            player = (Human *)actorFind(KIND_HUMAN, 0);
            if (player == 0) {
                for (i = 0; i < AMMO_SAVED_COUNT; i++) {
                    SLOT.ammo[entry + 1][i] = SLOT.ammo[entry][i];
                }
            } else {
                for (i = 0; i < AMMO_SAVED_COUNT; i++) {
                    SLOT.ammo[entry + 1][i] = player->ammo[i + 1];
                }
            }
        }
        SLOT.check++;
        SLOT.checkInverse = ~SLOT.check;
        saveWrite();
    }
}

/* Tells whether the mission of this level has been finished before. */
int missionWasFinished(void)
{
    int entry = missionSelectByLevel(gLevel);

    if (SLOT.times[entry] == 0) {
        return 0;
    }
    return 1;
}

/* Updates on-screen keyboard cursor and key presses; returns NAME_ENTRY_*. */
int playerNameUpdate(void)
{
    int result = NAME_ENTRY_ACTIVE;
    int i;
    int flags;
    float move;
    int done = 0;
    double stick;

    if (gEnteringName == 0) {
        return NAME_ENTRY_INACTIVE;
    }
    inputReadFlags(&flags);
    if (gKeyboardIdleTime < 1.0) {
        gKeyboardIdleTime += gFrameSeconds;
    }
    /* Move the pointer faster as the stick tilts farther. The D-pad uses a fixed speed. */
    stick = STICK_X;
    if (stick > 0.1 || -stick > 0.1) {
        move = stick * stick * 400.0 * gFrameSeconds;
        if (stick < 0.0) {
            move = -move;
        }
        gKeyboardCursor.x += move;
        gKeyboardIdleTime = 0.0f;
    }
    stick = STICK_Y;
    if (stick > 0.1 || -stick > 0.1) {
        move = stick * stick * 400.0 * gFrameSeconds;
        if (stick < 0.0) {
            move = -move;
        }
        gKeyboardIdleTime = 0.0f;
        gKeyboardCursor.y -= move;
    }
    if (KEY(PAD_LEFT)) {
        gKeyboardCursor.x -= 150.0 * gFrameSeconds;
        gKeyboardIdleTime = 1.0f;
    }
    if (KEY(PAD_RIGHT)) {
        gKeyboardCursor.x += 150.0 * gFrameSeconds;
        gKeyboardIdleTime = 1.0f;
    }
    if (KEY(PAD_UP)) {
        gKeyboardCursor.y -= 150.0 * gFrameSeconds;
        gKeyboardIdleTime = 1.0f;
    }
    if (KEY(PAD_DOWN)) {
        gKeyboardCursor.y += 150.0 * gFrameSeconds;
        gKeyboardIdleTime = 1.0f;
    }
    /* Keep the pointer on the keyboard and toggle case once per shift press. */
    if (gKeyboardCursor.x < 93.0f) {
        gKeyboardCursor.x = 93.0f;
    }
    if (gKeyboardCursor.x > 220.0f) {
        gKeyboardCursor.x = 220.0f;
    }
    if (gKeyboardCursor.y < 126.0f) {
        gKeyboardCursor.y = 126.0f;
    }
    if (gKeyboardCursor.y > 189.0f) {
        gKeyboardCursor.y = 189.0f;
    }
    if (KEY(PAD_L) || KEY(PAD_R) || KEY(PAD_Z)) {
        if (!(gKeyboardShiftHeld & KEYBOARD_SHIFT_BIT)) {
            gKeyboardUppercase = !gKeyboardUppercase;
            soundPlay(SOUND_NOT_READY, 6, 0.375f, 30000, 0);
        }
        gKeyboardShiftHeld |= KEYBOARD_SHIFT_BIT;
    } else {
        gKeyboardShiftHeld &= ~KEYBOARD_SHIFT_BIT;
    }
    /* Both face buttons accept the highlighted key, including the arrows and End. */
    if (KEY(PAD_B) || KEY(PAD_A)) {
        switch (gKeyboardHoveredKey) {
        case 0:
            break;
        case KEYBOARD_KEY_LEFT:
            soundPlay(SOUND_CLICK, 4, 0.375f, 30000, 0);
            gPlayerNameCursor--;
            if (gPlayerNameCursor < 0) {
                gPlayerNameCursor = 0;
            }
            break;
        case KEYBOARD_KEY_RIGHT:
            soundPlay(SOUND_CLICK, 4, 0.375f, 30000, 0);
            gPlayerNameCursor++;
            if (gPlayerNameCursor >= gPlayerNameMaxLength) {
                gPlayerNameCursor = gPlayerNameMaxLength - 1;
            }
            break;
        case KEYBOARD_KEY_END:
            done = 1;
            break;
        default:
            soundPlay(SOUND_CLICK, 4, 0.375f, 30000, 0);
            gPlayerNameTarget[gPlayerNameCursor] = gKeyboardHoveredKey;
            gPlayerNameCursor++;
            if (gPlayerNameCursor >= gPlayerNameMaxLength) {
                if (gKeyboardLettersOnly) {
                    done = 1;
                } else {
                    gPlayerNameCursor = gPlayerNameMaxLength - 1;
                }
            }
            break;
        }
        result = NAME_ENTRY_KEY;
    }
    /* Trim trailing blanks before handing the name back to the slot menu. */
    if (KEY(PAD_START) || done) {
        soundPlay(SOUND_MOVE, 6, 0.375f, 26000, 0);
        soundPlay(SOUND_CLICK, 6, 0.375f, 26000, 0);
        gPlayerNameTarget[gPlayerNameMaxLength] = 0;
        for (i = gPlayerNameMaxLength; i >= 0 && (gPlayerNameTarget[i] == 0 || gPlayerNameTarget[i] == ' '); i--) {
            gPlayerNameTarget[i] = 0;
        }
        gEnteringName = 0;
        result = NAME_ENTRY_DONE;
    }
    return result;
}

/* Draws the active menu page (MENU_PAGE_TITLE, MISSIONS, SLOTS, or OPTIONS).
   Text uses overlay entries 50 and up, pictures use 30 to 49. */
void menuDraw(void)
{
    /* guess: which value has a variable of its own and which ones share one. upper, lower, limit, light,
       rest and shift change no instruction, but the frame has room for them. */
    static int gMenuModelPart = 0;
    static float gMenuTitleStartPitch = -10000.0f;  /* pitch offset from the final -45 degrees */
    static float gMenuTitleStartYaw = -10000.0f;
    int red;
    int green;
    int blue;                   /* also the difficulty of a slot and the character index while editing a name */
    int alpha;
    int page;
    int i;
    int x;
    int top;
    int row;
    int entry;                  /* of the overlay, for a line of text */
    int upper;
    int lower;
    int y;
    int previous;
    double limit;               /* the list scrolls no further in one frame, except to come within 240 of its goal */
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

    /* Accumulate vertical stick input and hide entries left over from the previous page. */
    opened = 0;
    overlayAddFlags(MENU_SPRITE_FRAME_BOTTOM, ENTRY_FLIP_Y);
    if ((STICK_Y > 0.45 || -STICK_Y > 0.45) && (STICK_Y > STICK_X || -STICK_Y > STICK_X)) {
        gStickYSum += gFrameSeconds * 8.0 * STICK_Y;
    } else {
        gStickYSum = 0;
    }
    for (i = 0; i < OVERLAY_COUNT; i++) {
        overlaySetPosition(i, OFF_SCREEN, OFF_SCREEN);
    }

    /* Advance fade transitions between menu pages. */
    step = gFrameSeconds;
    if (step > 0.05) {
        step = 0.05f;
    }
    if (gMenuNextPage >= 0) {
        if (gMenuPage >= 0) {
            if (gMenuPageAlpha > 0.0) {
                gMenuPageAlpha -= 2 * step;
            }
            if (gMenuPageAlpha <= 0.0) {
                gMenuPageAlpha = 0;
                gMenuPage = MENU_PAGE_NONE;
                opened = 1;
                gMenuModelYaw = 0;
            }
        } else {
            if (gMenuPageAlpha < 1.0) {
                gMenuPageAlpha += 2 * step;
            }
            if (gMenuPageAlpha >= 1.0) {
                gMenuPage = gMenuNextPage;
                gMenuNextPage = MENU_PAGE_NONE;
                gMenuPageAlpha = 1.0f;
            }
        }
    }
    if (gMenuDeniedFlash > 0.0) {
        gMenuDeniedFlash -= gFrameSeconds;
    }
    if (gMenuDeniedFlash < 0.0) {
        gMenuDeniedFlash = 0;
    }
    page = gMenuPage;
    if (page < 0) {
        page = gMenuNextPage;
    }

    /* Position and light the 3D background model for the active menu page. */
    model = 0;
    part = 0;
    root = renderGetRoot();
    if (root) {
        model = nodeGetChild((Node *)root, 0);
    }
    if (model) {
        part = nodeGetChild(model, 0);
    }
    if (model && part) {
        Mat4 matrix;
        Vec3 position;
        float t;
        Vec3 ambient;
        Vec3 diffuse;
        Vec3 direction;

        if (gMenuModelYaw == 0.0) {
            gMenuModelYaw = RANDOM() * 360.0f;
            if (RANDOM() < 0.5) {
                gMenuModelYaw = -gMenuModelYaw;
            }
            gMenuModelPitch = RANDOM() * 30.0 + 15.0;
            if (RANDOM() < 0.5) {
                gMenuModelPitch = -gMenuModelPitch;
            }
            gMenuModelPart = 1;
        }
        vec3Set(position, 0, 120.0f, 0);
        /* Move the title model into its final pose over five seconds. */
        if (page == MENU_PAGE_TITLE) {
            if (opened || gMenuTitleStartPitch < -5000.0f) {
                gMenuTitleStartPitch = RANDOM() * 1440.0f + -720.0f;
                gMenuTitleStartYaw = RANDOM() * 120.0f + -60.0f;
                if (gMenuTitleStartPitch >= 0 && gMenuTitleStartPitch < 360.0f) {
                    gMenuTitleStartPitch = 360.0f;
                }
                if (gMenuTitleStartPitch <= 0 && gMenuTitleStartPitch > -360.0f) {
                    gMenuTitleStartPitch = -360.0f;
                }
            }
            t = gMenuTitleTime / 5.0;
            if (t < 0) {
                t = 0;
            }
            if (t > 1.0f) {
                t = 1.0f;
            }
            t = 1.0f - t;
            vec3Set(position, 0, 135.0f - 125.0f * t, 7.0f);
            gMenuModelPitch = gMenuTitleStartPitch * t + -45.0f;
            gMenuModelYaw = gMenuTitleStartYaw * t;
            /* Fade the amber light just before the title lettering appears. */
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
            t = gMenuTitleTime - 5.0 + 0.5;
            t *= 2;
            if (t < 0) {
                t = 0;
            }
            if (t > 1.0f) {
                t = 1.0f;
            }
            t = 1.0f - t;
            vec3Scale(ambient, t, ambient);
            lightSet(1, ambient, diffuse, direction);
        }
        mat4Identity(matrix);
        mat4RotateFirst(matrix, gMenuModelPitch, 1.0f, 0, 0, matrix);
        mat4RotateFirst(matrix, gMenuModelYaw, 0, 0, 1.0f, matrix);
        vec3Copy(matrix[3], position);
        nodeSetMatrix(model, matrix);
        nodeSelect(part, gMenuModelPart);
        viewSetProjection(40.0f, -1.0f, 10.0f, 200.0f);
    }

    switch (page) {
    case MENU_PAGE_TITLE: {
        float before;
        double light;
        int found;

        /* Play the title cue as the 3D model gives way to the lettering. */
        if (opened) {
            gMenuTitleTime = 0;
        }
        before = gMenuTitleTime;
        gMenuTitleTime += gFrameSeconds;
        if (before < 5.0 && gMenuTitleTime >= 5.0) {
            soundPlay(SOUND_STUNNER, 4, 0.1f, 32700, 0);
            soundPlay(SOUND_STUNNER, 4, 0.12f, 32700, 0);
            soundPlay(SOUND_STUNNER, 4, 0.13f, 32700, 0);
            soundPlay(SOUND_STUNNER, 4, 0.14f, 32700, 0);
        }
        if (part) {
            nodeSelect(part, NODE_SELECT_NONE);
        }
        if (part && gMenuTitleTime < 5.1) {
            nodeSelect(part, 0);
        }
        /* Start the next demo after inactivity. Without a controller, halve the wait. */
        gMenuIdleTime += step;
        if (gMenuIdleTime > 45.0 || (gNoController && gMenuIdleTime > 22.5)) {
            gMenuTitleStartPitch = gMenuTitleStartYaw = -10000.0f;
            gMenuNextLevel = gDemoLevels[gDemoLevelIndex];
            if (gMenuNextLevel != LEVEL_TITLE) {
                gDemoTime = 30.0f;
            }
            gDemoLevelIndex++;
            gDemoLevelIndex %= sizeof(gDemoLevels);
            gGameState = GAME_FADE_OUT;
            gMenuFadeTime = 1;
            gMenuIdleTime = 0;
        }
        if (gSave.data.slot != 0 && gSave.data.slot != 1 && gSave.data.slot != 2
                && gSave.data.slot != 3) {
            gSave.data.slot = 0;
        }
        gMenuSlotCursor = gSave.data.slot;

        /* Bring up the lettering over two seconds after the cue. */
        red = 255;
        green = 255;
        blue = 255;
        alpha = 255;
        if (gMenuTitleTime < 5.0) {
            alpha = 0;
        }
        light = (gMenuTitleTime - 5.0) / 2.0;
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
        overlaySetPosition(MENU_SPRITE_TITLE_LETTERING, 16, 70);
        overlaySetColor(MENU_SPRITE_TITLE_LETTERING, red, green, blue, alpha);

        /* Tint the painting with the page fade and let the hidden photo replace the Start prompt. */
        red = green = gMenuPageAlpha * 255.0;
        blue = 255;
        alpha = (gMenuPageAlpha / 2.0 + 0.5) * 255.0;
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
        overlaySetPosition(MENU_SPRITE_TITLE_PAINTING, 32, 32);
        overlaySetColor(MENU_SPRITE_TITLE_PAINTING, red, green, blue, alpha);
        found = 0;
        if (gNameIsCredits && STICK_X > 0.5 && STICK_Y > 0.5) {
            overlaySetPosition(MENU_SPRITE_TEAM_PHOTO, 16, 40);
            found = 1;
        }
        if (gNoController == 0 && !found && gMenuPageAlpha >= 0.95 && gMenuTitleTime > 6.0) {
            overlaySetPosition(MENU_TEXT_FIRST, 160, 180);
            overlaySetColor(MENU_TEXT_FIRST, RANDOM() * 55.0f + 200.0f, RANDOM() * 55.0f + 200.0f,
                    RANDOM() * 55.0f + 200.0f, 255);
            overlaySetText(MENU_TEXT_FIRST, gTextPressStart);
        }
        break;
    }
    case MENU_PAGE_SLOTS:
        /* Suspend the return to the title while a name is being edited. */
        if (!gMenuEditingName) {
            gMenuIdleTime += step;
            if (gMenuIdleTime > 60.0) {
                gMenuSlotAction = SLOT_ACTION_NONE;
                gMenuNextPage = MENU_PAGE_TITLE;
                gMenuModelYaw = 0;
                gMenuIdleTime = 0;
            }
        }
        if (opened) {
            gMenuSlotCursor = gSave.data.slot;
        }
        alpha = gMenuPageAlpha * 255.0;
        if (!gMenuEditingName) {
            overlaySetPosition(MENU_TEXT_HEADER, 160, 50);
            overlaySetColor(MENU_TEXT_HEADER, 127, 110, 64, alpha);
            overlaySetText(MENU_TEXT_HEADER, "~s~c");
        } else {
            gKeyboardDisabledKey = 0;
        }
        /* Draw the four save slots and highlight the active name. */
        y = 48;
        for (i = 0; i < 8 && i != SLOT_COUNT; i++) {
            SET_COLOR(18, 63, 60, gMenuPageAlpha * 255.0);
            formatText(text, "~~%s", gSave.data.slots[i].name);
            formatText(line, "~~%s", text);
            if (!gMenuEditingName) {
                if (i == gMenuSlotCursor) {
                    switch (gMenuChoosingDifficulty) {
                    case 0:
                        SET_COLOR(72, 254, RANDOM() * 240.0f, (RANDOM() / 2.0 + 0.5) * (255.0 * gMenuPageAlpha));
                        formatText(line, "~c");
                        break;
                    case 1:
                        SET_COLOR(36, 127, 120, gMenuPageAlpha * 255.0);
                        formatText(text, "%s", gSave.data.slots[i].name);
                        formatText(line, "~c");
                        break;
                    }
                    if (gMenuSlotAction >= 0) {
                        red = 24;
                        green = 254;
                        blue = 24;
                        alpha = gMenuPageAlpha * 255.0;
                    }
                    if (gMenuSlotAction == SLOT_ACTION_CONFIRM_CLEAR) {
                        SET_COLOR(RANDOM() * 254.0f, 24, 24, gMenuPageAlpha * 255.0);
                    }
                    shade = shade * gMenuPageAlpha;
                }
                overlaySetPosition(i + MENU_TEXT_FIRST, 44, y);
                overlaySetText(i + MENU_TEXT_FIRST, text);
                overlaySetColor(i + MENU_TEXT_FIRST, red, green, blue, alpha);
                upper = y - 3;
                lower = y + 13;
                overlayAddBox(32, upper, 192, lower, red, green, blue, alpha);
                overlayAddBox(224, upper, 288, lower, red, green, blue, alpha);
                /* Use the difficulty colour for each badge and make the selected one flicker. */
                blue = gSave.data.slots[i].difficulty;
                if (blue > 0) {
                    if (i != gMenuSlotCursor) {
                        if (blue == EASY) {
                            overlaySetColor(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, 0, 128, 0, gMenuPageAlpha * 255.0);
                        }
                        if (blue == MEDIUM) {
                            overlaySetColor(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, 128, 128, 0, gMenuPageAlpha * 255.0);
                        }
                        if (blue == HARD) {
                            overlaySetColor(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, 128, 0, 0, gMenuPageAlpha * 255.0);
                        }
                        if (blue == JEDI) {
                            overlaySetColor(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, 128, 128, 128, gMenuPageAlpha * 255.0);
                        }
                    } else {
                        if (blue == EASY) {
                            overlaySetColor(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, 32, RANDOM() * 127.0f + 128.0f, 32,
                                    gMenuPageAlpha * 255.0);
                        }
                        if (blue == MEDIUM) {
                            overlaySetColor(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, RANDOM() * 127.0f + 128.0f,
                                    RANDOM() * 127.0f + 128.0f, 0, gMenuPageAlpha * 255.0);
                        }
                        if (blue == HARD) {
                            overlaySetColor(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, RANDOM() * 127.0f + 128.0f, 32, 32,
                                    gMenuPageAlpha * 255.0);
                        }
                        if (blue == JEDI) {
                            overlaySetColor(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, RANDOM() * 127.0f + 128.0f,
                                    RANDOM() * 127.0f + 128.0f, RANDOM() * 127.0f + 128.0f, gMenuPageAlpha * 255.0);
                        }
                    }
                    formatText(line, "~s%s", gDifficultyLabels[blue]);
                    overlaySetText(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, line);
                    overlaySetPosition(i + MENU_TEXT_SLOT_DIFFICULTY_FIRST, 256, y);
                    if (i == gMenuSlotCursor && gMenuChoosingDifficulty == 1) {
                        overlaySetText(MENU_TEXT_DIFFICULTY_ARROW, "~r^");
                        overlaySetColor(MENU_TEXT_DIFFICULTY_ARROW, 36, 127, 120, gMenuPageAlpha * 255.0);
                        overlaySetPosition(MENU_TEXT_DIFFICULTY_ARROW, 288, y);
                    }
                }
            }
            y += 28;
        }

        /* Highlight the active slot action and replace Clear with a confirmation when selected. */
        if (!gMenuEditingName) {
            alpha = gMenuPageAlpha * 255.0;
            green = 80;
            overlayAddBox(64, 174, 256, 190, 40, 80, 40, alpha);
            if (gMenuSlotAction >= 0) {
                green = 255;
            }
            overlayAddBox(48, 161, 272, 161, 40, green, 40, alpha);
            overlayAddBox(112, 203, 208, 203, 40, green, 40, alpha);

            red = 50;
            green = 100;
            blue = 50;
            alpha = gMenuPageAlpha * 255.0;
            if (gMenuSlotAction == SLOT_ACTION_OPTIONS) {
                red = RANDOM() * 255.0f;
                green = RANDOM() * 255.0f;
                blue = RANDOM() * 255.0f;
                alpha = gMenuPageAlpha * 255.0;
            }
            overlaySetText(MENU_TEXT_ACTION_OPTIONS, gTextOptions);
            overlaySetPosition(MENU_TEXT_ACTION_OPTIONS, 96, 177);
            overlaySetColor(MENU_TEXT_ACTION_OPTIONS, red, green, blue, alpha);

            red = 50;
            green = 100;
            blue = 50;
            alpha = gMenuPageAlpha * 255.0;
            if (gMenuSlotAction == SLOT_ACTION_RENAME) {
                red = RANDOM() * 255.0f;
                green = RANDOM() * 255.0f;
                blue = RANDOM() * 255.0f;
                alpha = gMenuPageAlpha * 255.0;
            }
            overlaySetText(MENU_TEXT_ACTION_RENAME, gTextRename);
            overlaySetPosition(MENU_TEXT_ACTION_RENAME, 160, 177);
            overlaySetColor(MENU_TEXT_ACTION_RENAME, red, green, blue, alpha);

            if (gMenuSlotAction == SLOT_ACTION_CONFIRM_CLEAR) {
                red = RANDOM() * 255.0f;
                alpha = gMenuPageAlpha * 255.0;
                overlaySetText(MENU_TEXT_ACTION_CLEAR, gTextReally);
                overlaySetPosition(MENU_TEXT_ACTION_CLEAR, 224, 177);
                overlaySetColor(MENU_TEXT_ACTION_CLEAR, red, 50, 50, alpha);
            } else {
                red = 50;
                green = 100;
                blue = 50;
                alpha = gMenuPageAlpha * 255.0;
                if (gMenuSlotAction == SLOT_ACTION_CLEAR) {
                    red = RANDOM() * 255.0f;
                    green = RANDOM() * 255.0f;
                    blue = RANDOM() * 255.0f;
                    alpha = gMenuPageAlpha * 255.0;
                }
                overlaySetText(MENU_TEXT_ACTION_CLEAR, gTextClear);
                overlaySetPosition(MENU_TEXT_ACTION_CLEAR, 224, 177);
                overlaySetColor(MENU_TEXT_ACTION_CLEAR, red, green, blue, alpha);
            }

            /* Once the page is fully visible, show the hints for the current action. */
            if (gMenuPageAlpha >= 1.0) {
                alpha = 255;
                if (gMenuSlotAction == SLOT_ACTION_CONFIRM_CLEAR) {
                    overlaySetPosition(MENU_TEXT_HINT_1, 160, 210);
                    overlaySetText(MENU_TEXT_HINT_1, gTextConfirmHint);
                    overlaySetColor(MENU_TEXT_HINT_1, 128, 100, 64, alpha * gMenuPageAlpha);
                } else if (gMenuChoosingDifficulty == 1) {
                    overlaySetPosition(MENU_TEXT_HINT_1, 160, 210);
                    overlaySetText(MENU_TEXT_HINT_1, gTextChooseDifficulty);
                    overlaySetColor(MENU_TEXT_HINT_1, 128, 100, 64, alpha * gMenuPageAlpha);
                } else {
                    overlaySetPosition(MENU_TEXT_HINT_1, 160, 30);
                    overlaySetText(MENU_TEXT_HINT_1, gTextSelectHint);
                    overlaySetColor(MENU_TEXT_HINT_1, 128, 100, 64, alpha * gMenuPageAlpha);
                    overlaySetPosition(MENU_TEXT_HINT_2, 160, 210);
                    overlaySetText(MENU_TEXT_HINT_2, gTextModifyHint);
                    overlaySetColor(MENU_TEXT_HINT_2, 128, 100, 64, alpha * gMenuPageAlpha);
                }
            }
        }
        /* Draw the character slots of the name being edited above the keyboard. */
        if (gMenuEditingName) {
            overlayAddBox(64, 86, 256, 86, 64, 128, 64, 255);
            overlayAddBox(64, 104, 256, 104, 64, 128, 64, 255);
            alpha = gMenuPageAlpha * 255.0;
            formatText(line, "~cX");
            for (blue = 0; blue < gPlayerNameMaxLength; blue++) {
                overlaySetColor(i + blue + MENU_TEXT_FIRST, 0, 200, 0, alpha);
                if (blue == gPlayerNameCursor) {
                    overlaySetColor(i + blue + MENU_TEXT_FIRST, RANDOM() * 255.0f, RANDOM() * 255.0f,
                            RANDOM() * 255.0f, 255);
                }
                overlaySetPosition(i + blue + MENU_TEXT_FIRST,
                        (320.0 - gPlayerNameMaxLength * 12.0) / 2.0 + 4.0 + blue * 12, 90);
                line[2] = gPlayerNameTarget[blue];
                if (line[2] == ' ' || line[2] == 0) {
                    line[2] = '.';
                }
                overlaySetText(i + blue + MENU_TEXT_FIRST, line);
            }
        }
        break;
    case MENU_PAGE_OPTIONS:
        gMenuIdleTime += step;
        if (gMenuIdleTime > 120.0) {
            gMenuNextPage = MENU_PAGE_TITLE;
            gMenuModelYaw = 0;
            gMenuIdleTime = 0;
        }
        /* Pair each option label with its saved value and highlight the selected row. */
        alpha = gMenuPageAlpha * 255.0;
        overlayAddBox(64, 48, 256, 64, 64, 128, 64, alpha);
        overlayAddBox(64, 65, 256, 165, 64, 128, 64, alpha);
        for (i = 0; i < MENU_OPTION_ROWS && *gOptionRowLabels[i] != 0; i++) {
            if (i == gOptionsCursor) {
                overlaySetColor(i * 2 + MENU_TEXT_FIRST, 200, 255, 200, alpha);
            } else {
                overlaySetColor(i * 2 + MENU_TEXT_FIRST, 64, 128, 64, alpha);
            }
            overlaySetPosition(i * 2 + MENU_TEXT_FIRST, gOptionRowPositions[i].x, gOptionRowPositions[i].y);
            overlaySetText(i * 2 + MENU_TEXT_FIRST, gOptionRowLabels[i]);
            if (i == gOptionsCursor) {
                overlaySetColor(i * 2 + MENU_TEXT_FIRST + 1, RANDOM() * 255.0f, RANDOM() * 255.0f,
                        RANDOM() * 255.0f, alpha);
            } else {
                overlaySetColor(i * 2 + MENU_TEXT_FIRST + 1, 64, 128, 64, alpha);
            }
            overlaySetPosition(i * 2 + MENU_TEXT_FIRST + 1, gOptionRowPositions[i].x + 110, gOptionRowPositions[i].y);
            if (i == OPTION_ROW_RETURN) {
                overlaySetText(i * 2 + MENU_TEXT_FIRST + 1, gOptionValueLabels[gOptionChoices[i][0]]);
            } else {
                shift = (i & 1) << 2;
                overlaySetText(i * 2 + MENU_TEXT_FIRST + 1,
                        gOptionValueLabels[gOptionChoices[i][OPTION(i / 2, shift)]]);
            }
        }
        break;
    case MENU_PAGE_MISSIONS: {
        int hours;
        int minutes;
        int seconds;
        int total;
        int reached;
        int finished;
        float visible;

        gMenuIdleTime += step;
        if (gMenuIdleTime > 120.0) {
            gMenuNextPage = MENU_PAGE_TITLE;
            gMenuModelYaw = 0;
            gMenuIdleTime = 0;
        }
        /* Hide the model and set starting lives for the first mission when the page opens. */
        if (part) {
            nodeSelect(part, NODE_SELECT_NONE);
        }
        if (opened) {
            /* The lives for the first mission. The others take theirs from SLOT.lives. */
            if (gLevelState.difficulty == EASY) {
                gLives = 4;
            }
            if (gLevelState.difficulty == MEDIUM) {
                gLives = 3;
            }
            if (gLevelState.difficulty == HARD) {
                gLives = 2;
            }
            SLOT.lives[MISSION_HOTH] = gLives;
        }

        /* Smoothly scroll the mission thumbnail list toward the selected mission. */
        previous = gMenuMissionScroll;
        gMenuMissionScrollTarget = -gMenuMissionCursor * 130;
        gMenuMissionScroll = (gMenuMissionScroll + gMenuMissionScrollTarget) / 2;
        if (gMenuMissionScroll == gMenuMissionScrollTarget - 1) {
            gMenuMissionScroll = gMenuMissionScrollTarget;
        }
        if (gMenuMissionScroll == gMenuMissionScrollTarget + 1) {
            gMenuMissionScroll = gMenuMissionScrollTarget;
        }
        limit = 400.0 * gFrameSeconds;
        if (gMenuMissionScroll - previous > limit) {
            gMenuMissionScroll = previous + limit;
        }
        if (previous - gMenuMissionScroll > limit) {
            gMenuMissionScroll = previous - limit;
        }
        if (gMenuMissionScroll > gMenuMissionScrollTarget + 240) {
            gMenuMissionScroll = gMenuMissionScrollTarget + 240;
        }
        if (gMenuMissionScroll < gMenuMissionScrollTarget - 240) {
            gMenuMissionScroll = gMenuMissionScrollTarget - 240;
        }

        /* Frame the selected row. For a return row the frame is hidden, but the next lines place it again. */
        alpha = (RANDOM() * 0.4 + 0.6) * 255;
        alpha = alpha * gMenuPageAlpha;
        x = gMenuMissionListX - 5;
        top = gMenuMissionScroll + gMenuMissionListY + gMenuMissionCursor * 130 - 4;
        if (gMenuMissionCursor < 0 || gMenuMissionCursor >= MISSION_COUNT) {
            overlaySetPosition(MENU_SPRITE_FRAME_TOP, OFF_SCREEN, 0);
            overlaySetPosition(MENU_SPRITE_FRAME_BOTTOM, OFF_SCREEN, 0);
            overlaySetPosition(MENU_SPRITE_FRAME_LEFT, OFF_SCREEN, 0);
            overlaySetPosition(MENU_SPRITE_FRAME_RIGHT, OFF_SCREEN, 0);
        }
        overlaySetPosition(MENU_SPRITE_FRAME_TOP, x, top);
        overlaySetPosition(MENU_SPRITE_FRAME_BOTTOM, x, top + 125);
        overlaySetPosition(MENU_SPRITE_FRAME_LEFT, x, top + 3);
        overlaySetPosition(MENU_SPRITE_FRAME_RIGHT, x + 167, top + 3);
        overlaySetColor(MENU_SPRITE_FRAME_TOP, 255, 190, 0, alpha);
        overlaySetColor(MENU_SPRITE_FRAME_BOTTOM, 255, 190, 0, alpha);
        overlaySetColor(MENU_SPRITE_FRAME_LEFT, 255, 190, 0, alpha);
        overlaySetColor(MENU_SPRITE_FRAME_RIGHT, 255, 190, 0, alpha);

        /* Wait for scrolling to stop before showing the mission title and any access warning. */
        if (gMenuMissionScroll == gMenuMissionScrollTarget) {
            if (gMenuMissionCursor >= MISSION_COUNT || gMenuMissionCursor < 0) {
                overlaySetPosition(MENU_TEXT_HEADER, x + 80.0 + 5, top + 60.0);
            } else {
                overlaySetPosition(MENU_TEXT_HEADER, x + 80.0 + 5, top + 96.0);
            }
            overlaySetColor(MENU_TEXT_HEADER, 255, 190, 0, alpha);
            switch (gMenuMissionCursor) {
            case MISSION_RETURN_TOP:
                overlaySetText(MENU_TEXT_HEADER, gTextReturnToMainMenu);
                break;
            case MISSION_HOTH:
                overlaySetText(MENU_TEXT_HEADER, gTextBattleOfHoth);
                break;
            case MISSION_ECHO_BASE:
                overlaySetText(MENU_TEXT_HEADER, gTextEchoBase);
                break;
            case MISSION_ASTEROIDS:
                overlaySetText(MENU_TEXT_HEADER, gTextAsteroidField);
                break;
            case MISSION_JUNKYARD:
                overlaySetText(MENU_TEXT_HEADER, gTextOrdMantell);
                break;
            case MISSION_GALL:
                overlaySetText(MENU_TEXT_HEADER, gTextGallSpaceport);
                break;
            case MISSION_BIKE_RACE:
                overlaySetText(MENU_TEXT_HEADER, gTextMosEisley);
                break;
            case MISSION_FREIGHTER:
                overlaySetText(MENU_TEXT_HEADER, gTextFreighter);
                break;
            case MISSION_SEWERS:
                overlaySetText(MENU_TEXT_HEADER, gTextSewers);
                break;
            case MISSION_PALACE:
                overlaySetText(MENU_TEXT_HEADER, gTextXizorsPalace);
                break;
            case MISSION_SKYHOOK:
                overlaySetText(MENU_TEXT_HEADER, gTextSkyhookBattle);
                break;
            case MISSION_RETURN_BOTTOM:
                overlaySetText(MENU_TEXT_HEADER, gTextReturnToMainMenu);
                break;
            }
            if (gMenuMissionCursor >= 0 && gMenuMissionCursor < MISSION_COUNT) {
                gMenuNextLevel = gMissionLevels[gMenuMissionCursor];
                if (!missionIsUnlocked(gMenuMissionCursor)) {
                    overlaySetPosition(MENU_TEXT_FIRST, x + 80.0 + 5, top + 24.0);
                    overlaySetColor(MENU_TEXT_FIRST, 255, 127.0f * gMenuDeniedFlash + 128.0f,
                            127.0f * gMenuDeniedFlash + 128.0f, 255.0f * gMenuPageAlpha);
                    overlaySetText(MENU_TEXT_FIRST, gTextAccessDenied);
                }
            }
        }

        /* Show the active player above the list and the difficulty below it. */
        formatText(line, "%s %s", gTextMenuPlayer, SLOT.name);
        overlaySetPosition(MENU_TEXT_MISSION_PLAYER, 160, 30);
        overlaySetColor(MENU_TEXT_MISSION_PLAYER, 0, 255, 255, 255.0f * gMenuPageAlpha);
        overlaySetText(MENU_TEXT_MISSION_PLAYER, line);
        formatText(line, "~c____________________________________________________", SLOT.name);
        overlaySetPosition(MENU_TEXT_MISSION_LINE_TOP, 160, 20);
        overlaySetColor(MENU_TEXT_MISSION_LINE_TOP, 0, 160, 200, 255.0f * gMenuPageAlpha);
        overlaySetText(MENU_TEXT_MISSION_LINE_TOP, line);
        formatText(line, "~c___________________________________", SLOT.name);
        overlaySetPosition(MENU_TEXT_MISSION_LINE_BOTTOM, 160, 40);
        overlaySetColor(MENU_TEXT_MISSION_LINE_BOTTOM, 0, 160, 200, 255.0f * gMenuPageAlpha);
        overlaySetText(MENU_TEXT_MISSION_LINE_BOTTOM, line);

        if (gJediDifficulty) {
            formatText(text, gTextJedi);
        } else if (gLevelState.difficulty == EASY) {
            formatText(text, gTextEasy);
        } else if (gLevelState.difficulty == MEDIUM) {
            formatText(text, gTextMedium);
        } else if (gLevelState.difficulty == HARD) {
            formatText(text, gTextHard);
        }
        formatText(line, "%s %s", gTextDifficultySetting, &text[2]);
        overlaySetPosition(MENU_TEXT_MISSION_DIFFICULTY, 120, 200);
        overlaySetColor(MENU_TEXT_MISSION_DIFFICULTY, 255, 255, 0, 255.0f * gMenuPageAlpha);
        overlaySetText(MENU_TEXT_MISSION_DIFFICULTY, line);

        /* Show saved lives, completion time, and challenge points for the selected mission. */
        reached = 0;
        finished = 0;
        entry = MENU_TEXT_MISSION_STATS_FIRST;
        row = gMenuMissionListY + 14;
        if (gMenuMissionCursor >= 0 && gMenuMissionCursor < MISSION_COUNT
                && gMenuMissionScroll == gMenuMissionScrollTarget) {
            if (gMenuMissionCursor == MISSION_HOTH || SLOT.times[gMenuMissionCursor - 1] > 0) {
                reached = 1;
            }
            if (SLOT.times[gMenuMissionCursor] > 0) {
                finished = 1;
            }
        }
        if (reached) {
            time = SLOT.lives[gMenuMissionCursor];
        } else {
            time = -1;
        }
        overlaySetPosition(entry, 250, row);
        overlaySetColor(entry, 64, 128, 128, 255.0f * gMenuPageAlpha);
        formatText(line, gTextLivesColumn);
        overlaySetText(entry, line);
        entry++;
        overlaySetPosition(entry, 266, row);
        overlaySetColor(entry, 0, 255, 0, 255.0f * gMenuPageAlpha);
        if (time >= 0) {
            formatText(line, "~o~c%d", time + 1);
        } else {
            formatText(line, "~o~c-");
        }
        overlaySetText(entry, line);
        row += 25;
        entry++;

        /* Show elapsed time only for a completed mission, using the special label for very long runs. */
        if (finished) {
            time = SLOT.times[gMenuMissionCursor];
            hours = time / 3600;
            rest = (time - hours * 3600) / 60;
            minutes = rest % 60;
            seconds = (time - rest * 60 - hours * 3600) % 60;
        } else {
            time = -1;
        }
        overlaySetPosition(entry, 250, row);
        overlaySetColor(entry, 64, 128, 128, 255.0f * gMenuPageAlpha);
        overlaySetText(entry, gTextTimeColumn);
        entry++;
        row += 15;
        overlaySetPosition(entry, 250, row);
        overlaySetColor(entry, 0, 255, 0, 255.0f * gMenuPageAlpha);
        if (time > MAX_LEVEL_SECONDS) {
            formatText(line, gTextAllDay);
        } else if (time < 0) {
            formatText(line, "~o~c- - - -");
        } else {
            formatText(line, "~o~c%d:%d%d:%d%d", hours, minutes / 10, minutes % 10, seconds / 10, seconds % 10);
        }
        overlaySetText(entry, line);
        row += 25;
        entry++;

        /* For a completed mission: how many of its challenge points the player has */
        if (finished) {
            time = SLOT.challengePoints[gMenuMissionCursor];
            total = gMissionChallengePoints[gMenuMissionCursor];
        } else {
            time = -1;
        }
        overlaySetPosition(entry, 250, row);
        overlaySetColor(entry, 64, 128, 128, 255.0f * gMenuPageAlpha);
        overlaySetText(entry, gTextChallengePts);
        entry++;
        row += 15;
        overlaySetPosition(entry, 250, row);
        overlaySetColor(entry, 0, 255, 0, 255.0f * gMenuPageAlpha);
        if (time < 0) {
            formatText(line, "~o~c- - - -");
        } else {
            formatText(line, "~o~c%d %s %d", time, gTextOf, total);
        }
        overlaySetText(entry, line);

        /* Fade each thumbnail with its distance from the selection row. */
        for (i = 0; i < MISSION_COUNT; i++) {
            x = gMenuMissionListX;
            top = gMenuMissionScroll + gMenuMissionListY + i * 130;
            if (x >= -159 && x < 320 && top >= -119 && top < 240) {
                distance = top - gMenuMissionListY;
                visible = 120 - (distance < 0 ? -distance : distance);
                if (visible < 0) {
                    visible = 0;
                }
                visible /= 120.0f;
                overlaySetPosition(i + MENU_SPRITE_MISSION_FIRST, x, top);
                if (i == gMenuMissionCursor && gMenuMissionScroll == gMenuMissionScrollTarget) {
                    overlaySetColor(i + MENU_SPRITE_MISSION_FIRST, 255, 255, 255, 255.0f * gMenuPageAlpha);
                } else if (gMenuMissionScroll == gMenuMissionScrollTarget) {
                    overlaySetColor(i + MENU_SPRITE_MISSION_FIRST, 255, 255, 255, 0 * gMenuPageAlpha);
                } else {
                    overlaySetColor(i + MENU_SPRITE_MISSION_FIRST, 255, 255, 255, 95.0f * gMenuPageAlpha);
                }
                /* replaces the colour that was just set */
                overlaySetColor(i + MENU_SPRITE_MISSION_FIRST, 255, 255, 255, 255.0f * visible);
            }
        }
        break;
    }
    }
}

/* Each option takes four bits. Even lines occupy the low half of the byte. */
#define OPTION_SHIFT ((line & 1) * 4)
#define OPTION_OF_LINE (((signed char)SLOT.options[part] >> OPTION_SHIFT) & 0xF)
#define SET_OPTION(value) \
    SLOT.options[part] = ((signed char)SLOT.options[part] & (0xF0 >> OPTION_SHIFT)) | (((value) & 0xF) << OPTION_SHIFT)

/* Handles controller input for the active menu page (MENU_PAGE_TITLE, MISSIONS, SLOTS, or OPTIONS). */
void menuUpdate(void)
{
    static int gMenuInputHeld = 0;  /* suppress repeat actions until the input test clears */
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

    /* Clear the input latch when idle and ignore Start and selection during a page transition. */
    inputReadFlags(&flags);
    if (!(KEY(PAD_UP) || KEY(PAD_DOWN) || KEY(PAD_LEFT) || KEY(PAD_RIGHT) || KEY(PAD_A) || KEY(PAD_B)
          || KEY(PAD_Z) || KEY(PAD_START)
          || ((STICK_X > 0.2 || -STICK_X > 0.2) && gMenuEditingName == 0)
          || gStickYSum > 1.0 || gStickYSum < -1.0)) {
        gMenuInputHeld = 0;
    } else {
        gMenuIdleTime = 0.0f;
    }
    start = KEY(PAD_START);
    select = KEY(PAD_A) || KEY(PAD_B);
    if (gMenuNextPage >= 0) {
        start = 0;
        select = 0;
    }
    if (gMenuInputHeld == 0) {
        page = gMenuPage;
        if (page < 0) {
            page = gMenuNextPage;
        }
        switch (page) {
        case MENU_PAGE_TITLE:
            if (start || select) {
                gMenuInputHeld = 1;
                gMenuNextPage = MENU_PAGE_SLOTS;
                gMenuModelYaw = 0.0f;
                MENU_CLICK();
            }
            break;
        case MENU_PAGE_SLOTS:
            /* Save a nonblank name and start difficulty selection for a new slot. */
            if (gMenuEditingName) {
                result = playerNameUpdate();
                if (result > 0) {
                    gMenuInputHeld = 1;
                }
                if (result == NAME_ENTRY_DONE) {
                    gPlayerNameDraft[14] = 0;
                    visible = 0;
                    for (i = 0; gPlayerNameDraft[i] != 0; i++) {
                        if (gPlayerNameDraft[i] != ' ') {
                            visible = 1;
                        }
                    }
                    gPlayerNameHasText = visible;
                    if (visible) {
                        formatText((char *)gSave.data.slots[gPlayerNameSlot].name, (char *)gPlayerNameDraft);
                        if (!(gSave.data.slots[gPlayerNameSlot].flags & SLOT_USED)) {
                            SLOT.difficulty = MEDIUM;
                            gMenuChoosingDifficulty = 1;
                            saveClearProgress(gSave.data.slot);
                        }
                        gSave.data.slots[gPlayerNameSlot].flags |= SLOT_USED;
                        SLOT.check++;
                        SLOT.checkInverse = ~SLOT.check;
                        saveWrite();
                    }
                    gMenuEditingName = 0;
                    gEnteringName = 0;
                    gPlayerNameTarget = 0;
                }
                break;
            }
            /* Open and navigate the Options / Rename / Clear action bar. */
            if (gMenuInputHeld == 0 && (KEY(PAD_R) || KEY(PAD_L) || KEY(PAD_Z)) && gMenuSlotCursor < SLOT_COUNT
                && gMenuChoosingDifficulty == 0 && gMenuSlotAction < 0) {
                gMenuSlotAction = SLOT_ACTION_OPTIONS;
                gMenuInputHeld = 1;
            }
            if (gMenuSlotAction >= 0) {
                if ((KEY(PAD_UP) || KEY(PAD_DOWN) || gStickYSum > 1.0 || gStickYSum < -1.0)
                    && gMenuInputHeld == 0) {
                    gMenuSlotAction = SLOT_ACTION_NONE;
                    gMenuInputHeld = 1;
                    MENU_CLICK();
                }
                if ((KEY(PAD_LEFT) || KEY(PAD_LEFT) /* tested twice in the original */ || STICK_X < -0.3)
                    && gMenuInputHeld == 0) {
                    gMenuSlotAction--;
                    gMenuInputHeld = 1;
                    if (gMenuSlotAction < SLOT_ACTION_OPTIONS) {
                        gMenuSlotAction = SLOT_ACTION_CLEAR;
                    }
                    MENU_CLICK();
                }
                if ((KEY(PAD_RIGHT) || STICK_X > 0.3) && gMenuInputHeld == 0) {
                    gMenuSlotAction++;
                    gMenuInputHeld = 1;
                    if (gMenuSlotAction > SLOT_ACTION_CLEAR) {
                        gMenuSlotAction = SLOT_ACTION_OPTIONS;
                    }
                    MENU_CLICK();
                }
                /* Open the chosen action. Clearing a slot takes a second confirmation. */
                if ((start || select) && gMenuInputHeld == 0) {
                    switch (gMenuSlotAction) {
                    default:
                        gMenuInputHeld = 1;
                        break;
                    case SLOT_ACTION_OPTIONS:
                        gMenuNextPage = MENU_PAGE_OPTIONS;
                        gMenuInputHeld = 1;
                        break;
                    case SLOT_ACTION_RENAME:
                        gMenuEditingName = 1;
                        gKeyboardLettersOnly = 0;
                        gPlayerNameSlot = gMenuSlotCursor;
                        playerNameBegin(15, gPlayerNameDraft);
                        if (gSave.data.slots[gPlayerNameSlot].flags & SLOT_USED) {
                            formatText((char *)gPlayerNameDraft, (char *)gSave.data.slots[gPlayerNameSlot].name);
                        } else {
                            formatText((char *)gPlayerNameDraft, "              ");
                        }
                        gSave.data.slots[gPlayerNameSlot].flags |= SLOT_USED;
                        gKeyboardShiftHeld |= KEYBOARD_SHIFT_BIT;
                        gMenuSlotAction = SLOT_ACTION_NONE;
                        gMenuInputHeld = 1;
                        break;
                    case SLOT_ACTION_CLEAR:
                        gMenuSlotAction = SLOT_ACTION_CONFIRM_CLEAR;
                        gMenuInputHeld = 1;
                        break;
                    case SLOT_ACTION_CONFIRM_CLEAR:
                        saveResetSlot(gMenuSlotCursor);
                        saveWrite();
                        gMenuSlotAction = SLOT_ACTION_NONE;
                        gMenuInputHeld = 1;
                        break;
                    }
                    MENU_CLICK();
                }
            }
            /* Confirm the highlighted save slot or its newly chosen difficulty. */
            if ((start || select) && gMenuInputHeld == 0) {
                if (gMenuSlotCursor < SLOT_COUNT) {
                    switch (gMenuChoosingDifficulty) {
                    default:
                        gMenuInputHeld = 1;
                        break;
                    case 1:
                        difficulty = SLOT.difficulty;
                        if (difficulty >= JEDI) {
                            difficulty = HARD;
                            gJediDifficulty = 1;
                        } else {
                            gJediDifficulty = 0;
                        }
                        gLevelState.difficulty = difficulty;
                        optionsApply();
                        gMenuNextPage = MENU_PAGE_MISSIONS;
                        gMenuMissionCursor = SLOT.mission;
                        gMenuChoosingDifficulty = 0;
                        SLOT.check++;
                        SLOT.checkInverse = ~SLOT.check;
                        saveWrite();
                        gMenuInputHeld = 1; break;
                    case 0:
                        if (SLOT.difficulty == DIFFICULTY_NONE) {
                            if (SLOT.flags & SLOT_USED) {
                                SLOT.difficulty = MEDIUM;
                                gMenuChoosingDifficulty = 1;
                                saveClearProgress(gSave.data.slot);
                            } else {
                                gMenuEditingName = 1;
                                gKeyboardLettersOnly = 0;
                                gPlayerNameSlot = gMenuSlotCursor;
                                playerNameBegin(15, gPlayerNameDraft);
                                if (gSave.data.slots[gPlayerNameSlot].flags & SLOT_USED) {
                                    formatText((char *)gPlayerNameDraft,
                                            (char *)gSave.data.slots[gPlayerNameSlot].name);
                                } else {
                                    formatText((char *)gPlayerNameDraft, "              ");
                                }
                                gKeyboardShiftHeld |= KEYBOARD_SHIFT_BIT;
                                gMenuSlotAction = SLOT_ACTION_NONE;
                            }
                        } else {
                            difficulty = SLOT.difficulty;
                            if (difficulty >= JEDI) {
                                difficulty = HARD;
                                gJediDifficulty = 1;
                            } else {
                                gJediDifficulty = 0;
                            }
                            gLevelState.difficulty = difficulty;
                            optionsApply();
                            gMenuNextPage = MENU_PAGE_MISSIONS;
                            gMenuMissionCursor = SLOT.mission;
                            gMenuChoosingDifficulty = 0;
                            SLOT.check++;
                            SLOT.checkInverse = ~SLOT.check;
                            saveWrite();
                        }
                        gMenuInputHeld = 1; break;
                    }
                } else {
                    gMenuInputHeld = 1;
                }
            }
            /* Up and down wrap the difficulty but stop at the ends of the slot list. */
            if (KEY(PAD_DOWN) || gStickYSum < -1.0) {
                if (gMenuNextPage < 0) {
                    if (gMenuChoosingDifficulty == 1) {
                        SLOT.difficulty++;
                        if (SLOT.difficulty > JEDI) {
                            SLOT.difficulty = EASY;
                        }
                        MENU_CLICK();
                    } else {
                        playerApplySecretName();
                        gMenuChoosingDifficulty = 0;
                        gMenuSlotCursor++;
                        if (gMenuSlotCursor >= SLOT_COUNT) {
                            gMenuSlotCursor = SLOT_COUNT - 1;
                        } else {
                            MENU_CLICK();
                        }
                        gSave.data.slot = gMenuSlotCursor;
                        playerApplySecretName();
                    }
                }
                gMenuInputHeld = 1;
            }
            if (KEY(PAD_UP) || gStickYSum > 1.0) {
                if (gMenuNextPage < 0) {
                    if (gMenuChoosingDifficulty == 1) {
                        SLOT.difficulty--;
                        if (SLOT.difficulty <= DIFFICULTY_NONE) {
                            SLOT.difficulty = JEDI;
                        }
                        MENU_CLICK();
                    } else {
                        playerApplySecretName();
                        gMenuChoosingDifficulty = 0;
                        gMenuSlotCursor--;
                        if (gMenuSlotCursor < 0) {
                            gMenuSlotCursor = 0;
                        } else {
                            MENU_CLICK();
                        }
                        gSave.data.slot = gMenuSlotCursor;
                        playerApplySecretName();
                    }
                }
                gMenuInputHeld = 1;
            }
            break;
        case MENU_PAGE_OPTIONS:
            /* Wrap the cursor within the rows offered outside gameplay. */
            if (KEY(PAD_UP) || gStickYSum > 1.0) {
                gOptionsCursor--;
                if (gOptionsCursor < 0) {
                    gOptionsCursor = MENU_OPTION_ROWS - 1;
                }
                MENU_CLICK();
                gMenuInputHeld = 1;
            }
            if (KEY(PAD_DOWN) || gStickYSum < -1.0) {
                gOptionsCursor++;
                if (gOptionsCursor > MENU_OPTION_ROWS - 1) {
                    gOptionsCursor = OPTION_ROW_RETURN;
                }
                MENU_CLICK();
                gMenuInputHeld = 1;
            }
            /* Cycle the selected value and apply the change immediately. */
            if (select || KEY(PAD_LEFT) || KEY(PAD_RIGHT)
                || ((STICK_X > 0.45 || -STICK_X > 0.45) && (STICK_X > STICK_Y || -STICK_X > STICK_Y))) {
                if (select || KEY(PAD_RIGHT) || STICK_X > 0.25) {
                    step = 1;
                } else {
                    step = -1;
                }
                line = gOptionsCursor;
                switch (line) {
                case OPTION_ROW_RETURN:
                    start = 1;
                    gMenuInputHeld = 1;
                    break;
                case OPTION_ROW_HUD:
                case OPTION_ROW_SEEKER:
                case OPTION_ROW_SFX:
                case OPTION_ROW_MUSIC:
                case OPTION_ROW_PANNING:
                case OPTION_ROW_CONTROLS:
                    part = line / 2;
                    SET_OPTION(OPTION_OF_LINE + step);
                    /* PAL reads column 15 on backward wrap before it checks the
                       nibble. This can read beyond the row, even into gOptionRowPositions. */
                    if (gOptionChoices[line][OPTION_OF_LINE] == OPTION_END) {
                        SET_OPTION(0);
                    }
                    if (OPTION_OF_LINE < 0 || OPTION_OF_LINE >= 15) {
                        SET_OPTION(0);
                        while (gOptionChoices[line][OPTION_OF_LINE + 1] != OPTION_END) {
                            SET_OPTION(OPTION_OF_LINE + 1);
                        }
                    }
                    optionsApply();
                    MENU_CLICK();
                    gMenuInputHeld = 1;
                    break;
                default:
                    gMenuInputHeld = 1;
                    break;
                }
            }
            /* Start and the return row both save the options and go back to the slots. */
            if (start) {
                MENU_CLICK();
                optionsApply();
                saveWrite();
                gSave.data.checkInverse = ~++gSave.data.check;
                gMenuNextPage = MENU_PAGE_SLOTS;
                gMenuSlotAction = SLOT_ACTION_NONE;
                gMenuInputHeld = 1;
            }
            break;
        case MENU_PAGE_MISSIONS:
            /* Wait for scrolling to finish before moving the cursor up or down, stopping at either return row. */
            if (gMenuMissionScroll == gMenuMissionScrollTarget) {
                if (KEY(PAD_UP) || STICK_Y > 0.2) {
                    gMenuMissionCursor--;
                    if (gMenuMissionCursor < MISSION_RETURN_TOP) {
                        gMenuMissionCursor = MISSION_RETURN_TOP;
                    } else {
                        soundPlay(SOUND_SELECT, 4, 0.25f, 32000, 0);
                    }
                }
                if (KEY(PAD_DOWN) || STICK_Y < -0.2) {
                    gMenuMissionCursor++;
                    if (gMenuMissionCursor > MISSION_RETURN_BOTTOM) {
                        gMenuMissionCursor = MISSION_RETURN_BOTTOM;
                    } else {
                        soundPlay(SOUND_SELECT, 4, 0.25f, 32000, 0);
                    }
                }
            }
            /* Return to the slots, flash the lock warning or start the selected mission with its saved lives. */
            if (start || select) {
                if (gMenuMissionCursor < 0 || gMenuMissionCursor >= MISSION_COUNT) {
                    gMenuNextPage = MENU_PAGE_SLOTS;
                } else {
                    gMenuNextLevel = gMissionLevels[gMenuMissionCursor];
                    if (missionIsUnlocked(gMenuMissionCursor) == 0) {
                        gMenuDeniedFlash = 1.0f;
                        soundPlay(SOUND_DENIED, 4, 0.25f, 32000, 0);
                    } else {
                        gLives = SLOT.lives[gMenuMissionCursor];
                        gGameState = GAME_FADE_OUT;
                        gMenuFadeTime = 1.0f;
                        soundPlay(SOUND_REWARD, 4, 0.25f, 32000, 0);
                    }
                }
                gMenuInputHeld = 1;
            }
            break;
        }
    }
    if (gStickYSum > 1.0 || gStickYSum < -1.0) {
        gStickYSum = 0.0f;
    }
}

/* Menu pictures control the page and level fades. Other pictures follow timed paths. */
void pictureUpdate(Picture *picture)
{
    short stepFrames;
    PathStep *step;
    unsigned char *text;
    float full = 1.0f;

    if (picture->menu & PICTURE_MENU) {
        /* Picture zero opens the requested page and controls the fade from black. */
        if (picture->id == 0) {
            if (gGameState == GAME_BEGIN) {
                gMenuIdleTime = 0.0f;
                gMenuPageAlpha = 0.0f;
                gMenuTitleTime = 0.0f;
                gMenuNextPage = MENU_PAGE_TITLE;
                if (gMenuStartPage >= 0) {
                    gMenuNextPage = gMenuStartPage;
                    gMenuStartPage = MENU_PAGE_NONE;
                }
                gMenuMissionCursor = SLOT.mission;
                gMenuPage = MENU_PAGE_NONE;
                gPauseRule = PAUSE_RULE_NEVER;
                gGameState = GAME_FADE_IN;
                gMenuFadeTime = full = 1.0f;
                overlaySetPosition(COVER_RED_GREEN, 0, 0);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, 255);
            } else if (gGameState == GAME_FADE_IN) {
                gMenuFadeTime -= gFrameSeconds;
                if (gMenuFadeTime > 0) {
                    overlaySetPosition(COVER_RED_GREEN, 0, 0);
                    overlaySetPosition(COVER_BLUE_ALPHA, 0, 255.0f * gMenuFadeTime * full);
                } else {
                    gGameState = GAME_RUNS;
                    overlaySetPosition(COVER_RED_GREEN, OFF_SCREEN, OFF_SCREEN);
                    overlaySetPosition(COVER_BLUE_ALPHA, OFF_SCREEN, OFF_SCREEN);
                }
            /* Finish fading to black before requesting the chosen level or the credits. */
            } else if (gGameState == GAME_FADE_OUT) {
                gMenuFadeTime -= gFrameSeconds;
                if (gMenuFadeTime > 0) {
                    overlaySetPosition(COVER_RED_GREEN, 0, 0);
                    overlaySetPosition(COVER_BLUE_ALPHA, 0, (full - gMenuFadeTime) * 255.0f * full);
                } else {
                    overlaySetPosition(COVER_RED_GREEN, 0, 0);
                    overlaySetPosition(COVER_BLUE_ALPHA, 0, 255);
                    gMenuFadeTime = 0;
                    gPauseRule = PAUSE_RULE_NORMAL;
                    if (gNameIsCredits == 1) {
                        gSkipEpilogue = 1;
                        levelRequest(LEVEL_CREDITS);
                    } else {
                        levelRequest(gMenuNextLevel);
                    }
                }
            }
        }
        /* Only the designated picture draws the menu. Input waits for the fade-in to finish. */
        if (picture->menu & PICTURE_BRIGHT) {
            overlaySetColor(picture->sprite, 255, 255, 255, 255);
        } else {
            overlaySetColor(picture->sprite, 64, 64, 64, 255);
        }
        if ((picture->menu & PICTURE_RUNS_MENU) && picture->unk2C == 2) {
            menuDraw();
        }
        if (gGameState == GAME_RUNS && (picture->menu & PICTURE_RUNS_MENU) && picture->unk2C == 2) {
            menuUpdate();
        }
        return;
    }
    if (picture->path == 0) {
        return;
    }
    /* Start the path with an absolute placement, a hidden sprite or a relative move. */
    if (picture->path != 0) {
        if (picture->step < 0) {
            picture->step = 0;
            stepFrames = picture->path[picture->step].frames;
            picture->time = 0;
            if (stepFrames == PATH_REPEAT) {
                picture->step = 0;
                stepFrames = picture->path[picture->step].frames;
            }
            if (stepFrames == PATH_END) {
                picture->x = PATH_HIDE;
            } else {
                picture->frames = stepFrames;
                if (stepFrames == PATH_PLACE) {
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
        /* Catch up on path ticks and start text pages one tick before a hide step. */
        if (picture->path[picture->step].frames != PATH_END) {
            picture->time += gFrameSeconds;
            while (picture->time > picture->duration) {
                picture->time -= picture->duration;
                if (picture->path[picture->step].frames != PATH_END) {
                    picture->frames--;
                    if (picture->frames == 1) {
                        step = &picture->path[picture->step];
                        stepFrames = step[1].frames;
                        if (stepFrames != PATH_PLACE && step[1].x == PATH_HIDE) {
                            text = (unsigned char *)overlayGetText(picture->sprite);
                            if (text != 0 && *text != 0) {
                                overlayStartPages(text, 0);
                            }
                        }
                    }
                    /* At a step boundary, repeat the path, hide the sprite or start the next movement. */
                    if (picture->frames <= 0) {
                        picture->step++;
                        stepFrames = picture->path[picture->step].frames;
                        if (stepFrames == PATH_REPEAT) {
                            picture->step = 0;
                            stepFrames = picture->path[picture->step].frames;
                        }
                        if (stepFrames == PATH_END) {
                            picture->x = PATH_HIDE;
                        } else {
                            picture->frames = stepFrames;
                            if (stepFrames == PATH_PLACE) {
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

/* Registered in the picture actor list, but empty. */
void pictureUpdateLate(Picture *picture)
{
}

/* Puts the sprite where the picture is. */
void pictureDraw(Picture *picture)
{
    if (!(picture->menu & PICTURE_FIXED)) {
        overlaySetPosition(picture->sprite, picture->x, picture->y);
    }
}
