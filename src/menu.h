#ifndef SOTE_MENU_H
#define SOTE_MENU_H

#include "savegame.h"
#include "sound_driver.h"
#include "sound_ids.h"

/* One timed step in a picture path. Menu pictures bypass the path in pictureUpdate. */
typedef struct PathStep {
    short frames;               /* number of path ticks, or a command below */
    short x;                    /* horizontal step per tick, absolute position for PATH_PLACE, or PATH_HIDE */
    short y;
} PathStep;

#define PATH_NOT_STARTED (-1)   /* as Picture.step: path has not begun */
#define PATH_HIDE (-1000)       /* as x: picture off the screen */
#define PATH_END (-2000)        /* as frames */
#define PATH_REPEAT (-3000)     /* start again with the first step */
#define PATH_PLACE (-4000)      /* x and y are absolute */

/* Menu pages (gMenuPage, gMenuNextPage, gMenuStartPage). */
#define MENU_PAGE_NONE (-1)     /* fading in or no transition queued */
#define MENU_PAGE_TITLE 0
#define MENU_PAGE_MISSIONS 2
#define MENU_PAGE_SLOTS 3
#define MENU_PAGE_OPTIONS 4

/* Save-slot action bar choices (gMenuSlotAction). */
#define SLOT_ACTION_NONE (-1)
#define SLOT_ACTION_OPTIONS 0
#define SLOT_ACTION_RENAME 1
#define SLOT_ACTION_CLEAR 2
#define SLOT_ACTION_CONFIRM_CLEAR 3 /* shows "Really?" confirmation */

/* Mission list cursor sentinels for "Return to Main Menu" above and below the 10 missions. */
#define MISSION_RETURN_TOP (-1)
#define MISSION_RETURN_BOTTOM MISSION_COUNT

/* Options menu rows. The pause screen also offers OPTION_ROW_CONTROLS. */
#define MENU_OPTION_ROWS 6
#define OPTION_ROWS 7
#define OPTION_COLUMNS 9        /* includes the end marker */
#define OPTION_END 125
#define OPTION_VALUE_LABEL_COUNT 22

#define OPTION_ROW_RETURN 0
#define OPTION_ROW_HUD 1        /* Overlay Displays */
#define OPTION_ROW_SEEKER 2     /* Seeker Camera */
#define OPTION_ROW_SFX 3        /* Sound Effects */
#define OPTION_ROW_MUSIC 4      /* Music */
#define OPTION_ROW_PANNING 5    /* Sound Panning */
#define OPTION_ROW_CONTROLS 6   /* Controls (pause options only) */

/* Indices into gOptionValueLabels. Both return entries and each pair of control variants share their text. */
#define OPT_LABEL_RETURN_MENU 0
#define OPT_LABEL_RETURN_PAUSE 1
#define OPT_LABEL_HARD 2
#define OPT_LABEL_JEDI 3
#define OPT_LABEL_LOUD 4
#define OPT_LABEL_SOFT 5
#define OPT_LABEL_OFF 6
#define OPT_LABEL_ON 7
#define OPT_LABEL_STANDARD_UNUSED 8
#define OPT_LABEL_ADVANCED1 9
#define OPT_LABEL_ADVANCED2 10
#define OPT_LABEL_STEREO 11
#define OPT_LABEL_MONO 12
#define OPT_LABEL_STANDARD 13
#define OPT_LABEL_STANDARD_ALT 14
#define OPT_LABEL_TRADITIONAL 15
#define OPT_LABEL_TRADITIONAL_ALT 16
#define OPT_LABEL_ALTERNATE 17
#define OPT_LABEL_ALTERNATE_ALT 18
#define OPT_LABEL_STRAFE 19
#define OPT_LABEL_STRAFE_ALT 20
#define OPT_LABEL_MEDIUM 21

/* Option nibble values interpreted by optionsApply. */
#define OPTION_VOLUME_LOUD 0
#define OPTION_VOLUME_MEDIUM 1
#define OPTION_VOLUME_SOFT 2
#define OPTION_VOLUME_OFF 3
#define OPTION_PANNING_STEREO 0
#define OPTION_PANNING_MONO 1

