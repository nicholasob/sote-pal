#ifndef SOTE_LEVEL_H
#define SOTE_LEVEL_H

/* The levels in the order of the game. A scene between two levels counts as a level. */
enum {
    LEVEL_TITLE = 0,            /* logos, Part I crawl and Hoth arrival */
    LEVEL_INTRO = 1,
    LEVEL_MENU = 2,
    LEVEL_HOTH = 3,             /* Battle of Hoth */
    LEVEL_ECHO_BASE = 4,        /* Escape from Echo Base */
    LEVEL_ECHO_BASE_WALKER = 5, /* the AT-ST at its end */
    LEVEL_ASTEROIDS = 6,        /* The Asteroid Field */
    LEVEL_SCENE_7 = 7,
    LEVEL_JUNKYARD = 8,         /* Ord Mantell Junkyard, on the train */
    LEVEL_SCENE_9 = 9,
    LEVEL_IG88 = 10,            /* the end of the junkyard */
    LEVEL_SCENE_11 = 11,
    LEVEL_GAME_OVER = 12,
    LEVEL_SCENE_13 = 13,
    LEVEL_GALL = 14,            /* Gall Spaceport */
    LEVEL_BOBA_FETT = 15,       /* and his ship, on Gall */
    LEVEL_SCENE_16 = 16,
    LEVEL_BIKE_RACE = 17,       /* Mos Eisley and Beggar's Canyon */
    LEVEL_SCENE_18 = 18,
    LEVEL_SCENE_19 = 19,
    LEVEL_FREIGHTER = 20,       /* Imperial Freighter Suprosa */
    LEVEL_FREIGHTER_2 = 21,     /* its second part */
    LEVEL_LOADER = 22,          /* the droid at its end */
    LEVEL_SCENE_23 = 23,
    LEVEL_SCENE_24 = 24,
    LEVEL_SEWERS = 25,          /* Sewers of Imperial City */
    LEVEL_PALACE = 26,          /* Xizor's Palace */
    LEVEL_GLADIATOR = 27,       /* the droid at its end */
    LEVEL_SCENE_28 = 28,
    LEVEL_SKYHOOK_FLIGHT = 29,  /* the fight on the way there */
    LEVEL_SKYHOOK = 30,         /* Skyhook Battle */
    LEVEL_CREDITS = 31
};

/* gGameState, the states of a level, of a scene and of the menu */
enum {
    GAME_BEGIN,                 /* loaded, the player sets everything up */
    GAME_FADE_IN,
    GAME_RUNS,
    GAME_WON,                   /* the next level follows */
    GAME_LOST,
    GAME_FADE_OUT,              /* only of the menu */
    GAME_AGAIN,                 /* the race starts over */
    GAME_LEFT                   /* through an area exit: banner and fade to the next part, no bonus screen */
};

extern int gGameState;          /* GAME_BEGIN to GAME_LEFT */

/* guess: the two entry points for level changes. */
extern short gLevel;            /* LEVEL_* */
void levelLoad(short level, short first);
void levelRequest(int index);

/* What the levels have in common, whoever plays */
extern double gLevelTime;           /* seconds since the start of the level. Its next part goes on from there */
extern float gCutsceneTime;         /* seconds left of a camera path, boss view or race finish, negative before */
extern float gDemoTime;             /* time left of the demo */
extern float gBonusScreenTime;      /* time left of the bonus screen */
extern int gActorsStopped;          /* a cheat: enemies stand still, see ACTOR_STOPS */
extern short gOverlayKind;          /* what stops the game, OVERLAY_* */
extern int gLives;
extern short gChallengePoints;      /* challenge points found in the level, also in its earlier parts */
extern short gChallengePointsTotal; /* of so many */
extern int gBonusLives;
extern int gReplaceSave;        /* 1 when YES is selected on the save-update prompt, 0 for NO */

/* For levelLeave, instead of a LEVEL_* */
#define TO_NEXT_LEVEL -1
#define TO_GAME_OVER -2
void levelLeave(int level);
void levelFadeIn(void);
void fadeStart(float seconds);

/* Ends the level in this state, with a fade of two seconds. Once it has ended so, nothing more happens. */
#define END_LEVEL(state) \
    if (gGameState != (state)) { \
        gGameState = (state); \
        fadeStart(2.0f); \
    }

#endif
