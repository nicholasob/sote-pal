#ifndef SOTE_HUD_STATE_H
#define SOTE_HUD_STATE_H

#include "actor_lists.h"
#include "particle_spawn.h"
#include "area.h"

/* guess: all names. The race of the swoop bikes: actors of the kind 'Bike', number 0 belongs to the player. */
typedef struct Racer {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short actorFlags;           /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float bounds[4];            /* 0x60, as in Actor */
    float speed;                /* 0x70, guess */
    char unk74[0x6C];
    unsigned int flags;         /* 0xE0 */
    Area *area;                 /* 0xE4, the part of the track */
    float turn;                 /* 0xE8, guess: only its size counts, for the pitch of the engine */
    char unkEC[0xC];
    Node *node;                 /* 0xF8 */
    char unkFC[0xC];
    float unk108;               /* seconds, starts again after a random time */
    char unk10C[0x10];
    int state;                  /* 0x11C */
    float time;                 /* 0x120, in this state */
    float duration;             /* 0x124, of a crash */
    int health;                 /* 0x128, guess */
    char unk12C[0x1C];
} Racer;

/* Bits of Racer.flags */
#define RACER_PLAYER 1
#define RACER_LEADS 2           /* guess: arrives at 99 percent, the others wait at 97 */
#define RACER_ARRIVED 4         /* guess */

#define RACER_RIDES 0
#define RACER_CRASHES 4
#define RACER_UNK5 5
#define RACER_GONE 6            /* not on the map */

#define KIND_BIKE 0x42696B65    /* 'Bike' */

/* guess: values of D_800DDE20, see actor_list.c */
#define GAME_BEGIN 0
#define GAME_FADE_IN 1
#define GAME_RUNS 2
#define GAME_WON 3
#define GAME_OVER 4
#define GAME_AGAIN 6

/* Leaves the level once. */
#define END_LEVEL(state) \
    if (D_800DDE20 != (state)) { \
        D_800DDE20 = (state); \
        func_80027674(2.0f); \
    }

/* guess: values of D_800DDEB0, the message on the screen; each is followed by the state that shows it */
#define HINT_START 0
#define HINT_CLOSE 10
#define HINT_LOST 20
#define HINT_WON 29

#define RANDOM() ((float)func_800B9750() / 2147483648.0f)
#define RANDOM_RANGE(low, high) (RANDOM() * ((high) - (low)) + (low))

extern int D_800DDE20;          /* state of the game */
extern float D_800DDEA8;        /* time left of the flash after a crash */
extern int D_800DDEB0;          /* message on the screen */
extern int D_800DDED4;          /* the gang has arrived */
extern float D_800DF6E8;        /* time left of the end of the race, negative before */
extern float D_800DE134;
extern float D_800E224C;        /* time left for the display of the lives */
extern float D_800E2264;        /* time left for a colored text */
extern int D_800E2330;          /* lives */
extern Pose D_8018D188;         /* the last good place of the player */
extern Mat4 D_8018F438;         /* what the camera follows at the end */

int func_800B9750(void);

void func_80029200(Racer *racer);
void func_800292D8(Racer *racer, int state);
void func_80029570(Racer *racer);
float func_80029630(Racer *racer);
void func_8002966C(Racer *player);
void func_8002A324(const char *text);

#endif