/* Rules for gamePause (gPauseRule in actor_list.c). */
#define PAUSE_RULE_NORMAL 0
#define PAUSE_RULE_NEVER 1
#define PAUSE_RULE_ALWAYS 2

/* Completed alternating stick holds needed for the Wampa Stompa cheat code. */
#define WAMPA_STOMPA_STEPS 4

/* Special keys on the on-screen keyboard and return codes of playerNameUpdate. */
#define KEYBOARD_KEY_LEFT '<'
#define KEYBOARD_KEY_RIGHT '>'
#define KEYBOARD_KEY_END '@'    /* labeled "end", or "cancel" when gKeyboardLettersOnly is set */
#define KEYBOARD_SHIFT_BIT 1

#define NAME_ENTRY_INACTIVE (-1)
#define NAME_ENTRY_ACTIVE 0
#define NAME_ENTRY_KEY 1
#define NAME_ENTRY_DONE 2

/* Bits of Picture.menu. */
#define PICTURE_MENU 0x01       /* belongs to the menu; runs menu logic instead of a path */
#define PICTURE_BRIGHT 0x02     /* menu picture drawn at full brightness (255) instead of 64 */
#define PICTURE_RUNS_MENU 0x10  /* with unk2C == 2 it draws the menu, and takes its input during GAME_RUNS */
#define PICTURE_FIXED 0x20      /* pictureDraw does not reposition its sprite */

