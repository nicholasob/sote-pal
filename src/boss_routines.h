#ifndef SOTE_BOSS_ROUTINES_H
#define SOTE_BOSS_ROUTINES_H

#include "boss.h"
#include "frame_time.h"
#include "level_state.h"
#include "node_matrices.h"
#include "random.h"

/* What the single bosses do: 'ATST', 'glad', 'IG88', 'load', 'boba' and 'slav'. */

/* The same for every boss: 500 on easy, 750 on medium, 1000 on hard. What a shot does to each differs, see bossReceive.
 * The bar on the display, the smoke and the flinching count in parts of it. */
#define MAX_HEALTH (500.0f + 250.0f * (DIFFICULTY - 1))

/* A random pitch */
#define PITCH(low, high, scale) (((RANDOM() * ((high) - (low))) + (low)) * (scale))

#define POSITION(boss) ((boss)->matrix[3])
#define SEES(boss, other) bossSeesTarget((boss), other)
#define SEES_PLAYER(boss) SEES(boss, 0)

/* The next frame would go past the end of the clip. */
#define CLIP_ENDS(clip) \
    ((clip) != 0 && (clip)->time + gFrameSeconds * (clip)->rate >= (clip)->info->end)

#define WRAP_ANGLE(angle) \
    if ((angle) > 180.0f) { \
        (angle) -= 360.0f; \
    } \
    if ((angle) < -180.0f) { \
        (angle) += 360.0f; \
    }

#define HIDE_BOSS_NODE(node) \
    if ((node) != 0) { \
        HIDE_NODE(node); \
    }
#define SHOW_BOSS_NODE(node) \
    if ((node) != 0) { \
        SHOW_NODE(node); \
    }

#define COPY4(to, from) \
    (to)[0] = (from)[0]; \
    (to)[1] = (from)[1]; \
    (to)[2] = (from)[2]; \
    (to)[3] = (from)[3]

/*
 * The actions of each boss, for ActionIndex.index. The names come from the clips in the tables and from the states
 * that start them.
 */
extern Action gAtstBossActions[];
#define ATST_BOSS_ACTION_WALK 0
#define ATST_BOSS_ACTION_DIE 1
#define ATST_BOSS_ACTION_IDLE 2 /* 'AFGT', while it sleeps, thinks or waits for the fight */

extern Action gGladiatorActions[];
#define GLADIATOR_ACTION_WAKE 0 /* guess: 'GWAK', nothing starts it */
#define GLADIATOR_ACTION_WALK 1
#define GLADIATOR_ACTION_RAISE 2 /* 'GDUP', raises both arms before firing */
#define GLADIATOR_ACTION_LOWER 3 /* 'GDWN', lowers both arms before moving on */
#define GLADIATOR_ACTION_DIE 4  /* of the first stage */
#define GLADIATOR_ACTION_RISE 5 /* 'GRSE', at the start of the second stage, in which it hovers */
#define GLADIATOR_ACTION_RAISE_2 6 /* same clip 'GDUP' with a slower blend, after GLADIATOR_ACTION_RISE */

extern Action gBobaFettActions[];
#define BOBA_ACTION_STAND 0
#define BOBA_ACTION_LIFT_OFF 1
#define BOBA_ACTION_RISE 2      /* follows by itself */
#define BOBA_ACTION_FALL 3
#define BOBA_ACTION_HOVER 4     /* stays or flies in the air, and shoots there */
#define BOBA_ACTION_LAND 5
#define BOBA_ACTION_SHOOT 6     /* on the ground */
#define BOBA_ACTION_MISSILE 7
#define BOBA_ACTION_FLAME 8
#define BOBA_ACTION_HIT 9
#define BOBA_ACTION_HIT_IN_AIR 10
#define BOBA_ACTION_CRASH 11    /* out of health, he falls to a place below the arena */
#define BOBA_ACTION_LAND_FROM_HOVER 12
#define BOBA_ACTION_LAND_SLOWLY 13 /* while the camera shows him before the fight */

extern Action gIg88Actions[];
#define IG88_ACTION_WALK 0
#define IG88_ACTION_STAND 1
#define IG88_ACTION_SHOOT 2
#define IG88_ACTION_PULSE 3     /* 'IFLM', fires the pulse cannon */
#define IG88_ACTION_LIFT_OFF 4
#define IG88_ACTION_RISE 5      /* follows by itself */
#define IG88_ACTION_LAND 6
#define IG88_ACTION_FALL 7
#define IG88_ACTION_AIM 8       /* while it turns */
#define IG88_ACTION_HIT 9
#define IG88_ACTION_DIE 10

/*
 * guess: the routines that move the six bosses in a frame share this
 * workspace. Seen from the entry stack pointer, aim is at -0x40, gun at -0x80,
 * stretch at -0xC0 and pose at -0xD8 in each of them that uses the field.
 * Only 'slav' (slaveOneMove) uses stretch. The others leave that place free.
 */
typedef struct BossStep {
    Pose pose;                  /* scratch pose for converting a matrix to and from angles */
    StepMatrices mats;
} BossStep;

extern float gBossHitSoundTime;     /* time until the next sound of a hit, runs only while hits come */
extern int gBossHasNewGoal;         /* set with every new goal, never cleared. Boba Fett flies level while it is set */
extern Vec3 gBossFloorPoint;        /* boss position for the ground query, then the floor point */
extern float gBossCenterDistance;   /* distance to the center of the room */
extern float gBossCenterFacing;     /* cosine of the angle to it */
extern float gBossCenterSide;       /* side on which it lies */
extern Vec3 gBossOldPosition;       /* previous boss position */
extern Vec3 gBossGoalDirection;     /* level direction to the goal */
extern Vec3 gBossScratchVec;

/* Lets the boss go over to another state, BOSS_ACTIVE to BOSS_RUNAWAY. */
void bossSetState(Boss *boss, int state);

void gladiatorDecide(Boss *boss);
void atstBossMove(Boss *boss);
void ig88Move(Boss *boss);
void bobaFettMove(Boss *boss);
void slaveOneMove(Boss *boss);
void loaderDroidMove(Boss *boss);

#endif
