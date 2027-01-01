#ifndef SOTE_LEVEL_STATE_H
#define SOTE_LEVEL_STATE_H

#include "object.h"

/* The state of a level. levelApplyState copies 0xCFC bytes of it from the level. The names are guesses. */
typedef struct LevelState {
    Vec3 positions[5][50];      /* guess: a row for each kind: 0 TIE fighters, 1 turrets, 2 asteroids. Not read */
    char unkBB8[0xC8];          /* copied with the record, individual fields unknown */
    float unkC80[20];           /* the ship's turret writes 0, 2 and 3, nobody reads them */
    Pose camera;                /* 0xCD0, used by viewProjectPoint */
    float scale;                /* 0xCE8, scales hit-mark offsets in shot_update.c (0.08 on the train, 1 elsewhere) */
    int areaId;                 /* 0xCEC, of the area where the camera is, or NO_AREA */
    int chosenAreaId;           /* 0xCF0, guess: a button for the makers steps through the areas. No other use */
    int options;                /* 0xCF4, LEVEL_WALLS and LEVEL_MISSILE_CAMERA */
    short drawFlags;            /* 0xCF8, DRAW_* */
    short difficulty;           /* 0xCFA, EASY to HARD as chosen in the menu, MEDIUM in the demos */
} LevelState;

#define NO_AREA -1

/* Bits of LevelState.options */
#define LEVEL_WALLS 1           /* walls and ceilings stop whoever moves; the cheat "Wall Ghost" clears it */
#define LEVEL_MISSILE_CAMERA 2  /* the camera flies along with a missile of the player */

/* Bits of LevelState.drawFlags, read by renderFrameStart and renderFrameFinish */
#define DRAW_STARS 1
#define DRAW_BACKGROUND 2       /* fills the picture with the color of backgroundSetColor first */
#define DRAW_EXTRA_PASS 4       /* nothing sets it */

extern LevelState gLevelState;

/* The difficulty of the level and of a saved player. What belongs only to some difficulties holds the lowest one,
   or the highest one negated: -EASY for easy alone. */
#define EASY 1
#define MEDIUM 2
#define HARD 3
#define JEDI 4                  /* only of a saved player. The level then has HARD and sets gJediDifficulty */

/* The difficulty of the level. Jedi counts as HARD here, gJediDifficulty tells the two apart. */
#define DIFFICULTY gLevelState.difficulty
#define BY_DIFFICULTY(easy, medium, hard) (DIFFICULTY == EASY ? (easy) : DIFFICULTY == HARD ? (hard) : (medium))

void levelStateReset(void);

#endif