/* Actor of the kind 'Bmap', 0x30 bytes. */
typedef struct Picture {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06, ACTOR_OFF */
    short menu;                 /* 0x08, PICTURE_MENU..PICTURE_FIXED */
    short sprite;               /* 0x0A, index for overlaySetPosition */
    float time;                 /* 0x0C, accumulated seconds toward the next path tick */
    float duration;             /* 0x10, seconds per path tick */
    short frames;               /* 0x14, left in this step */
    short unk16;
    short step;                 /* 0x18, PATH_NOT_STARTED before the start */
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

/* Menu actions play both sounds together. */
#define MENU_CLICK() \
    soundPlay(SOUND_MOVE, 6, 0.375f, 26000, 0); \
    soundPlay(SOUND_CLICK, 6, 0.375f, 26000, 0)

#define MAX_LEVEL_SECONDS 64800 /* A run of 18 hours or more is saved with the "all day" marker. */

extern int gPauseRule;          /* PAUSE_RULE_* */
extern int gMenuNextLevel;      /* requested after fade-out unless the Credits name takes precedence */
extern int gKeyboardShiftHeld;  /* shift latch, set on entry and cleared when L, R and Z are all up */
extern unsigned char gMissionChallengePoints[MISSION_COUNT];
extern float gMenuTitleTime;
extern short gMenuStartPage;    /* one-shot initial page for LEVEL_MENU, or MENU_PAGE_NONE */
extern int gEnteringName;
extern unsigned char gMissionLevels[MISSION_COUNT]; /* starting level of each mission */
extern short gOptionsCursor;    /* selected OPTION_ROW_* */
extern int gPauseOptionsActive;
extern char *gOptionRowLabels[OPTION_ROWS + 1]; /* ends at the first empty label */
extern char *gDifficultyLabels[5];              /* indexed by EASY..JEDI (0 is empty) */
extern char *gOptionValueLabels[OPTION_VALUE_LABEL_COUNT];
extern short gOptionChoices[OPTION_ROWS][OPTION_COLUMNS];
extern TextPoint gOptionRowPositions[OPTION_ROWS];
extern int gMenuMissionCursor;  /* MISSION_RETURN_TOP to MISSION_RETURN_BOTTOM */
extern int gMenuMissionScroll;
extern int gMenuMissionScrollTarget;
extern float gMenuPageAlpha;
extern float gMenuDeniedFlash;
extern float gStickYSum;        /* adds up the vertical stick, positive for up; beyond 1 the cursor moves */
extern float gMenuIdleTime;
extern short gMenuPage;         /* active MENU_PAGE_* */
extern short gMenuNextPage;     /* pending MENU_PAGE_* during page fade, or MENU_PAGE_NONE */
extern short gMenuSlotAction;   /* SLOT_ACTION_* */
extern short gMenuChoosingDifficulty; /* 1 while selecting difficulty for a slot */
extern int gMenuEditingName;
extern float gMenuModelYaw;
extern int gPlayerNameCursor;   /* index of the character being edited */
extern unsigned char *gPlayerNameTarget; /* buffer receiving the entered name */
extern short gNameIsCredits;    /* slot name starts with " Credits" */
extern short gNameIsWolfy;      /* slot name starts with " Wolfy" */
extern short gNameIsWampaStompa; /* stays set once a slot name starts with " Wampa  Stompa" */
extern int gCheatCodeStep;      /* alternating holds counted so far. The code tests for exactly four. */
extern unsigned char gLevelMissions[]; /* mission index (0..9) for each level */
extern int gSkipEpilogue;

extern float gMenuFadeTime;         /* seconds left in menu fade in/out */
/* Forces uppercase, hides digits, space and case hints, labels End as cancel and finishes at the last letter. */
extern int gKeyboardLettersOnly;
extern int gKeyboardUppercase;      /* 1 for uppercase, 0 for lowercase */
extern TextPoint gKeyboardOrigin;   /* origin of the on-screen keyboard (only y is read) */
extern ScreenPoint gKeyboardCursor; /* pointer position over the on-screen keyboard */
extern float gKeyboardIdleTime;     /* key snap strength, reset by stick movement and set to one by the D-pad */
extern unsigned char gKeyboardHoveredKey; /* character under cursor (letter, digit, space, '<', '>', '@') */
/* Only the end key can be disabled. Name entry leaves it enabled. */
extern unsigned char gKeyboardDisabledKey;
extern short gMenuSlotCursor;       /* highlighted save slot (0 to SLOT_COUNT - 1) */
extern unsigned char gPlayerNameDraft[NAME_LENGTH]; /* scratch buffer while editing a name */
extern short gPlayerNameSlot;       /* save slot receiving the edited name */
extern int gPlayerNameMaxLength;    /* maximum editable characters (excluding NUL) */
extern int gPlayerNameHasText;      /* 1 if the submitted name had a non-space character; unread */
extern short gDemoLevelIndex;   /* next entry of gDemoLevels */
extern unsigned char gDemoLevels[7]; /* levels that are shown when nobody plays */
extern int gMenuMissionListX;   /* place of the level list */
extern int gMenuMissionListY;

int playerApplySecretName(void);
int missionIsUnlocked(int mission);
/*
 * The game secrets, for secretIsUnlocked. The number is also the difficulty at which a slot with all challenge
 * points gets it. LEVEL_TITLE and the Wampa Stompa code give all but the last. gPauseSecretLabels explains them.
 */
#define SECRET_LIST 0           /* the row in the pause menu */
#define SECRET_VIEW 1           /* on foot: VIEW_AROUND after three seconds of the view button; the text says five */
#define SECRET_CRAFT 2          /* over the Skyhook: another craft after five seconds of the view button (gShipCraft) */
#define SECRET_POWER 3          /* on foot: health, all weapons and a shield after 15 seconds of the crouch button */
#define SECRET_WAMPAS 4         /* the wampas are friends */
int secretIsUnlocked(int difficulty);
void optionsApply(void);
void playerNameClear(void);
void playerNameBegin(int size, unsigned char *name);
int missionSelectByLevel(int level);
void missionSaveResult(int level);
int missionWasFinished(void);
int playerNameUpdate(void);
void menuDraw(void);

void menuUpdate(void);
void pictureUpdate(Picture *picture);
void pictureUpdateLate(Picture *picture);
void pictureDraw(Picture *picture);
void pictureReceive(Picture *picture, int *message, void *sameMessage);
float pictureSkipToText(void);

void menuRequestMissions(void);

#endif
