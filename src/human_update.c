#include "flight_path.h"
#include "camera.h"
#include "camera_line.h"
#include "missile.h"
#include "frame_time.h"
#include "opponent.h"
#include "player_hud.h"
#include "racer_math.h"
#include "savegame.h"
#include "menu.h"
#include "trace.h"
#include "node_state.h"
#include "player_hud_work.h"
#include "human_update.h"
#include "overlay.h"
#include "sound_driver.h"
#include "view_setup.h"
#include "libc/print.h"
#include "angles.h"
#include "object.h"
#include "render.h"
#include "vector.h"
#include "lighting.h"
#include "input.h"
#include "control_layout.h"
#include "stick.h"
#include "actor.h"
#include "troop.h"
#include "particle_spawn.h"
#include "area.h"
#include "human_late.h"
#include "hud_state.h"
#include "level.h"
#include "racer_move.h"
#include "troop_motion.h"
#include "actor_message.h"
#include "matrix.h"
#include "info_actor.h"
#include "level_events.h"
#include "transform.h"

/* Player tuning values, HUD timers, flags and sound state (0x800E2220..0x800E22BB).
 * guess: these values shared a compilation unit with the player updates. */
float D_800E2220 = 1.0f;        /* speed of a jump */
float D_800E2224 = 1.0f;        /* gravity */
int D_800E2228 = 0;
int D_800E222C = 0;             /* moves in a special way */
double D_800E2230 = 0.0;        /* time since the start of the level */
int D_800E2238 = 0;
float D_800E223C = 100.0f;      /* fuel of a full tank */
float D_800E2240 = 100.0f;      /* full health */
float D_800E2244 = -1.0f;       /* guess: float like the preceding two. No direct reference found. */
float D_800E2248 = 0.0f;        /* HUD blink clock from 0 to 1 */
float D_800E224C = 0.0f;        /* time left for the display of the lives */
float D_800E2250 = 0.0f;        /* time left for the display of the jet pack */
float D_800E2254 = -0.5f;       /* time left of a red or green hurt flash */
float D_800E2258 = -0.5f;       /* time left of a white flash that hurts */
float D_800E225C = -1.0f;       /* time left until the screen brightens */
float D_800E2260 = 1.0f;        /* screen fade level */
float D_800E2264 = 0.0f;        /* time left for a colored text */
float D_800E2268 = 0.0f;
float D_800E226C = 0.0f;
float D_800E2270 = 0.0f;
int D_800E2274 = 0;             /* crouching */
int D_800E2278 = 0;             /* 'Swr!' flag */
int D_800E227C = 0;             /* shoots / 'Yell' flag */
short D_800E2280 = -1;          /* sound that goes on, or -1 */
Vec3 D_800E2284 = { 0.0f, 0.0f, -10000.0f }; /* where the next sound comes from */
float D_800E2290 = -1.0f;       /* how far it can be heard, or -1 for a sound without a place */
float D_800E2294 = 0.0f;
float D_800E2298 = 0.0f;        /* time left of the warning about the jet pack */
float D_800E229C = 0.0f;
float D_800E22A0 = 0.0f;
int D_800E22A4 = 0;             /* the hint about the seekers was shown */
/* guess: five more zero words between the seeker hint and D_800E22BC.
 * They could be a continuation of the hint flags. No direct read identifies their purpose. */
int D_800E22A8[5] = { 0 };

typedef struct ActorBounds {
    float radius;               /* 0x00 */
    float hitRadius;            /* 0x04 */
    float bottom;               /* 0x08 */
    float top;                  /* 0x0C */
} ActorBounds;                  /* 0x10 */

/* What a checkpoint keeps of the player, and of the actor of the kind 'Doly' */
typedef struct CheckpointState {
    ActorTransform transform;   /* 0x00..0x57 */
    ActorBounds bounds;         /* 0x58..0x67 */
    int flags;                  /* 0x68 */
    float unk6C;                /* 0x6C */
    float unk70;                /* 0x70 */
    float unk74;                /* 0x74 */
    float height;               /* 0x78 */
    float thrustTime;           /* 0x7C */
    Vec3 angles;                /* 0x80 */
    Vec3 velocity;              /* 0x8C */
    Vec3 spin;                  /* 0x98 */
    float health;               /* 0xA4 */
    short weapon;               /* 0xA8 */
    short unkAA;                /* 0xAA */
    float fuel;                 /* 0xAC */
    float ammo[AMMO_KINDS];     /* 0xB0..0xC7 */
    float weaponTime;           /* 0xC8 */
    float unkCC;                /* 0xCC */
    float crouchTime;           /* 0xD0 */
    float shieldTime;           /* 0xD4 */
    float slowTime;             /* 0xD8 */
    float unkDC;                /* 0xDC */
    Vec3 headAngles;            /* 0xE0 */
    Vec3 bodyAngles;            /* 0xEC */
    Mat4 look;                  /* 0xF8 */
    Mat4 aim;                   /* 0x138 */
    Vec3 lookAngles;            /* 0x178 */
    Mat4 rotation;              /* 0x184 */
    Mat4 drawn;                 /* 0x1C4 */
    Vec3 relPos;                /* 0x204 */
    ActorTransform dollyTransform; /* 0x210..0x267 */
    Vec3 dollyGoal;            /* 0x268 */
    int nodeMask;               /* 0x274 */
} CheckpointState;

short D_8018F370;               /* challenge points found */
short D_8018F372;               /* challenge points total */
int D_8018F374;                 /* shooting arm pose, 1 to 5 */
float D_8018F378;               /* time in the shooting clip */
float D_8018F37C;               /* previous clip time */
float D_8018F380;
float D_8018F384;
float D_8018F388;               /* return progress after a shot */
float D_8018F38C;               /* arm rest time */
float D_8018F390;               /* pose transition start */
float D_8018F394;               /* pose transition end */
float D_8018F398;               /* arm time after a shot */
float D_8018F39C;               /* pose transition progress */
float D_8018F3A0;
float D_8018F3A4;               /* time until the next cry */
float D_8018F3A8;               /* how long the button for crouching is held */
float D_8018F3AC;               /* looping sound volume */
float D_8018F3B0;               /* looping sound pitch */
Vec3 D_8018F3B8;                /* looping sound place */
float D_8018F3C4;               /* looping sound range */
short D_8018F3C8;               /* hit flash color */
short D_8018F3CA;
short D_8018F3CC;
Vec3 D_8018F3D0;                /* where the last hit came from */
int D_8018F3DC;                 /* the demo presses buttons */
int D_8018F3E0;
int D_8018F3E4;
int D_8018F3E8;
Area *D_8018F3EC;               /* previous player area */
int D_8018F3F0;                 /* guess: another try is needed */
Mat4 D_8018F3F8;                /* what the camera looks at */
Mat4 D_8018F438;                /* the free camera */
Mat4 D_8018F478;                /* the near camera */
short D_8018F4B8;               /* view in use */
float D_8018F4BC;               /* health of the boss, 1 when full */
float D_8018F4C0;               /* time left for the display of the boss */
int D_8018F4C4;                 /* kind of the boss */
Vec3 D_8018F4C8;                /* ground in the frame before */
Actor *D_8018F4D4;              /* the boss that the player ran into */
CheckpointState D_8018F4D8;
float D_8018F750;
float D_8018F754;
Mat4 D_8018F758;

/*
 * The player on foot: which part of the shooting clip is shown, ammunition at the start of a level, and the camera.
 * guess: all names. The clip 'shoo' holds five poses, the arm moves from one time in it to another.
 */

/* Lines of the player's table of actions */
#define ACTION_UNK3 3
#define ACTION_UNK4 4
#define ACTION_SHOOT 20
#define ACTION_UNK27 27

#define FIRE_CHANGES 1          /* the pose may change after this shot */

#define DFOB_TYPE(actor) (*(int *)((char *)(actor) + 0x88))
#define DOT3(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
#define ITEM_CAMERA 0x21

#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)

/* Hint strings in the text table, referenced by D_800E280C */
extern char D_800D4384[];
extern char D_800D52E0[];
extern char D_800D4DDC[];
extern char D_800D5510[];
extern char D_800D53FC[];
extern char D_800D5920[];
extern char D_800D58A0[];
extern char D_800D563C[];
extern char D_800D5468[];
extern char D_800D50B4[];
extern char D_800D539C[];
extern char D_800D4FF8[];
extern char D_800D4E68[];
extern char D_800D5168[];
extern char D_800D51C0[];
extern char D_800D4CB4[];
extern char D_800D4D64[];
extern char D_800D4F80[];
extern char D_800D4F40[];
extern char D_800D4EF4[];
extern char D_800D5328[];
extern char D_800D4D14[];
extern char D_800D5124[];
extern char D_800D5428[];
extern char D_800D4DA4[];
extern char D_800D4E18[];
extern char D_800D5074[];
extern char D_800D5278[];
extern char D_800D534C[];
extern char D_800D5234[];

/* Player state globals immediately preceding D_800E2394 (0x800E22BC..0x800E2393).
 * guess: source boundaries and types of D_800E22BC and D_800E2384. Both are only cleared by sw. */
int D_800E22BC = 0;
int D_800E22C0 = 0;
float D_800E22C4[20] = { 0.0f }; /* vertical speed history over 20 frames */
short D_800E2314 = 0;           /* ring index into D_800E22C4, modulo 20 */
float D_800E2318 = 0.0f;
float D_800E231C = 1000.0f;     /* guess: how far the player sees */
float D_800E2320 = 0.0f;        /* time left during death */
float D_800E2324 = 0.0f;
float D_800E2328 = 0.0f;
int D_800E232C = 0;
int D_800E2330 = 3;             /* lives */
int D_800E2334 = 0;
float D_800E2338 = 0.0f;
float D_800E233C = -1.0f;       /* time until the level is won */
float D_800E2340 = 0.0f;
float D_800E2344 = 0.0f;
Vec3 D_800E2348 = { 0.0f, 0.0f, 0.0f }; /* moves the free camera */
int D_800E2354 = 0;
Vec3 D_800E2358 = { 0.0f, 0.0f, 0.0f }; /* last place in an area */
int D_800E2364 = 0;             /* the camera stays in its place */
int D_800E2368 = 0;
short D_800E236C = 1;           /* how the player is seen */
float D_800E2370 = 4.0f;        /* usual camera distance */
float D_800E2374 = 1.0f;        /* part of the camera turn kept */
float D_800E2378 = 40.0f;       /* max degrees off the back of the target */
float D_800E237C = 15.0f;       /* threshold degrees for faster turn */
Area *D_800E2380 = 0;           /* free-camera area slot passed to func_80009834 */
int D_800E2384 = 0;
float D_800E2388 = 4.0f;        /* base distance of the camera */
float D_800E238C = 0.0f;        /* added distance of the camera */
short D_800E2390 = 0;           /* level-exit triggered flag */

/* id, clip, start, blend, rate, minimum time, length, next, priority */
Action D_800E2394[] = {
    { 0, 'Sstn', 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, -1, 0 },
    { 1, 'mosy', 15.0f, 0.2f, 20.0f, 0.0f, 0.2f, 0, 2 },
    { 2, 'mosy', 15.0f, 0.2f, -20.0f, 0.0f, 0.2f, 0, 2 },
    { ACTION_UNK3, 'shoo', 1.0f, 1.0f, 0.0001f, 0.0f, 5.0f, ACTION_UNK4, 0 },
    { ACTION_UNK4, 'Sstn', 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0, 0 },
    { 5, 'trot', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, 0, 2 },
    { 6, 'trot', 0.0f, 0.2f, -20.0f, 0.0f, 0.5f, 0, 2 },
    { 7, 'trtg', 0.0f, 0.01f, 20.0f, 0.0f, 0.5f, ACTION_SHOOT, 2 },
    { 8, 'trtg', 0.0f, 0.01f, -20.0f, 0.0f, 0.5f, ACTION_SHOOT, 2 },
    { 9, 'flyy', 30.0f, 0.25f, 0.0f, 0.1f, 0.5f, 13, 3 },
    { 10, 'flyy', 30.0f, 0.25f, 0.0f, 0.1f, 0.5f, 13, 3 },
    { 11, 'jmpF', 0.0f, 0.01f, 30.0f, 0.01f, 0.01f, 12, 4 },
    { 12, 'jmpF', 6.0f, 0.01f, 30.0f, 0.8f, 0.8f, 13, 4 },
    { 13, 'jmpF', 30.0f, 0.01f, 0.0f, 0.1f, 0.0f, 13, 4 },
    { 14, 'jmpF', 30.0f, -1.0f, 30.0f, 0.0f, 0.15f, 0, 5 },
    { 15, 'acta', 0.0f, 0.3f, 20.0f, 0.4f, 0.4f, 0, 0 },
    { 16, 'actb', 0.0f, 0.2f, 20.0f, 0.3f, 0.3f, 0, 0 },
    { 17, 'trnl', 0.0f, 0.5f, 20.0f, 0.0f, 0.3f, 0, 2 },
    { 18, 'trnr', 0.0f, 0.5f, -20.0f, 0.0f, 0.3f, 0, 2 },
    { 19, 'crou', 0.0f, 0.2f, 30.0f, 0.0f, 0.2f, 0, 2 },
    { ACTION_SHOOT, 'shoo', 0.2f, 0.01f, 0.0001f, 0.0f, 4.0f, ACTION_UNK4, 1 },
    { 21, 'shfl', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, 0, 2 },
    { 22, 'shfr', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, 0, 2 },
    { 23, 'diea', 0.0f, 0.2f, 15.0f, 5.0f, 5.0f, -1, 7 },
    { 24, 'SFid', 0.0f, 0.4f, 6.0f, 0.0f, 6.0f, ACTION_UNK4, 0 },
    { 25, 'fall', 0.0f, 0.2f, 15.0f, 0.0f, 100.0f, 25, 6 },
    { 26, 'drwn', 0.0f, 0.2f, 5.0f, 0.0f, 100.0f, 26, 6 },
    { ACTION_UNK27, 'shoo', 1.0f, 1.0f, 0.0001f, 0.0f, 0.0f, -1, 0 },
    { -1 }
};

ActionState D_800E27A8 = { 0.0f, D_800E2394, D_800E2394 };
int D_800E27B4 = 16;            /* alternates between actions 15 ('acta') and 16 ('actb') */

Weapon D_800E27B8[] = {
    { -1, 0, 0, 20 },
    { HUMAN_WEAPON_1, 0, 1, 1 },
    { HUMAN_WEAPON_2, 0, 2, 4 },
    { HUMAN_WEAPON_3, 0, 3, 1 },
    { HUMAN_WEAPON_4, 0, 4, 1 },
    { HUMAN_WEAPON_5, 0, 5, 1 },
    { -1, 0, 6, 0 }
};

char *D_800E280C[] = {
    D_800D4384, D_800D52E0, D_800D4DDC, D_800D5510, D_800D53FC,
    D_800D5920, D_800D58A0, D_800D563C, D_800D5468, D_800D50B4,
    D_800D539C, D_800D4FF8, D_800D4E68, D_800D5168, D_800D51C0,
    D_800D4CB4, D_800D4D64, D_800D4F80, D_800D4F40, D_800D4EF4,
    D_800D5328, D_800D4D14, D_800D5124, D_800D5428, D_800D4DA4,
    D_800D4E18, D_800D5074, D_800D5278, D_800D534C, D_800D5234
};

KeyPosition D_800E2884[] = {
    { 25, 132 },
    { 25, 92 },
    { 25, 52 },
    { 25, 12 }
};

extern int D_800D1180;          /* guess: rays also hit the back of a triangle */
extern int D_800D13B4;          /* guess: forget the current area */
extern float (*D_8018F2B8)[4];  /* what the camera looks at in the end */
extern Vec3 D_8018F2C0;         /* offset from there */
extern Vec3 D_8018F2D0;
extern Boss *D_8018F2DC;        /* the boss that the player has beaten */
/* guess: the view matrices and the active mode belong together. */

/* Chooses the time of the arm at rest and after the shot, both by chance. */
void func_80068C70(Human *human, int unused)
{
    int random = func_800B9750() & 0x7FFF;

    switch (D_8018F374) {
    case 1:
        switch (random % 3) {
        case 0:
            D_8018F38C = 2.0f;
            break;
        case 1:
            D_8018F38C = 19.0f;
            break;
        case 2:
            D_8018F38C = 26.0f;
            break;
        }
        break;
    case 2:
        switch (random % 3) {
        case 0:
            D_8018F38C = 4.0f;
            break;
        case 1:
            D_8018F38C = 21.0f;
            break;
        case 2:
            D_8018F38C = 28.0f;
            break;
        }
        break;
    case 3:
        switch (random % 3) {
        case 0:
            D_8018F38C = 6.0f;
            break;
        case 1:
            D_8018F38C = 13.0f;
            break;
        case 2:
            D_8018F38C = 30.0f;
            break;
        }
        break;
    case 4:
        switch (random % 3) {
        case 0:
            D_8018F38C = 8.0f;
            break;
        case 1:
            D_8018F38C = 15.0f;
            break;
        case 2:
            D_8018F38C = 32.0f;
            break;
        }
        break;
    case 5:
        switch (random % 3) {
        case 0:
            D_8018F38C = 10.0f;
            break;
        case 1:
            D_8018F38C = 17.0f;
            break;
        case 2:
            D_8018F38C = 24.0f;
            break;
        }
        break;
    }
    if (RANDOM() < 0.5) {
        D_8018F398 = RANDOM() + D_8018F38C;
    } else {
        D_8018F398 = D_8018F38C - 1.0f;
        if (D_8018F398 != 1.0f && D_8018F398 != 12.0f && D_8018F398 != 23.0f) {
            D_8018F398 = D_8018F38C - RANDOM();
        }
    }
}

/* Goes on to another pose. */
void func_80068FFC(Human *human)
{
    int random;

    D_8018F39C = 0.001f;
    D_8018F3A0 = RANDOM_RANGE(1.0, 2.0);
    random = func_800B9750() & 0x7FFF;
    switch (D_8018F374) {
    case 1:
        switch (random % 4) {
        case 0:
        case 1:
            D_8018F390 = 39.0f;
            D_8018F394 = 40.0f;
            D_8018F374 = 3;
            break;
        case 2:
            D_8018F390 = 44.0f;
            D_8018F394 = 43.0f;
            D_8018F374 = 4;
            break;
        case 3:
            D_8018F390 = 39.0f;
            D_8018F394 = 38.0f;
            D_8018F374 = 5;
            break;
        }
        break;
    case 2:
        switch (random % 4) {
        case 0:
            D_8018F390 = 35.0f;
            D_8018F394 = 34.0f;
            D_8018F374 = 1;
            break;
        case 1:
            D_8018F390 = 35.0f;
            D_8018F394 = 36.0f;
            D_8018F374 = 3;
            break;
        case 2:
            D_8018F390 = 42.0f;
            D_8018F394 = 43.0f;
            D_8018F374 = 4;
            break;
        case 3:
            D_8018F390 = 42.0f;
            D_8018F394 = 41.0f;
            D_8018F374 = 5;
            break;
        }
        break;
    case 3:
        switch (random % 4) {
        case 0:
            D_8018F390 = 40.0f;
            D_8018F394 = 39.0f;
            D_8018F374 = 1;
            break;
        case 1:
            D_8018F390 = 36.0f;
            D_8018F394 = 35.0f;
            D_8018F374 = 2;
            break;
        case 2:
            D_8018F390 = 36.0f;
            D_8018F394 = 37.0f;
            D_8018F374 = 4;
            break;
        case 3:
            D_8018F390 = 40.0f;
            D_8018F394 = 41.0f;
            D_8018F374 = 5;
            break;
        }
        break;
    case 4:
        switch (random % 4) {
        case 0:
            D_8018F390 = 43.0f;
            D_8018F394 = 44.0f;
            D_8018F374 = 1;
            break;
        case 1:
            D_8018F390 = 43.0f;
            D_8018F394 = 42.0f;
            D_8018F374 = 2;
            break;
        case 2:
            D_8018F390 = 37.0f;
            D_8018F394 = 36.0f;
            D_8018F374 = 3;
            break;
        case 3:
            D_8018F390 = 37.0f;
            D_8018F394 = 38.0f;
            D_8018F374 = 5;
            break;
        }
        break;
    case 5:
        switch (random % 4) {
        case 0:
            D_8018F390 = 38.0f;
            D_8018F394 = 39.0f;
            D_8018F374 = 1;
            break;
        case 1:
            D_8018F390 = 41.0f;
            D_8018F394 = 42.0f;
            D_8018F374 = 2;
            break;
        case 3:
            D_8018F390 = 38.0f;
            D_8018F394 = 37.0f;
            D_8018F374 = 4;
            break;
        case 2:
            D_8018F390 = 41.0f;
            D_8018F394 = 40.0f;
            D_8018F374 = 3;
            break;
        }
        break;
    }
    func_80068C70(human, 1);
}

/* Moves the clip to its time, slower towards the end. */
void func_8006952C(Human *human)
{
    float part;

    if (D_8018F39C > 0.0f) {
        part = D_8018F39C;
        part = part * part;
        part = 1.0 - part;
        part = part * part;
        part = 1.0 - part;
        D_8018F378 = (D_8018F394 - D_8018F390) * part + D_8018F390;
        func_800188C0(&human->motion, 'shoo', D_8018F378);
        D_800E2394[ACTION_SHOOT].time = D_8018F378;
        D_8018F37C = D_8018F378;
    } else {
        part = D_8018F388;
        part = part * part;
        part = 1.0 - part;
        part = part * part;
        part = 1.0 - part;
        D_8018F378 = (D_8018F398 - D_8018F38C) * part + D_8018F38C;
        D_8018F378 = (D_8018F378 + D_8018F37C) / 2;
        func_800188C0(&human->motion, 'shoo', D_8018F378);
        D_800E2394[ACTION_SHOOT].time = D_8018F378;
        D_8018F37C = D_8018F378;
    }
}

/* A shot. from and to are used if both are above 0. */
void func_80069694(Human *human, float part, float from, float to, int options)
{
    if (D_8018F39C > 0.0f) {
        return;
    }
    D_8018F388 = 0.0f;
    if (from > 0.0f && to > 0.0f) {
        D_8018F38C = from;
        D_8018F398 = to;
    } else {
        func_80068C70(human, 0);
        if (RANDOM() < 0.08 && (options & FIRE_CHANGES)) {
            func_80068FFC(human);
        }
    }
    D_8018F378 = (D_8018F398 - D_8018F38C) * part + D_8018F38C;
    D_8018F37C = D_8018F378;
    D_8018F388 = part;
    D_8018F380 = RANDOM_RANGE(1.0, 2.0);
    D_8018F384 = RANDOM_RANGE(0.5, 1.5);
    D_800E2394[ACTION_UNK4].blend = D_800E2394[ACTION_UNK4].minimum = RANDOM_RANGE(0.5, 1.5);
    D_800E2394[ACTION_SHOOT].minimum = RANDOM_RANGE(3.0, 6.0);
    D_800E2394[ACTION_UNK3].blend = RANDOM_RANGE(1.0, 2.0);
    D_800E2394[ACTION_UNK27].blend = RANDOM_RANGE(0.3, 1.0);
    func_8006952C(human);
}

/* Is a lower floor near, more than 10 below the player? */
int func_80069910(Human *human)
{
    float height;
    float lowest;
    int count;
    int i;
    void *item;
    float floor;
    Area *area;
    float limit;
    float childFloor;

    if (human == 0) {
        return 0;
    }
    if (human->area == 0) {
        return 0;
    }
    lowest = height = human->matrix[3][2];
    item = func_80019038(human->area, 2);
    if (item) {
        floor = *(float *)&item;        /* the item is the height itself */
        if (floor < height) {
            lowest = floor;
        }
    }
    count = func_800190C4(human->area);
    for (i = 0; i < count; i++) {
        area = func_80019108(human->area, i);
        if (area) {
            item = func_80019038(area, 2);
            if (item) {
                childFloor = *(float *)&item;
                if (childFloor < lowest) {
                    lowest = childFloor;
                }
            }
        }
    }
    limit = height - 10.0f;
    if (lowest < limit) {
        return 1;
    }
    return 0;
}

/* Counts the objects of the kind 'Dfob' with the type 0x15. */
int func_80069A38(void)
{
    ActorList **lists;
    ActorList *list;
    Actor *actor;
    short i;
    int count;

    count = 0;
    for (lists = D_80113E00; *lists; lists++) {
        list = *lists;
        if (list->kind == 'Dfob') {
            actor = list->actors;
            for (i = 0; i < list->count; i++) {
                if (DFOB_TYPE(actor) == 0x15) {
                    count++;
                }
                actor = NEXT_ACTOR(actor, list);
            }
            return count;
        }
    }
    return 0;
}

/* The ammunition of the saved game */
void func_80069ACC(Human *human)
{
    int i;
    int level;

    level = SLOT.unk2;
    for (i = 0; i < AMMO_KINDS - 1; i++) {
        human->ammo[i + 1] = SLOT.unk27[level][i];
    }
    human->ammo[0] = 100.0f;
    if (human->ammo[1] > 0.0f) {
        human->flags |= HUMAN_WEAPON_1;
    }
    if (human->ammo[2] > 0.0f) {
        human->flags |= HUMAN_WEAPON_2;
    }
    if (human->ammo[3] > 0.0f) {
        human->flags |= HUMAN_WEAPON_3;
    }
    if (human->ammo[4] > 0.0f) {
        human->flags |= HUMAN_WEAPON_4;
    }
    if (human->ammo[5] > 0.0f) {
        human->flags |= HUMAN_WEAPON_5;
    }
}

void func_80069D48(Human *unused, Vec3 unusedPush)
{
}

/* Puts the near camera behind the player. Returns 1 if a wall is close behind. */
int func_80069D54(Human *human, float up, float back)
{
    Vec3 place;
    /* guess: names and grouping of the camera calculation. */
    const float radius = 1.0f;
    const double limit = 2.5;
    const float *forward;
    Vec4 *camera;
    const float *origin;
    CameraLine line;
    float distance;
    float clearance;
    Actor *hitActor;
    Area *hitArea;
    const float *eyes;
    int isClose;

    eyes = human->look[3];
    vec3Copy(place, eyes);
    forward = human->look[1];
    vec3AddScaled(place, place, -back, forward);
    place[2] += up;
    distance = func_80065DF0(place, eyes, human->area, &hitActor, &hitArea, radius, 0);
    if (distance > 0.0f && distance < limit) {
        isClose = 1;
    } else {
        isClose = 0;
    }
    if (distance > 0.0f) {
        origin = human->look[3];
        line.offset[0] = place[0] - origin[0];
        line.offset[1] = place[1] - origin[1];
        line.offset[2] = place[2] - origin[2];
        vec3Normalize(line.offset);
        clearance = distance - radius;
        vec3AddScaled(place, human->look[3], clearance, line.offset);
    }
    func_8000D458(human->area, place, radius, 0.0f, 3, 0);
    camera = D_8018F478;
    func_80010F10(camera);
    vec3Copy(camera[3], place);
    func_800096C0(CAMERA_NEAR, VIEW_LOOK_3, camera, PLACE_MATRIX);
    func_800097D8(CAMERA_NEAR, human->look, PLACE_MATRIX);
    return isClose;
}

/* Is there room for the near camera? */
int func_80069F1C(Human *human)
{
    int isClose;
    /* guess: both near cameras keep the two distances and both source rows. */
    const float up = 12.0f;
    const float back = 4.0f;
    const float *eyePosition;
    const float *cameraPosition;
    Vec3 eyes;
    Vec3 place;

    isClose = func_80069D54(human, up, back);
    eyePosition = human->look[3];
    cameraPosition = D_8018F478[3];
    COPY3(eyes, eyePosition);
    COPY3(place, cameraPosition);
    if (human->flags & HUMAN_UNDER_WATER) {
        isClose = 1;
    }
    return !isClose;
}

/*
 * Puts the free camera into a direction from the player, as far as the walls allow, or into a place. Tries up to four
 * directions near the given one.
 */
void func_80069F98(Human *human, Vec3 direction, float distance, int isPlace)
{
    Vec3 way;
    Vec3 from;
    Vec3 offset;
    Vec3 to;
    Vec3 last;
    float found;
    int tries;
    int i;
    Actor *hitActor;
    Area *hitArea;
    Area *area;
    Vec3 camera;
    Vec3 spot;
    float best;

    D_8018F3F0 = 0;
    D_800D13B4 = 1;
    if (D_800DF6E8 > 0.0 || human == 0) {
        mat4Copy(D_8018F3F8, D_8018F2B8);
        vec3Add(D_8018F3F8[3], D_8018F3F8[3], D_8018F2C0);
        vec3Copy(camera, D_8018F2D0);
        vec3Copy(direction, D_8018F2D0);
    }
    if (human && (human->flags & HUMAN_FELL)) {
        return;
    }
    if (D_800E2320 > 0.0) {
        return;
    }
    if (isPlace || D_800DF6E8 > 0.0) {
        vec3Copy(camera, direction);
    } else {
        best = -1.0f;
        for (tries = 0; tries < 4 && best < distance; tries++) {
            vec3Copy(way, direction);
            vec3Normalize(way);
            for (i = 0; i < 3; i++) {
                way[i] += RANDOM_SIGNED() * 0.25;
            }
            way[2] += RANDOM_SIGNED() * 0.25;
            vec3Normalize(way);
            if (D_800DF6E8 <= 0.0) {
                COPY3(from, human->look[3]);
                area = human->area;
            } else {
                COPY3(from, D_8018F3F8[3]);
                if (D_8018F2DC) {
                    area = D_8018F2DC->area;
                } else {
                    COPY3(spot, D_8018F2D0);
                    area = func_8000C7F8(0, spot);
                }
            }
            offset[0] = way[0] * distance;
            offset[1] = way[1] * distance;
            offset[2] = way[2] * distance;
            vec3Copy(way, offset);
            vec3Normalize(way);
            to[0] = from[0] + offset[0];
            to[1] = from[1] + offset[1];
            to[2] = from[2] + offset[2];
            found = func_80065DF0(to, from, area, &hitActor, &hitArea, 0.0f, 0);
            if (found > 0.0) {
                vec3AddScaled(to, from, found / 2, way);
            } else {
                found = distance / 2;
                vec3AddScaled(to, from, found / 2, way);
            }
            if (best < 0.0 || best < found) {
                best = found;
                vec3Copy(camera, to);
            }
        }
    }
    func_80010F10(D_8018F438);
    vec3Copy(D_8018F438[3], camera);
    func_800096C0(CAMERA_FREE, VIEW_LOOK_3, D_8018F438, PLACE_MATRIX);
    if (D_800DF6E8 <= 0.0 && human) {
        func_800097D8(CAMERA_FREE, human->look, PLACE_MATRIX);
    } else {
        func_800097D8(CAMERA_FREE, D_8018F3F8, PLACE_MATRIX);
    }
    D_800D13B0 = 1;
    vec3Copy(last, D_8018F438[3]);
}

/* Moves the free camera if the player is hidden, too far away or too near. */
void func_8006A494(Human *human, int again)
{
    Vec3 way;
    Vec3 from;
    Vec3 spot;
    Area *area;
    float length;
    float range;
    float square;
    float limit;
    float nearest;
    float distance;
    Actor *hitActor;
    Area *hitArea;
    float stayLimit;
    int moved;
    int isPushed;
    static float hidden = 0.0f;     /* how long the player has been hidden from the camera */
    static float wait = 0.0f;       /* time until the camera may move again */

    nearest = 900.0f;
    moved = 0;
    isPushed = 0;
    range = D_800E231C * 0.25;
    square = range * range;
    if (square < nearest) {
        nearest = square;
    }
    if (wait >= 0.0) {
        wait -= D_80190068;
    }
    if (human->flags & HUMAN_FELL) {
        return;
    }
    if (D_800E2364 == 0) {
        D_8018F438[3][0] = D_8018F438[3][0] + D_800E2348[0];
        D_8018F438[3][1] = D_8018F438[3][1] + D_800E2348[1];
        D_8018F438[3][2] = D_8018F438[3][2] + D_800E2348[2];
        if (DOT3(D_800E2348, D_800E2348) > 0.01f) {
            isPushed = 1;
        }
    }
    if (D_800DF6E8 > 0.0) {
        mat4Copy(D_8018F3F8, D_8018F2B8);
        vec3Add(D_8018F3F8[3], D_8018F3F8[3], D_8018F2C0);
        func_80069F98(human, human->look[3], 40.0f, 0);
        D_800E2280 = -1;
        D_800E2290 = -1.0f;
    }
    if (again == 0) {
        if (D_800DF6E8 <= 0.0) {
            COPY3(from, human->look[3]);
            area = human->area;
        } else {
            COPY3(from, D_8018F3F8[3]);
            if (D_8018F2DC) {
                area = D_8018F2DC->area;
            } else {
                COPY3(spot, D_8018F2D0);
                area = func_8000C7F8(0, spot);
            }
        }
        SUBTRACT3(way, from, D_8018F438[3]);
        if (way[2] > 0.0f && way[2] < 6.0f) {
            way[2] = 0.0f;
        }
        length = DOT3(way, way);
        D_800D1180 = 1;
        distance = func_80065DF0(D_8018F438[3], from, area, &hitActor, &hitArea, 0.0f, 0);
        D_800D1180 = 0;
        if (distance > 0.0) {
            hidden += D_80190068;
        } else {
            hidden = 0.0f;
        }
        if (D_800E2364) {
            stayLimit = 0.5f;
            if (D_800E2368 || isPushed) {
                stayLimit = 0.01f;
            }
            if (hidden > stayLimit) {
                func_8006AB64(human, D_800E236C, 0.0f);
            }
            return;
        }
        if (wait <= 0.0) {
            if (isPushed) {
                limit = 0.01f;
            } else {
                limit = 0.25f;
            }
            if (hidden > limit || length > nearest || length < 2.25f) {
                vec3Normalize(way);
                way[2] /= 2;
                func_80069F98(human, way, 40.0f, 0);
                moved = 1;
                wait = 1.0f;
            }
        }
    }
    if (D_8018F3F0) {
        func_80069F98(human, human->look[1], 20.0f, 0);
    }
    if (D_800E2364 == 0 && (moved || again)) {
        if (D_800DF6E8 <= 0.0) {
            COPY3(from, human->look[3]);
        } else {
            COPY3(from, D_8018F3F8[3]);
        }
        SUBTRACT3(way, from, D_8018F438[3]);
        if (way[2] > 0.0f) {
            way[2] = 0.0f;
        }
        length = DOT3(way, way);
        if (length < 2.25f) {
            vec3Normalize(way);
            way[2] /= 2;
            func_80069F98(human, way, 20.0f, 0);
        }
    }
}

/* Leaves the camera in the place that the area gives, or below its ceiling. */
void func_8006AA8C(Human *human)
{
    float ceiling;
    void *item;
    Vec3 place;
    float *point;

    D_800E2364 = 1;
    place[0] = human->area->position[0];
    place[1] = human->area->position[1];
    place[2] = human->area->position[2];
    point = func_80019038(human->area, ITEM_CAMERA);
    if (point) {
        COPY3(place, point);
    } else {
        item = func_80019038(human->area, ITEM_CEILING);
        if (item) {
            ceiling = *(float *)&item;  /* the item is the height itself */
            place[2] = ceiling - 0.1;
        }
    }
    func_80069F98(human, place, 0.0f, 1);
    func_8006A494(human, 1);
    D_800D13B0 = 1;
}

/* Changes the way the player is seen. */
void func_8006AB64(Human *human, int mode, float duration)
{
    int camera;

    camera = -1;
    D_800D13B0 = 1;
    D_8018F4B8 = mode;
    D_800E236C = mode;
    switch (mode) {
    case VIEW_0:
        func_8000AB00(0);
        D_800E2364 = 0;
        camera = 4;
        break;
    case VIEW_FREE:
        if (human->area && (human->area->flags & AREA_FIXED_CAMERA)) {
            func_8006AA8C(human);
        } else {
            func_80069F98(human, human->look[1], 20.0f, 0);
            func_8006A494(human, 1);
        }
        func_8000AB00(0);
        camera = CAMERA_FREE;
        break;
    case VIEW_NEAR:
        func_8000AB00(0);
        D_800E2364 = 0;
        if (func_80069F1C(human)) {
            camera = CAMERA_NEAR;
        } else {
            func_8006AB64(human, VIEW_1, 0.0f);
        }
        break;
    case VIEW_1:
        func_8000AB00(0);
        D_800E2364 = 0;
        camera = 7;
        break;
    case VIEW_2:
        func_800072C0(20, 4, 0.375f, 32000, 0);
        func_8000AB00(1);
        D_800E2364 = 0;
        camera = 5;
        break;
    case VIEW_3:
        break;
    }
    if (camera >= 0) {
        if (duration > 0.1) {
            func_8000987C(camera, duration);
        } else {
            func_80009998(camera);
        }
    }
}

/*
 * What the screen shows about the player on foot: lives, health, ammunition, fuel, warnings and messages.
 * guess: all names. The numbers are entries of the display, see func_800093DC.
 */

#define FADE_COLOR -101
#define FADE_STRENGTH -102

#define ENTRY_LIVES 9
#define ENTRY_SHIELD 10
#define ENTRY_HEALTH 11
#define ENTRY_PACK 12
#define ENTRY_SLOW 13
#define ENTRY_JET 14            /* three pictures of the small flame, then three of the large one */
#define ENTRY_HEALTH_TEXT 21
#define ENTRY_FUEL_TEXT 23
#define ENTRY_LIVES_TEXT 24
#define ENTRY_AMMO_TEXT 25
#define ENTRY_WARNING 35
#define ENTRY_MESSAGE 36
#define ENTRY_HINT 37
#define ENTRY_MESSAGE_2 38      /* the message before */
#define ENTRY_MESSAGE_3 39
#define ENTRY_KEY_1 50
#define ENTRY_KEY_2 51
#define ENTRY_VIEW 52
#define ENTRY_KEY_3 53
#define ENTRY_BOSS_NAME 56
#define ENTRY_BOSS_HEALTH 57
#define ENTRIES 60

#define VIEW_FREE 4
#define CAMERA_FREE 9

#define HIDE(index) func_800093DC(index, -1000, 0)
#define RANDOM() ((float)func_800B9750() / 2147483648.0f)

/* Goes from 510 to 0 in a second. The remainder by 256 blinks twice. */
#define BLINK() ((1.0f - D_800E2248) * 2 * 255.0f)

#define CLAMP_BYTE(value) \
    if ((value) < 0) { \
        (value) = 0; \
    } \
    if ((value) > 255) { \
        (value) = 255; \
    }

extern char D_800D43FC[];       /* "AIR" */
extern char D_800D4404[];       /* "AT-ST" */
extern char D_800D4470[];       /* "Boba Fett" */
extern char D_800D44C0[];       /* "Dianoga Eye" */
extern char D_800D452C[];       /* "Gladiator" */
extern char D_800D4560[];       /* "IG-88" */
extern char D_800D45A0[];       /* "Jetpack Malfunction" */
extern char D_800D45C8[];       /* "Loader Droid" */
extern char D_800D46C8[];       /* "Slave 1" */
extern char D_800D4734[];       /* "Tentacle" */
extern int D_800D5B34;          /* hides the display */
extern int D_800D5B38;          /* guess: shows that the camera is free */
extern float D_800DE134;
extern float D_800DF6E8;        /* time left of the end of the level */

int func_800B9750(void);

/* Shows everything for one frame. */
void func_8006AD14(Human *human, int unused)
{
    static short side = 1;          /* 1 or -1, shakes the picture after a hit */
    HudHeader hud;
    char text[88];
    const KeyPosition *key;
    HudMeter meter;
    HudReadout readout;
    short ammo;
    HudDrawState state;
    HudFlash flash;
    short weaponIcon;

    D_800E2248 += D_80190068 / 1;
    if (D_800E2248 > 1.0f) {
        D_800E2248 -= 1.0f;
    }
    if (D_800E224C > 0.0) {
        D_800E224C -= D_80190068 / 10.0;
        if (D_800E224C < 0.0) {
            D_800E224C = 0.0f;
        }
        hud.alpha = D_800E224C * 255.0;
        func_800093DC(ENTRY_LIVES, 25, 15);
        func_8000948C(ENTRY_LIVES, 255, 255, 255, hud.alpha);
        func_800BFFF0(text, "~f3~ox%d", D_800E2330);
        func_80009528(ENTRY_LIVES_TEXT, text);
        func_800093DC(ENTRY_LIVES_TEXT, 64, 17);
        readout.livesTextAlpha = hud.alpha / 2;
        func_8000948C(ENTRY_LIVES_TEXT, 255, 255, 255, readout.livesTextAlpha);
    } else {
        func_800093DC(ENTRY_LIVES, -1000, -1000);
        func_800093DC(ENTRY_LIVES_TEXT, -1000, -1000);
    }
    if (human->flags & HUMAN_SHIELD) {
        if (human->shieldTime < 10.0f) {
            func_800093DC(ENTRY_SHIELD, 75, 185);
            func_8000948C(ENTRY_SHIELD, 255, 255, 255, (1.0f - D_800E2248) * (human->shieldTime * 200.0f / 10.0f));
        } else {
            func_800093DC(ENTRY_SHIELD, 75, 185);
            readout.shieldAlpha = RANDOM() * 127.0f + 128.0f;
            func_8000948C(ENTRY_SHIELD, 255, 255, 255, readout.shieldAlpha);
        }
    } else {
        HIDE(ENTRY_SHIELD);
    }
    weaponIcon = D_800E27B8[human->weapon].picture;
    func_800093DC(weaponIcon, 215, 185);
    state.line = 0;
    if (human->flags & HUMAN_KEY_3) {
        key = &D_800E2884[state.line];
        func_800093DC(ENTRY_KEY_3, key->x, key->y);
        state.line++;
    } else {
        HIDE(ENTRY_KEY_3);
    }
    if (human->flags & HUMAN_KEY_2) {
        key = &D_800E2884[state.line];
        func_800093DC(ENTRY_KEY_2, key->x, key->y);
        state.line++;
    } else {
        HIDE(ENTRY_KEY_2);
    }
    if (human->flags & HUMAN_KEY_1) {
        key = &D_800E2884[state.line];
        func_800093DC(ENTRY_KEY_1, key->x, key->y);
    } else {
        HIDE(ENTRY_KEY_1);
    }
    if (D_800D5B38) {
        if (D_8018F4B8 == VIEW_FREE) {
            hud.red = 255;
            hud.green = 255;
            hud.blue = 255;
            hud.alpha = 255;
        } else {
            hud.alpha = 0;
        }
        if (hud.alpha == 0) {
            HIDE(ENTRY_VIEW);
        } else {
            func_8000948C(ENTRY_VIEW, hud.red, hud.green, hud.blue, hud.alpha);
            func_800093DC(ENTRY_VIEW, 175, 185);
        }
    } else {
        HIDE(ENTRY_VIEW);
    }
    hud.x = 25;
    hud.y = 185;
    func_800093DC(ENTRY_HEALTH, hud.x, hud.y);
    func_8000948C(ENTRY_HEALTH, 255, 255, 255, 255);
    hud.x += 22;                    /* the number stands beside the picture */
    hud.y += 3;
    meter.percent = human->health * 100.0f / D_800E2240;
    if (meter.percent > 0.0f && meter.percent < 1.0f) {
        meter.percent = 1.0f;
    }
    readout.healthPercent = meter.percent;
    func_800BFFF0(text, "~f3~o~c%d", readout.healthPercent);
    func_80009528(ENTRY_HEALTH_TEXT, text);
    func_800093DC(ENTRY_HEALTH_TEXT, hud.x, hud.y);
    if (human->flags & HUMAN_SHIELD) {
        hud.red = 128;
        hud.green = 128;
        hud.blue = 255;
        hud.alpha = 128;
    } else if (meter.percent > 75) {
        hud.red = 0;
        hud.green = 255;
        hud.blue = 0;
        hud.alpha = 128;
    } else if (meter.percent > 33) {
        hud.red = (75.0f - meter.percent) * 255.0f / 42.0f;
        hud.green = 255;
        hud.blue = 0;
        hud.alpha = 128;
    } else if (meter.percent > 10) {
        hud.red = 255;
        hud.green = 255.0f * meter.percent / 33.0f;
        hud.blue = 0;
        hud.alpha = 128;
    } else {
        hud.red = 255;
        hud.green = 255.0f * meter.percent / 33.0f;
        hud.blue = 0;
        hud.alpha = (1.0f - D_800E2248) * 200.0f;
    }
    if ((human->flags & HUMAN_UNDER_WATER) && D_800E2294 > 45.0f) {
        hud.alpha = BLINK();
        hud.alpha %= 256;
    }
    func_8000948C(ENTRY_HEALTH_TEXT, hud.red, hud.green, hud.blue, hud.alpha);
    ammo = human->ammo[human->weapon] + 0.5f;
    func_800BFFF0(text, "~f3~r~o%d", ammo);
    func_80009528(ENTRY_AMMO_TEXT, text);
    func_800093DC(ENTRY_AMMO_TEXT, 290, 188);
    if (ammo < D_800E27B8[human->weapon].cost) {
        func_8000948C(ENTRY_AMMO_TEXT, 255, 0, 0, (1.0f - D_800E2248) * 200.0f);
    } else {
        func_8000948C(ENTRY_AMMO_TEXT, 0, 255, 0, 128);
    }
    if ((human->flags & HUMAN_FLIES) || human->fuel < D_800E223C) {
        D_800E2250 = 1.0f;
    }
    if ((human->flags & HUMAN_PACK) && D_800E2250 > 0.0) {
        D_800E2250 -= D_80190068 / 10.0;
        if (D_800E2250 < 0.0) {
            D_800E2250 = 0.0f;
        }
        hud.alpha = D_800E2250 * 255.0;
        func_800093DC(ENTRY_PACK, 215, 15);
        func_8000948C(ENTRY_PACK, 255, 255, 255, hud.alpha);
        if (human->flags & HUMAN_SLOW) {
            if (human->slowTime < 20.0f) {
                func_800093DC(ENTRY_SLOW, 245, 36);
                func_8000948C(ENTRY_SLOW, 255, 255, 255, (1.0f - D_800E2248) * (human->slowTime * 200.0f / 20.0f));
            } else {
                func_800093DC(ENTRY_SLOW, 245, 36);
                func_8000948C(ENTRY_SLOW, 255, 255, 255, 128);
            }
        } else {
            HIDE(ENTRY_SLOW);
        }
        meter.percent = human->fuel * 100.0f / D_800E223C;
        readout.fuelPercent = meter.percent;
        func_800BFFF0(text, "~f3~o%d%%", readout.fuelPercent);
        func_80009528(ENTRY_FUEL_TEXT, text);
        func_800093DC(ENTRY_FUEL_TEXT, 243, 15);
        if (meter.percent > 75) {
            func_8000948C(ENTRY_FUEL_TEXT, 0, 255, 0, 128.0f * D_800E2250);
        } else if (meter.percent > 33) {
            func_8000948C(ENTRY_FUEL_TEXT, (75.0f - meter.percent) * 255.0f / 42.0f, 255, 0, 128);
        } else if (meter.percent > 5) {
            func_8000948C(ENTRY_FUEL_TEXT, 255, 255.0f * meter.percent / 33.0f, 0, 128);
        } else {
            func_8000948C(ENTRY_FUEL_TEXT, 255, 255.0f * meter.percent / 33.0f, 0,
                          (RANDOM() * 0.5 + 0.5) * (1.0f - D_800E2248) * 200.0);
        }
        hud.x = 220;
        state.frame = (int)(D_800E2248 * 6.0f) % 3;
        HIDE(ENTRY_JET);
        HIDE(ENTRY_JET + 1);
        HIDE(ENTRY_JET + 2);
        HIDE(ENTRY_JET + 3);
        HIDE(ENTRY_JET + 4);
        HIDE(ENTRY_JET + 5);
        if (human->flags & HUMAN_FLIES) {
            if (human->flags & HUMAN_UNDER_WATER) {
                meter.bright = RANDOM() * 0.5 + 0.5;
                func_800093DC(state.frame + ENTRY_JET, hud.x, 48);
                func_8000948C(state.frame + ENTRY_JET, 16.0f * meter.bright, 255.0f * meter.bright, 255.0f * meter.bright, 255);
            } else {
                if (human->flags & HUMAN_THRUST) {
                    hud.x = 215;
                    state.icon = state.frame + ENTRY_JET + 3;
                } else {
                    state.icon = state.frame + ENTRY_JET;
                }
                meter.bright = RANDOM() * 0.5 + 0.5;
                func_800093DC(state.icon, hud.x, 48);
                func_8000948C(state.icon, 255.0f * meter.bright, 255.0f * meter.bright, 255.0f * meter.bright, 255);
            }
        }
    } else {
        HIDE(ENTRY_PACK);
        HIDE(ENTRY_SLOW);
        HIDE(ENTRY_FUEL_TEXT);
        HIDE(ENTRY_JET);
        HIDE(ENTRY_JET + 1);
        HIDE(ENTRY_JET + 2);
        HIDE(ENTRY_JET + 3);
        HIDE(ENTRY_JET + 4);
        HIDE(ENTRY_JET + 5);
    }
    func_80007A6C(32, 33);
    if (D_800E2294 >= 15.0f) {
        func_800093DC(ENTRY_WARNING, 28, 172);
        readout.airSeconds = 45.0f - D_800E2294 + 0.5;
        if (readout.airSeconds < 0) {
            readout.airSeconds = 0;
        }
        func_800BFFF0(text, "%s %d", D_800D43FC, readout.airSeconds);
        func_80009528(ENTRY_WARNING, text);
        hud.alpha = BLINK();
        readout.warningAlpha = hud.alpha % 256;
        func_8000948C(ENTRY_WARNING, 0, 0, 255, readout.warningAlpha);
    } else {
        HIDE(ENTRY_WARNING);
    }
    if (D_800E2298 > 0.0) {
        D_800E2298 -= D_80190068;
        func_800093DC(ENTRY_WARNING, 160, 40);
        func_800BFFF0(text, D_800D45A0);
        func_80009528(ENTRY_WARNING, text);
        hud.alpha = BLINK();
        readout.warningAlpha = hud.alpha % 256;
        func_8000948C(ENTRY_WARNING, 255, 128, 0, readout.warningAlpha);
    }
    if (D_800E2264 > 0.0) {
        func_800093DC(ENTRY_MESSAGE, 284, 172);
        func_8000948C(ENTRY_MESSAGE, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                      D_800E2264 * 255.0f * 0.5f);
        D_800E2264 -= D_80190068;
    } else {
        HIDE(ENTRY_MESSAGE);
        D_800E2264 = 0.0f;
    }
    if (D_800E226C > 0.0) {
        func_800093DC(ENTRY_MESSAGE_2, 284, 155);
        func_8000948C(ENTRY_MESSAGE_2, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                      D_800E226C * 255.0f * 0.5f);
        D_800E226C -= D_80190068;
    } else {
        HIDE(ENTRY_MESSAGE_2);
        D_800E226C = 0.0f;
    }
    if (D_800E2270 > 0.0) {
        func_800093DC(ENTRY_MESSAGE_3, 284, 138);
        func_8000948C(ENTRY_MESSAGE_3, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                      D_800E2270 * 255.0f * 0.5f);
        D_800E2270 -= D_80190068;
    } else {
        HIDE(ENTRY_MESSAGE_3);
        D_800E2270 = 0.0f;
    }
    if (D_800E2268 > 0.0) {
        func_800093DC(ENTRY_HINT, 160, 40);
        func_8000948C(ENTRY_HINT, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                      D_800E2268 * 255.0f * 0.5f);
        D_800E2268 -= D_80190068;
    } else {
        HIDE(ENTRY_HINT);
        D_800E2268 = 0.0f;
    }
    if (D_800E2258 > 0.0 && !(D_800E2320 > 0.0)) {
        meter.percent = D_800E2258 / 0.5;
        if (meter.percent >= 1.0) {
            func_80073C9C(human, ((D_80113100.difficulty - 1) * 22.5f + 5.0f) * D_80190068, 0, 0);
            meter.percent = 1.0f;
        }
        func_800072C0(116, 4, 0.625f, 32700.0f * meter.percent, 1);
        D_800E2258 -= D_80190068;
        hud.i = D_800E2258 / 0.5 * 200.0;
        CLAMP_BYTE(hud.i)
        func_800093DC(FADE_COLOR, 255, 255);
        flash.strength = hud.i;
        func_800093DC(FADE_STRENGTH, 255, flash.strength);
    } else {
        D_800E2258 = 0.0f;
    }
    if (D_8018F3A4 > 0.0) {
        D_8018F3A4 -= D_80190068;
    }
    if (D_800E2260 < 1.0) {
        D_800E2260 += 4.0 * D_80190068;
        if (D_800E2260 > 1.0) {
            D_800E2260 = 1.0f;
        }
    }
    if (D_800E2254 > -0.5 && !(D_800E2320 > 0.0)) {
        side = -side;
        D_800E2254 -= D_80190068;
        meter.percent = D_800E2254 / 0.5;
        hud.i = meter.percent * 200.0;
        CLAMP_BYTE(hud.i)
        func_800093DC(FADE_COLOR, D_8018F3C8, D_8018F3CA);
        flash.strength = hud.i;
        func_800093DC(FADE_STRENGTH, D_8018F3CC, flash.strength);
        if (D_800D1388) {
            flash.shake = (D_800E2254 + 0.5) / 0.5;
            if (flash.shake >= 0.0f) {
                flash.shake = flash.shake * flash.shake;
                flash.fieldOfView = flash.shake * 0.1 * side + 77.0;
                func_800BAFFC(flash.fieldOfView, -1.0f, -1.0f, -1.0f);
            }
        }
    }
    if (D_8018F4C0 > 0.0f) {
        switch (D_8018F4C4) {
        case 0x41545354: /* 'ATST' */
            func_800BFFF0(text, D_800D4404);
            break;
        case 0x49473838: /* 'IG88' */
            func_800BFFF0(text, D_800D4560);
            break;
        case 0x626F6261: /* 'boba' */
            func_800BFFF0(text, D_800D4470);
            break;
        case 0x736C6176: /* 'slav' */
            func_800BFFF0(text, D_800D46C8);
            break;
        case 0x6C6F6164: /* 'load' */
            func_800BFFF0(text, D_800D45C8);
            break;
        case 0x676C6164: /* 'glad' */
            func_800BFFF0(text, D_800D452C);
            break;
        case 0x4453504B: /* 'DSPK' */
            func_800BFFF0(text, D_800D4734);
            break;
        case 0x44455945: /* 'DEYE' */
            func_800BFFF0(text, D_800D44C0);
            break;
        }
        func_80009528(ENTRY_BOSS_NAME, text);
        hud.i = D_8018F4BC * 100.0f;
        if (hud.i <= 0) {
            hud.i = D_8018F4BC > 0.0 ? 1 : 0;
        }
        func_800BFFF0(text, "~f3~o~c%d%%", hud.i);
        func_80009528(ENTRY_BOSS_HEALTH, text);
        func_8000948C(ENTRY_BOSS_NAME, 255, 255, 0, D_8018F4C0 * 255.0f / 2);
        func_8000948C(ENTRY_BOSS_HEALTH, 255, 255, 0, D_8018F4C0 * 255.0f / 2);
        func_800093DC(ENTRY_BOSS_NAME, 160, 190);
        func_800093DC(ENTRY_BOSS_HEALTH, 160, 200);
        D_8018F4C0 -= D_80190068;
    } else {
        func_800093DC(ENTRY_BOSS_NAME, -1000, -1000);
        func_800093DC(ENTRY_BOSS_HEALTH, -1000, -1000);
    }
    if (D_800DE134 > 0.0 || (D_800E2320 > 0.0 && D_800D1388 == CAMERA_FREE) || (human->flags & HUMAN_FELL)
        || D_800D1388 == 0 || D_800D5B34 != 0 || D_800DF6E8 > 0.0) {
        for (hud.i = 0; hud.i < ENTRIES; hud.i++) {
            HIDE(hud.i);
        }
    }
}

/* Shows a message. Older ones move up. */
void func_8006D960(const char *text)
{
    if (!(D_800E2264 <= 0.0f)) {
        if (D_800E226C <= 0.0f) {
            D_800E226C = D_800E2264;
            func_80009528(ENTRY_MESSAGE_2, func_80009594(ENTRY_MESSAGE));
        } else {
            D_800E226C = D_800E2264;
            D_800E2270 = D_800E226C;
            func_80009528(ENTRY_MESSAGE_3, func_80009594(ENTRY_MESSAGE_2));
            func_80009528(ENTRY_MESSAGE_2, func_80009594(ENTRY_MESSAGE));
        }
    }
    D_800E2264 = 2.0f;
    func_80009528(ENTRY_MESSAGE, text);
}

/*
 * Light, fog and the lens of the camera for the player on foot.
 * guess: all names. The locals angle, isWater and depth, and red, green and blue were chosen to fit the stack.
 */

#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]
#define SUBTRACT3(out, a, b) (out)[0] = (a)[0] - (b)[0]; (out)[1] = (a)[1] - (b)[1]; (out)[2] = (a)[2] - (b)[2]

/* Between b (0) and a (1) */
#define MIX(a, b, part) ((a) * (part) + (b) * (1.0 - (part)))
#define MIX3(out, a, b, part) \
    (out)[0] = MIX((a)[0], (b)[0], part); (out)[1] = MIX((a)[1], (b)[1], part); (out)[2] = MIX((a)[2], (b)[2], part)

int func_800B9750(void);

/* Sets fog and light for the place of the player. A new light comes slowly. */
void func_8006DA24(Human *human)
{
    static float time = 0.0f;   /* since the change to the next light began */
    static float wave = 0.0f;   /* under water */
    /* The angle and the colors are passed by address. Keep the four
       groups separate so calls need not reload the range and depth. */
    LightWave waveAngle;
    LightRange range;
    FogColors colors;
    LightSample sample;
    Vec3 ambient;
    Vec3 diffuse;
    Vec3 direction;
    Vec3 nextAmbient;
    Vec3 nextDiffuse;
    Vec3 nextDirection;
    Vec3 top;
    Vec3 bottom;
    Vec3 eyes;
    int red;
    int green;
    int blue;
    int hasFog = 0;
    int hasAmbient = 0;
    int hasDiffuse = 0;
    Light *light;

    waveAngle.sine = 0.0f; waveAngle.cosine = 1.0f;
    human->flags &= ~HUMAN_UNDER_WATER;
    if (human->area == 0) {
        return;
    }
    light = func_80019038(human->area, ITEM_LIGHT);
    if (light && light != human->nextLight && !(light == human->light && human->nextLight == 0)) {
        if (human->light == 0 || light->time <= 0.0f) {
            human->light = light;
            human->nextLight = 0;
        } else {
            if (human->nextLight) {
                human->light = human->nextLight;
            }
            human->nextLight = light;
            time = 0.0f;
        }
    }
    if (human->light == 0) {
        return;
    }
    if (human->light->flags & LIGHT_FOG) {
        hasFog = 1;
    }
    if (human->light->flags & LIGHT_AMBIENT) {
        hasAmbient = 1;
    }
    if (human->light->flags & LIGHT_DIFFUSE) {
        hasDiffuse = 1;
    }
    if (human->light->flags & LIGHT_SWITCH) {
        D_80113100.unkCF8 |= 1;
    } else {
        D_80113100.unkCF8 &= ~1;
    }
    COPY3(eyes, human->look[3]);
    range.height = eyes[2];
    if (range.height > human->light->top) {
        range.part = 1.0f;
    } else if (range.height < human->light->bottom) {
        range.part = 0.0f;
    } else {
        range.part = (range.height - human->light->bottom) / (human->light->top - human->light->bottom);
    }
    sample.depth = human->light->top - human->light->bottom;
    sample.isWater = sample.depth < 6.0;
    if (sample.isWater && range.part < 0.5) {
        human->flags |= HUMAN_FLIES;
        human->flags |= HUMAN_UNDER_WATER;
    }
    if (human->flags & HUMAN_UNDER_WATER) {
        wave += 0.3 * D_80190068 * (0.5 + (0.75 - 0.5) * RANDOM());
        if (wave > 1.0) {
            wave -= 1.0;
        }
        sample.angle = wave * 360.0f;
        sinCosDegrees(sample.angle, &waveAngle.sine, &waveAngle.cosine);
    } else {
        waveAngle.sine = 0.0f;
        waveAngle.cosine = 1.0f;
    }
    MIX3(colors.fog, human->light->fogTop, human->light->fogBottom, range.part);
    range.far = MIX(human->light->farTop, human->light->farBottom, range.part);
    range.near = MIX(human->light->nearTop, human->light->nearBottom, range.part);
    vec3Copy(colors.back, colors.fog);
    MIX3(ambient, human->light->ambientTop, human->light->ambientBottom, range.part);
    MIX3(diffuse, human->light->diffuseTop, human->light->diffuseBottom, range.part);
    if (human->light->flags & LIGHT_TOP_LAMP) {
        SUBTRACT3(top, human->light->directionTop, eyes);
    } else {
        COPY3(top, human->light->directionTop);
    }
    if (human->light->flags & LIGHT_BOTTOM_LAMP) {
        SUBTRACT3(bottom, human->light->directionBottom, eyes);
    } else {
        COPY3(bottom, human->light->directionBottom);
    }
    MIX3(direction, top, bottom, range.part);
    if (human->nextLight) {
        if (human->nextLight->flags & LIGHT_FOG) {
            hasFog = 1;
        }
        if (human->nextLight->flags & LIGHT_AMBIENT) {
            hasAmbient = 1;
        }
        if (human->nextLight->flags & LIGHT_DIFFUSE) {
            hasDiffuse = 1;
        }
        time += D_80190068;
        range.blend = time / human->nextLight->time;
        if (range.blend > 1.0) {
            range.blend = 1.0f;
        }
        if (range.height > human->nextLight->top) {
            range.part = 1.0f;
        } else if (range.height < human->nextLight->bottom) {
            range.part = 0.0f;
        } else {
            range.part = (range.height - human->nextLight->bottom) / (human->nextLight->top - human->nextLight->bottom);
        }
        MIX3(colors.nextFog, human->nextLight->fogTop, human->nextLight->fogBottom, range.part);
        range.nextFar = MIX(human->nextLight->farTop, human->nextLight->farBottom, range.part);
        range.nextNear = MIX(human->nextLight->nearTop, human->nextLight->nearBottom, range.part);
        MIX3(colors.fog, colors.nextFog, colors.fog, range.blend);
        range.far = MIX(range.nextFar, range.far, range.blend);
        range.near = MIX(range.nextNear, range.near, range.blend);
        vec3Copy(colors.back, colors.fog);
        MIX3(nextAmbient, human->nextLight->ambientTop, human->nextLight->ambientBottom, range.part);
        MIX3(nextDiffuse, human->nextLight->diffuseTop, human->nextLight->diffuseBottom, range.part);
        if (human->nextLight->flags & LIGHT_TOP_LAMP) {
            SUBTRACT3(top, human->nextLight->directionTop, eyes);
        } else {
            COPY3(top, human->nextLight->directionTop);
        }
        if (human->nextLight->flags & LIGHT_BOTTOM_LAMP) {
            SUBTRACT3(bottom, human->nextLight->directionBottom, eyes);
        } else {
            COPY3(bottom, human->nextLight->directionBottom);
        }
        MIX3(nextDirection, top, bottom, range.part);
        MIX3(ambient, nextAmbient, ambient, range.blend);
        MIX3(diffuse, nextDiffuse, diffuse, range.blend);
        MIX3(direction, nextDirection, direction, range.blend);
        if (time >= human->nextLight->time) {
            human->light = human->nextLight;
            human->nextLight = 0;
        }
    }
    if (hasFog) {
        if (range.near >= 1000.0f) {
            func_800BBBA8(-1, -1, 0, 0, 0);
        } else {
            D_800E231C = range.far;
            func_800BAFFC(-1.0f, -1.0f, -1.0f, range.far);
            func_800BBBA8(range.near, 1000, colors.fog[0], colors.fog[1], colors.fog[2]);
        }
        if (colors.back[0] < 0.0f) {
            D_80113100.unkCF8 &= ~2;
        } else {
            red = colors.back[0];
            green = colors.back[1];
            blue = colors.back[2];
            func_800BBD20(red, green, blue);
            D_80113100.unkCF8 |= 2;
        }
    }
    if (hasAmbient == 0) {
        ambient[0] = ambient[1] = ambient[2] = 128.0f;
    }
    if (hasDiffuse == 0) {
        diffuse[0] = diffuse[1] = diffuse[2] = 0.0f;
        direction[0] = direction[1] = direction[2] = 30.0f;
    }
    if (hasAmbient || hasDiffuse) {
        func_800BBBE4(1, ambient, diffuse, direction);
    }
}

/* Chooses the lens, then shows the display and sets the light. */
void func_8006ECC4(Human *human)
{
    if (D_800D1388 == 0) {
        func_800BAFFC(120.0f, 0.47f, -1.0f, -1.0f);
    } else {
        func_800BAFFC(77.0f, 1.33f, -1.0f, -1.0f);
    }
    func_8006AD14(human, func_80011970(human->model, 0) != 0);
    func_8006DA24(human);
}

/*
 * The player on foot: choice of the weapon and where the player looks and aims.
 * guess: all names.
 */

#define AIMING (CONTROLS.aim & D_80114668->mask)
#define RAW_STICK_X ((float)D_80114668->stickX)
#define RAW_STICK_Y ((float)D_80114668->stickY)

/*
 * Zeros are written as 0 in these macros and in func_8006F008. With 0.0f IDO drops the multiplication by zero there and
 * keeps some of the constants in registers, which the original does not do.
 */
#define MAGNITUDE(x) ((x) < 0 ? -(x) : (x))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define ACCUMULATE3(out, v) (out)[0] += (v)[0]; (out)[1] += (v)[1]; (out)[2] += (v)[2]
#define SCALE3(out, v, scale) \
    (out)[0] = (v)[0] * (scale); (out)[1] = (v)[1] * (scale); (out)[2] = (v)[2] * (scale)
#define HALVE3(out) (out)[0] *= 0.5; (out)[1] *= 0.5; (out)[2] *= 0.5

/* Brings an angle into the range from -180 to 180 degrees. */
#define WRAP(angle) \
    while ((angle) > 180.0f) { \
        (angle) -= 360.0f; \
    } \
    while ((angle) < -180.0f) { \
        (angle) += 360.0f; \
    }

/* Goes halfway to the new angles, but not faster than the step. Uses the locals i and angle. */
#define FOLLOW(angles, old, step) \
    for (i = 0; i < 2; i++) { \
        angle = (angles)[i]; \
        if (angle < (old)[i] - (step)) { \
            (angles)[i] = (old)[i] - (step); \
        } \
        angle = (angles)[i]; \
        if (angle > (old)[i] + (step)) { \
            (angles)[i] = (old)[i] + (step); \
        } \
    } \
    ACCUMULATE3(angles, old); \
    HALVE3(angles);

#define ABOVE_DEAD_ZONE(x) ((x) > 0.3 || -(x) > 0.3)
#define IS_SMALL(x, limit) ((x) < (limit) && -(x) < (limit))

#define ACTION_STAND 0
#define ACTION_CROUCH 19
#define ACTION_AIM 27

#define CAMERA_BEHIND 7

#define NAME_BOSS 0x426F7373    /* 'Boss' */
#define NAME_GUN 0x47756E21     /* 'Gun!' */

float D_800E28B8 = 0.0f;        /* the stick, first smoothed and then with a dead zone */
float D_800E28BC = 0.0f;
float D_800E28C0 = 0.0f;
float D_800E28C4 = 0.0f;
float D_800E28C8 = 0.0f;        /* added to the direction of the gun */
float D_800E28CC = 0.0f;
/* guess: a seventh float like the six at 0x800E28B8. A zero integer gives the same layout. */
float D_800E28D0 = 0.0f;

Vec4 *func_8005BA8C(const Vec3 origin, const Vec3 direction, int ignored, float *height, int flags, float minDot,
                    float maxDist, Area *area, Actor **outActor);

/* Chooses the next or the previous weapon that has ammunition. The order on the display is 0, 2, 1, 3, 5, 4. */
void func_8006ED60(Human *human, short direction)
{
    int weapon;
    int found;
    int flag;

    weapon = human->weapon;
    found = 0;
    do {
        if (direction == 1) {
            if (weapon == 0) {
                weapon = 2;
            } else if (weapon == 2) {
                weapon = 1;
            } else if (weapon == 1) {
                weapon = 3;
            } else if (weapon == 3) {
                weapon = 5;
            } else if (weapon == 5) {
                weapon = 4;
            } else {
                weapon = 0;
            }
        } else {
            if (weapon == 2) {
                weapon = 0;
            } else if (weapon == 1) {
                weapon = 2;
            } else if (weapon == 3) {
                weapon = 1;
            } else if (weapon == 5) {
                weapon = 3;
            } else if (weapon == 4) {
                weapon = 5;
            } else {
                weapon = 4;
            }
        }
        if (weapon >= AMMO_KINDS) {
            weapon = 0;
        }
        if (weapon < 0) {
            weapon = AMMO_KINDS - 1;
        }
        flag = D_800E27B8[weapon].flag;
        if (human->ammo[weapon] > 0 && (flag == -1 || (human->flags & flag))) {
            found = 1;
        }
    } while (found == 0);
    func_800093DC(D_800E27B8[human->weapon].picture, -1000, 0);
    if (weapon != human->weapon) {
        human->weapon = weapon;
        func_800072C0(21, 4, 0.375f, 30000, 0);
    }
    func_800093DC(D_800E27B8[human->weapon].picture, 215, 185);
}

/* Takes a weapon and shows it. */
void func_8006EF58(Human *human, short weapon)
{
    func_800093DC(D_800E27B8[human->weapon].picture, -1000, 0);
    if (weapon != human->weapon) {
        human->weapon = weapon;
        func_800072C0(21, 4, 0.375f, 30000, 0);
    }
    if (D_800D5B34 == 0) {
        func_800093DC(D_800E27B8[human->weapon].picture, 215, 185);
    }
}

/*
 * One frame of looking and aiming. The stick turns the head up to 30 and 75 degrees. The weapon goes to the same
 * angles, or to a target in front of the player. Both follow halfway and with a limited speed.
 */
void func_8006F008(Human *human, int unused)
{
    float turnX;
    float turnY;
    float average;
    float signX;
    float signY;
    float distance;
    Vec4 *bodyMat;
    int i;
    int skip;
    float angle;
    float step;
    Mat4 m;
    /* guess: the stick and camera settings are local to the two player updates. */
    StickTravel outside;
    const double maxYaw = 30.0;
    const double maxPitch = 75.0;
    const double deadZoneHigh = 0.05;
    const double deadZoneLow = -0.05;
    const double pitchScale = 10.0;
    const double yawScale = 20.0;
    float height;
    Vec4 *viewMat;
    Vec3 look;
    Vec3 aim;
    Vec3 point;
    Vec3 way;
    Vec3 place;
    Vec3 offset;
    DistMessage message;
    DollyLimits dolly;
    Actor *hitActor;
    Area *hitArea;
    int isGun;
    Vec4 *found;
    Actor *target;

    average = 0;
    for (i = 0; i < 20; i++) {
        average += D_800E22C4[i];
    }
    average = average / 20.0f;
    if (DOT3(human->velocity, human->velocity) < 256.0) {
        average = 0;
    }
    if (D_800E2320 > 0.0 || CONTROLS.look == 0) {
        D_800E28C0 = 0;
        D_800E28C4 = 0;
        D_800E28B8 = D_800E28C0;
        D_800E28BC = D_800E28C4;
    }
    if (D_800E28C0 == 0.0 && D_800E28C4 == 0.0) {
        D_800E28BC = average * 0.05;
        if (D_800E28BC > 0.5) {
            D_800E28BC = 0.5f;
        }
        if (D_800E28BC < -0.5) {
            D_800E28BC = -0.5f;
        }
    }
    if (AIMING || (human->flags & HUMAN_FLIES)) {
        if (ABOVE_DEAD_ZONE(D_800E28C8)) {
            D_800E28C8 = D_800E28C8 * 0.5;
        }
        if (ABOVE_DEAD_ZONE(D_800E28CC)) {
            D_800E28CC = D_800E28CC * 0.5;
        }
    }
    if (AIMING && !(D_800E2320 > 0.0)) {
        if (ABOVE_DEAD_ZONE(D_800E28C8)) {
            D_800E28C8 = D_800E28C8 * 0.5;
        }
        if (ABOVE_DEAD_ZONE(D_800E28CC)) {
            D_800E28CC = D_800E28CC * 0.5;
        }
        D_800E28B8 = -(RAW_STICK_X / 100.0);
        D_800E28BC = -(RAW_STICK_Y / 100.0);
        D_800E28B8 = func_800BADD8(D_800E28B8, 2, 1.8f, 1.8f);
        D_800E28BC = func_800BADD8(D_800E28BC, 2, 1.3f, 1.3f);
        D_800E28C0 = D_800E28B8;
        D_800E28C4 = D_800E28BC;
        if (IS_SMALL(D_800E28C0, 0.1)) {
            D_800E28C0 = 0;
        }
        if (IS_SMALL(D_800E28C4, 0.1)) {
            D_800E28C4 = 0;
        }
    }
    turnX = D_800E28B8;
    turnY = D_800E28BC;
    if (D_800E2320 > 0.0) {
        if (turnX > 0) {
            turnX += 0.2 * D_80190068;
        } else if (turnX < 0) {
            turnX -= 0.2 * D_80190068;
        } else {
            turnX += (RANDOM() - 0.5) * D_80190068;
        }
        if (turnX < -1.0) {
            turnX = -1.0f;
        }
        if (turnX > 1.0) {
            turnX = 1.0f;
        }
        turnY = (D_800E28BC + -0.8) / 2;
        D_800E28B8 = turnX;
        D_800E28BC = turnY;
    }
    signX = turnX < 0 ? -1.0 : 1.0;
    found = 0;
    signY = turnY < 0 ? -1.0 : 1.0;
    if (turnX < deadZoneHigh && turnX > deadZoneLow) {
        turnX = 0;
    } else {
        outside.x = turnX - signX * deadZoneHigh;
        turnX = outside.x / 0.95;
    }
    if (turnY < deadZoneHigh && turnY > deadZoneLow) {
        turnY = 0;
    } else {
        outside.y = turnY - signY * deadZoneHigh;
        turnY = outside.y / 0.95;
    }
    look[0] = turnX * maxYaw;
    look[1] = turnY * maxPitch;
    look[2] = 0;
    if (IS_SMALL(look[0], 1.0)) {
        look[0] = 0;
    }
    if (IS_SMALL(look[1], 1.0)) {
        look[1] = 0;
    }
    COPY3(aim, look);
    if ((AIMING == 0 || CONTROLS.look == 0) && !(D_800E2320 > 0.0)) {
        found = func_8005BA8C(human->look[3], human->look[1], 'Humn', &height, 1, 0.906f, 150.0f, human->area,
                              &target);
    }
    skip = 0;
    if (found == 0) {
        skip = 1;
    } else if (target == 0) {
        skip = 1;
    } else if (target->kind == NAME_BOSS) {
        skip = 1;
    }
    if (skip == 0) {
        COPY3(point, found[3]);
        point[2] += height;
        if (human->muzzle == 0) {
            offset[0] = 0.5f;
            offset[1] = 2.0f;
            offset[2] = -1.0999999f;
        } else {
            func_800113E8(human->muzzle, m);
            COPY3(offset, m[3]);
            offset[2] += human->matrix[3][2];
            offset[2] -= human->aim[3][2];
            offset[2] += 0.18f;
            offset[0] = -offset[0];
            offset[1] = -offset[1];
        }
        mat4TransformPoint(place, offset, human->aim);
        isGun = target->kind == NAME_GUN ? 1 : 0;
        SUBTRACT3(way, point, place);
        if (func_800BBB5C(DOT3(way, way), 0.9f)) {
            distance = func_80065DF0(point, human->look[3], human->area, &hitActor, &hitArea, 0, isGun);
            if (distance <= 0.0 || (hitActor == target && isGun)) {
                vec3Normalize(way);
                aim[0] = atan2Degrees(-way[0], way[1]);
                aim[1] = asinDegrees(way[2]);
                aim[0] -= human->pose.angles[0];
                D_800E2324 = 0.0f;
                D_800E2328 = 0;
                D_800E232C = 0;
            }
        }
    }
    aim[0] += D_800E28C8;
    aim[1] += D_800E28CC;
    if (D_800E2328 > 20.0) {
        if (D_800E232C == 0) {
            D_800E232C = func_800B9750();
        }
        if (D_800E232C & 1) {
            look[0] += (D_800E2328 - 20.0) * 20.0;
        } else {
            look[0] -= (D_800E2328 - 20.0) * 20.0;
        }
        if (D_800E232C & 2) {
            look[1] += (D_800E2328 - 20.0) * 2.0;
            if (look[1] > 5.0f) {
                look[1] = 5.0f;
            }
            /* guess: the jump at 0x8006FC84 exits the idle adjustment here. */
            goto idleDone;
        }
        look[1] -= (D_800E2328 - 20.0) * 2.0;
        if (look[1] < -18.0f) {
            look[1] = -18.0f;
        }
    idleDone:
        ;
    }

    /* guess: the two matrix pointers are set before smoothing the look angles. */
    viewMat = human->look;
    bodyMat = human->matrix;
    WRAP(look[0]);
    if (look[0] > 90.0f && human->lookAngles[0] < -90.0f) {
        look[0] -= 360.0f;
    } else if (look[0] < -90.0f && human->lookAngles[0] > 90.0f) {
        look[0] += 360.0f;
    }
    step = (MAX(MAGNITUDE(human->lookAngles[0]) + MAGNITUDE(human->lookAngles[1]), MAGNITUDE(look[0]) + MAGNITUDE(look[1])) + 10.0)
        * (D_80190068 * 4.0);
    FOLLOW(look, human->lookAngles, step);
    WRAP(look[0]);
    COPY3(human->lookAngles, look);
    mat4Copy(viewMat, bodyMat);
    if (!(look[0] == 0.0 && look[1] == 0.0)) {
        func_80010AF8(m, look[0], look[1], look[2]);
        mat4PreMultiply(viewMat, m);
    }
    human->look[3][2] += 5.5;
    if (D_800E27A8.action->id == ACTION_CROUCH) {
        if (human->crouchTime < 0.2) {
            human->crouchTime += D_80190068;
        }
        if (human->crouchTime > 0.2) {
            human->crouchTime = 0.2f;
        }
    } else {
        if (human->crouchTime > 0.0) {
            human->crouchTime -= D_80190068;
        }
        if (human->crouchTime < 0.0) {
            human->crouchTime = 0;
        }
    }
    if (human->crouchTime > 0.0) {
        human->look[3][2] -= human->crouchTime / 0.2 * 2.0;
    }
    WRAP(aim[0]);
    if (aim[0] > 90.0f && human->aimAngles[0] < -90.0f) {
        aim[0] -= 360.0f;
    } else if (aim[0] < -90.0f && human->aimAngles[0] > 90.0f) {
        aim[0] += 360.0f;
    }
    FOLLOW(aim, human->aimAngles, step);
    WRAP(aim[0]);
    COPY3(human->aimAngles, aim);
    if (MAGNITUDE(aim[0]) > 10.0 || MAGNITUDE(aim[1]) > 10.0) {
        if (D_800E27A8.action->id == ACTION_STAND) {
            func_80069694(human, 1.0f, 2.0f, 1.0f, 0);
            func_80018B78(ACTION_AIM, ACTION_AGAIN, &D_800E27A8, &human->motion);
        }
    } else if (!AIMING) {
        if (D_800E27A8.action->id == ACTION_AIM) {
            func_80018B78(ACTION_UNK4, ACTION_AGAIN, &D_800E27A8, &human->motion);
        }
    }
    if (D_800E2320 > 0.0 || D_800E2328 > 20.0) {
        SCALE3(human->headAngles, aim, 0);
        SCALE3(human->bodyAngles, aim, 0);
    } else {
        SCALE3(human->headAngles, aim, 2.0);
        SCALE3(human->bodyAngles, aim, 0.99);
    }
    mat4Copy(human->aim, bodyMat);
    if (!(aim[0] == 0.0 && aim[1] == 0.0)) {
        if (D_8018F4B8 == VIEW_1 || D_8018F4B8 == VIEW_FREE || D_8018F4B8 == VIEW_NEAR) {
            if (aim[0] > 30.0f) {
                aim[0] = 30.0f;
            }
            if (aim[0] < -30.0f) {
                aim[0] = -30.0f;
            }
            if (aim[1] > 75.0f) {
                aim[1] = 75.0f;
            }
            if (aim[1] < -75.0f) {
                aim[1] = -75.0f;
            }
        }
        func_80010AF8(m, aim[0], aim[1], aim[2]);
        mat4PreMultiply(human->aim, m);
    }
    human->aim[3][2] += 5.5;
    human->top = human->look[3][2] - human->matrix[3][2] + 0.5;
    dolly.pitch = MAGNITUDE(human->headAngles[1]);
    dolly.pitch = 5.0 - dolly.pitch / pitchScale;
    if (dolly.pitch < 1.0) {
        dolly.pitch = 1.0f;
    }
    dolly.yaw = MAGNITUDE(human->headAngles[0]);
    dolly.yaw = 5.0 - dolly.yaw / yawScale;
    if (dolly.yaw < 2.0) {
        dolly.yaw = 2.0f;
    }
    dolly.pitch = MIN(dolly.pitch, dolly.yaw);
    dolly.pitch *= 1;
    message.kind = 'dist';
    message.value[0] = dolly.pitch;
    message.value[1] = dolly.pitch;
    func_80026744(func_800265F0('Doly', 0), &message);
}

/* One frame of the camera that follows the player */
void func_80070934(Human *human)
{
    if (human->area && (human->area->flags & AREA_FIXED_CAMERA)) {
        func_8006AA8C(human);
        func_8000AB00(0);
        D_8018F4B8 = VIEW_FREE;
        func_80009998(CAMERA_FREE);
    }
    /* guess: a switch on the view in use, as in func_80070A40, and its guard. See docs/facts.md. */
    if (D_8018F4B8 != D_800E236C) {
        switch (D_8018F4B8) {
        case VIEW_1:
            if (D_800E236C != VIEW_NEAR || !func_80069F1C(human)) {
                break;
            }
            func_8006AB64(human, VIEW_NEAR, 0.3f);
            break;
        }
    }
    func_8007CBD0((Actor *)human);
    if (D_8018F4B8 == VIEW_FREE) {
        func_8006A494(human, 0);
    }
    if (D_8018F4B8 == VIEW_NEAR && !func_80069F1C(human)) {
        func_8000987C(CAMERA_BEHIND, 0.3f);
        D_8018F4B8 = VIEW_1;
    }
}

/*
 * The player on foot, once per frame: start of a level, death, buttons, demo and idle movements.
 * guess: all names.
 */

/* D_800DDE20 */
#define GAME_BEGIN 0
#define GAME_RUNS 1
#define GAME_CONTINUES 2
#define GAME_WON 3
#define GAME_LOST 4
#define GAME_UNK7 7

/* Bits of D_800E28D4: the button was down in the last frame */
#define HELD_FIRE 0x1
#define HELD_JET 0x2
#define HELD_WEAPON 0x4
#define HELD_CROUCH 0x8
#define HELD_USE 0x10
#define HELD_VIEW 0x20
#define HELD_CAMERA 0x40

/* Lines of D_800E2394, the player's table of actions */
#define ACTION_IDLE_3 3
#define ACTION_IDLE_20 20
#define ACTION_IDLE_24 24

#define LEVEL_4 4
#define LEVEL_10 10
#define LEVEL_14 14
#define LEVEL_20 20
#define LEVEL_25 25
#define LEVEL_26 26

#define PICTURES 60
#define PICTURE_SHADE (-0x65)
#define PICTURE_SHADE_2 (-0x66)

#define KIND_TROOPERS 'Trop'
#define KIND_BOSS 'Boss'
#define KIND_DOLLY 'Doly'

typedef struct SentMessage {
    int kind;
    Human *player;             /* 0x04 */
    int unk8[7];                /* guess: as long as the longest message */
} SentMessage;

#define HELD(button) (CONTROLS.button & D_80114668->mask)
#define STICK_X ((float)D_80114668->stickX / 100.0)
#define STICK_Y ((float)D_80114668->stickY / 100.0)
#define IS_LARGE(x, limit) ((x) > (limit) || -(x) > (limit))
#define RANDOM_RANGE(low, high) (RANDOM() * ((high) - (low)) + (low))

/*
 * A radius below 0 cannot be hit. guess: macros with a loop, because the code needs a block that ends behind the
 * second one. A block behind any other if, for or switch up to the death code does not match. 800A88D0 matches with
 * the same two loops.
 */
#define DISABLE_HITS(player) \
    do { \
        if ((player) && (player)->radius > 0.0f) { \
            (player)->radius = -(player)->radius; \
        } \
    } while (0)
#define ENABLE_HITS(player) \
    do { \
        if ((player) && (player)->radius < 0.0f) { \
            (player)->radius = -(player)->radius; \
        } \
    } while (0)

/*
 * One action for each press of a button. Uses the local of the same name, which the demo sets.
 * guess: a macro with a loop, because the code needs two more blocks in the statements for the buttons. Many places
 * match, so the choice is open. These two statements are alike, the one for the jet acts before it sets its bit.
 * 800A88D0 does not match with loops around its own two.
 */
#define ON_PRESS(button, bit, action) \
    do { \
        if ((button || HELD(button)) && D_800DF6E8 <= 0.0) { \
            if (!(D_800E28D4 & (bit))) { \
                D_800E28D4 |= (bit); \
                action; \
            } \
        } else { \
            D_800E28D4 &= ~(bit); \
        } \
    } while (0)

/* The demo presses a button at this time. Uses the local start. */
#define DURING(time, length) (start = (time), D_800E2230 > start && D_800E2230 < start + (length))

/* guess: a macro for the difficulty with the same answer for two of them */
#define SET_KICK(kick) \
    if (D_800D5B30) { \
        kick = 1.0f; \
    } else { \
        kick = D_80113100.difficulty == 1 ? (float)0 : D_80113100.difficulty == 3 ? 4 : 4; \
    } \
    D_800E28C8 = RANDOM_SIGNED() * kick; \
    D_800E28CC = RANDOM_SIGNED() * kick

#define SHADE(part) \
    i = (part) * 255.0; \
    if (i < 5) { \
        i = 0; \
    } \
    if (i >= 0xFB) { \
        i = 0xFF; \
    } \
    func_800093DC(PICTURE_SHADE, 0, 0); \
    func_800093DC(PICTURE_SHADE_2, 0, i); \
    D_800E2254 = -0.5f

/*
 * The screen gets bright again. guess: a macro with a loop, because the code needs a block that ends behind this
 * statement or behind the one that changes the view when D_800DF6E8 runs out. 800A88D0 has the same statement with
 * its own variables and matches with the loop as well.
 */
#define BRIGHTEN_SCREEN() \
    do { \
        if (D_800E225C >= 0.0) { \
            D_800E225C -= D_80190068; \
            if (D_800E225C <= 0.0) { \
                func_800093DC(PICTURE_SHADE, -1000, -1000); \
                func_800093DC(PICTURE_SHADE_2, -1000, -1000); \
            } else if (D_800E2320 < 1.0) { \
                SHADE(D_800E225C); \
            } \
        } \
    } while (0)

#define HINT(string) func_80007870(30, 31, 5.0f, 13, string)

extern int D_800D1388;          /* camera in use */
extern short D_800D1390;
extern int D_800DDE20;          /* GAME_* */
extern int D_800D5B30;
extern short D_8013E4E6;        /* level */

/* guess: names and grouping of player state shared across actions, movement and messages. */
extern short D_8019003A;
extern char D_800D5A94[];
short D_800E28D4 = 0;           /* HELD_* */
extern float D_800E7378;
extern short D_800DE2E4;

void func_800077D0(void);
void func_80007870(int text, int box, float seconds, int sound, const char *string);
void func_800093DC(short index, short x, short y);
void func_80009834(short index, Area **area);
void func_8000AB00(short on);
void func_8000ABB8(int *value);
short func_80011970(const Node *node, int index);
Actor *func_800265F0(int kind, int id);
void func_800267BC(int kind, void *message);
void func_80027674(float scale);
void func_800276B0(int level);
void func_80027D64(void);
void func_8006ECC4(Human *player);

void func_80070A40(Human *player)
{
    /* guess: the view button keeps a repeat timer and a total hold time. */
    static float repeatTime = 0.0f;
    static float holdTime = 0.0f;
    int motionFlags;
    SentMessage message;
    Vec3 position;
    Vec3 base;
    /* guess: the random values of the idle movement have locals of their own, as in 800A88D0. */
    float idleRate;
    float length;
    float pause;
    int onPlatform;
    int use;
    int fire;
    int crouch;
    int jet;
    float kick;
    float chance;               /* guess: declared here, because next to the other three it changes the frame */
    float start;
    int i;                      /* also the strength of the shade */
    Actor *dolly;

    D_800E2230 += D_80190068;
    if (D_800E2320 > 0.0) {
        DISABLE_HITS(player);
    } else {
        ENABLE_HITS(player);
    }
    if (D_800DF6E8 >= 0.0) {
        D_800DF6E8 -= D_80190068;
        if (D_800DF6E8 < 0.0) {
            func_8006AB64(player, D_800E236C, 0.0f);
        }
    }
    if (func_80069910(player)) {
        if (D_800E238C < 4.0) {
            D_800E238C += D_80190068;
        }
    } else if (D_800E238C > 0.0) {
        D_800E238C -= D_80190068;
    }
    if (D_800E2388 == 4.0) {
        D_800E2370 = D_800E2388 + D_800E238C;
    } else {
        D_800E2370 = D_800E2388;
    }
    if (D_800D1388 == 7) {
        D_8018F4B8 = VIEW_1;
    } else if (D_800D1388 == 4) {
        D_8018F4B8 = VIEW_0;
    } else if (D_800D1388 == 9) {
        D_8018F4B8 = VIEW_FREE;
    } else if (D_800D1388 == 6) {
        D_8018F4B8 = VIEW_NEAR;
    } else if (D_800D1388 == 5) {
        D_8018F4B8 = VIEW_2;
    } else if (D_800D1388 == 0) {
        D_8018F4B8 = VIEW_3;
    }
    if (D_8018F4B8 == VIEW_2) {
        func_8000AB00(1);
    } else {
        func_8000AB00(0);
    }

    if (D_800DDE20 == GAME_BEGIN && D_800E2390 == 1) {
        /* The level goes on after a pause between two parts */
        D_800E2390 = 0;
        position[0] = player->matrix[3][0];
        position[1] = player->matrix[3][1];
        position[2] = player->matrix[3][2];
        func_8007C81C(player, position);
        player->area = func_8000C570(player->area, position, base, &onPlatform, 1);
        D_800DDE20 = GAME_CONTINUES;
        D_8018F3A4 = 0.0f;
        D_800D5B48 = SLOT.unk18[1];
        SLOT.unk14[3] = ((signed char)SLOT.unk14[3] & 0xF0) | (D_800D5B48 & 0xF);
        func_80035F74();
        D_800E27A8.action = D_800E2394;
        D_800E27A8.time = 0.0f;
        D_8018F378 = 1.0f;
        D_8018F37C = 1.0f;
        D_8018F380 = 0.0f;
        D_8018F39C = -1.0f;
        D_800E233C = -1.0f;
        D_8018F384 = 1.0f;
        D_8018F388 = 0.0f;
        D_8018F38C = 1.0f;
        D_8018F398 = 2.0f;
        D_8018F374 = 1;
        D_800E2274 = 0;
        D_800E7374 = 0;
        D_800E2334 = 0;
        D_800E2338 = 0;
        D_8018F3A8 = 0.0f;
        func_800077D0();
        D_800E224C = 1.0f;
        D_800DF6E8 = -1.0f;
        D_8018F2DC = 0;
        D_800E2250 = 1.0f;
        D_800E2294 = 0;
        D_800E229C = 0;
        D_800E231C = 1000.0f;
        D_800E2228 = 0;
        player->velocity[2] = player->velocity[1] = player->velocity[0] = 0.0f;
        D_8019003A = 0;
        D_800E2354 = 0;
        D_800E2280 = -1;
        D_800E227C = 0;
        D_800E2254 = -0.5f;
        D_800E2258 = -0.5f;
        D_800E225C = -1.0f;
        D_800E2260 = 1.0f;
        D_800E2264 = 0.0f;
        D_800E2268 = 0.0f;
        D_800E2320 = 0.0f;
        D_800E2324 = 0.0f;
        D_800E2328 = 0.0f;
        D_800E232C = 0;
        if (D_800DE134 > 0.0) {
            D_800E2324 = 100.0f;
            D_800E2328 = 100.0f;
        }
        D_800E2340 = 0.0f;
        D_800E2344 = 0;
        D_800E22A4 = 0;
        D_800E22BC = 0;
        for (i = 0; i < PICTURES; i++) {
            func_800093DC(i, -1000, 0);
        }
        D_800E2384 = 0;
        D_800E2380 = 0;
        D_800E28B8 = 0.0f;
        D_800E28BC = 0.0f;
        D_800E28C0 = 0.0f;
        D_800E28C4 = 0.0f;
        SET_KICK(kick);
        D_800E2280 = -1;
        D_800E2290 = -1.0f;
        message.kind = 'Reco';
        func_800267BC(KIND_TROOPERS, &message);
        D_800DDE20 = GAME_RUNS;
        func_80027674(2.0f);
        func_80027D64();
        if (player->health < 5.0f) {
            player->health = 5.0f;
        }
        D_8018F372 += func_80069A38();
        D_800E2384 = 0;
        D_800E2380 = 0;
        for (i = 0; i != PICTURES; i++) {
            func_800093DC(i, -1000, 0);
        }
    }

    if (D_800DDE20 == GAME_BEGIN) {
        D_800D5B48 = SLOT.unk18[1];
        SLOT.unk14[3] = ((signed char)SLOT.unk14[3] & 0xF0) | (D_800D5B48 & 0xF);
        func_80035F74();
        D_800E27A8.action = D_800E2394;
        D_800E27A8.time = 0.0f;
        D_800E2274 = 0;
        D_800E2238 = 0;
        D_8018F3A4 = 0.0f;
        D_800E2334 = 0;
        D_800E2338 = 0;
        func_800077D0();
        D_800E224C = 1.0f;
        D_800DF6E8 = -1.0f;
        D_8018F2DC = 0;
        D_800E7374 = 0;
        D_800E2250 = 1.0f;
        D_8018F3A8 = 0.0f;
        D_8018F378 = 1.0f;
        D_800E233C = -1.0f;
        D_8018F37C = 1.0f;
        D_8018F380 = 0.0f;
        D_8018F39C = -1.0f;
        D_8018F384 = 1.0f;
        D_8018F388 = 0.0f;
        D_8018F38C = 1.0f;
        D_8018F398 = 2.0f;
        D_8018F374 = 1;
        D_800E2294 = 0;
        D_800E229C = 0;
        D_800E231C = 1000.0f;
        D_800E2228 = 0;
        player->velocity[2] = player->velocity[1] = player->velocity[0] = 0.0f;
        D_8019003A = 0;
        D_800E2354 = 0;
        D_800E22A4 = 0;
        D_800E22BC = 0;
        D_800E2388 = 4.0f;
        D_800E238C = 0.0f;
        func_80036220(D_8013E4E6);
        D_8018F3F0 = 0;
        D_800E2280 = -1;
        D_800E2254 = -0.5f;
        D_800E2258 = -0.5f;
        D_800E225C = -1.0f;
        D_800E2260 = 1.0f;
        D_800E2264 = 0.0f;
        D_800E2268 = 0.0f;
        D_800E2320 = 0.0f;
        D_800E2324 = 0.0f;
        D_800E2328 = 0.0f;
        D_800E232C = 0;
        if (D_800DE134 > 0.0) {
            D_800E2324 = 100.0f;
            D_800E2328 = 100.0f;
        }
        D_800E2340 = 0.0f;
        D_800E2344 = 0;
        player->flags &= ~HUMAN_FELL;
        player->flags &= ~HUMAN_FLIES;
        message.kind = 'Load';
        func_800267BC(KIND_BOSS, &message);
        for (i = 0; i != PICTURES; i++) {
            func_800093DC(i, -1000, 0);
        }
        D_800E2384 = 0;
        D_800E2380 = 0;
        if (D_8013E4E6 != LEVEL_10) {
            D_800E2230 = 0.0;
            D_8018F372 = 0;
            D_8018F370 = 0;
        }
        D_8018F372 += func_80069A38();
        D_800E28B8 = 0.0f;
        D_800E28BC = 0.0f;
        D_800E28C0 = 0.0f;
        D_800E28C4 = 0.0f;
        SET_KICK(kick);
        D_800E2280 = -1;
        D_800E2290 = -1.0f;
        D_800E2278 = 0;
        message.kind = 'Swr?';
        message.player = player;
        func_800267BC(KIND_TROOPERS, &message);
        func_80069ACC(player);
        player->health = D_800E2240;
        message.kind = 'Reco';
        func_800267BC(KIND_TROOPERS, &message);
        D_800DDE20 = GAME_RUNS;
        func_80007334(0x61, 4, 0.25f, 20000, 0);
        func_8006AB64(player, VIEW_1, 0.0f);
        switch (D_8013E4E6) {
        case LEVEL_4:
            func_8007CA98(player, 0, 4.0f, 1.0f);
            D_800E2338 = 2.8f;
            break;
        case LEVEL_14:
            func_8007CA98(player, 2, 4.0f, 1.0f);
            D_800E2338 = 2.8f;
            break;
        case LEVEL_20:
            func_8007CA98(player, 3, 4.0f, 1.0f);
            D_800E2338 = 2.8f;
            break;
        case LEVEL_25:
            func_8007CA98(player, 4, 6.0f, 1.0f);
            D_800E2338 = 4.8f;
            break;
        case LEVEL_26:
            func_8007CA98(player, 5, 4.0f, 1.0f);
            D_800E2338 = 2.8f;
            break;
        case LEVEL_10:
            func_8007CA98(player, 6, 10.0f, 1.0f);
            D_800E2338 = 2.8f;
            break;
        default:
            D_800E2338 = 0.0f;
            break;
        }
        func_80027674(2.0f);
        func_80027D64();
    } else if (D_800DDE20 == GAME_RUNS) {
        func_80027D64();
    } else if (D_800DDE20 == GAME_WON) {
        func_800276B0(-1);
    } else if (D_800DDE20 == GAME_UNK7) {
        func_800276B0(-1);
    } else if (D_800DDE20 == GAME_LOST) {
        func_80027674(0);
        func_800276B0(-2);
    } else {
        if (D_800E22C0 == 1) {
            D_800E2338 -= D_80190068;
            if (D_800E2338 < 0) {
                D_800E22C0 = 2;
                func_80007870(30, 31, 3.0f, 13, D_800D5A94);
            }
        }
        if (D_8013E4E6 == LEVEL_4 || D_8013E4E6 == LEVEL_14 || D_8013E4E6 == LEVEL_20 || D_8013E4E6 == LEVEL_25 ||
            D_8013E4E6 == LEVEL_26) {
            if (D_800E2334 != 2) {
                if (D_800E2334 == 0) {
                    D_800E2338 -= D_80190068;
                    if (D_800E2338 < 0) {
                        switch (D_8013E4E6) {
                        case LEVEL_4:
                            HINT(D_800E280C[9]);
                            break;
                        case LEVEL_14:
                            HINT(D_800E280C[2]);
                            break;
                        case LEVEL_20:
                            HINT(D_800E280C[19]);
                            break;
                        case LEVEL_25:
                            HINT(D_800E280C[21]);
                            break;
                        case LEVEL_26:
                            HINT(D_800E280C[11]);
                            break;
                        }
                        D_800E2334 = 1;
                        D_800E2338 = 0.01f;
                    }
                } else if (D_800E2334 == 1) {
                    D_800E2338 -= D_80190068;
                    if (D_800E2338 < 0) {
                        switch (D_8013E4E6) {
                        case LEVEL_4:
                            HINT(D_800E280C[10]);
                            break;
                        case LEVEL_20:
                            HINT(D_800E280C[18]);
                            break;
                        case LEVEL_26:
                            HINT(D_800E280C[12]);
                            break;
                        }
                        D_800E2334 = 2;
                    }
                }
            }
        }
    }

    if (D_800E2354 >= 5) {
        D_800E2354 = 0;
        player->matrix[3][0] = D_800E2358[0];
        player->matrix[3][1] = D_800E2358[1];
        player->matrix[3][2] = D_800E2358[2];
        player->pose.position[0] = D_800E2358[0];
        player->pose.position[1] = D_800E2358[1];
        player->pose.position[2] = D_800E2358[2];
    }
    func_80017B50(&motionFlags);
    func_80009834(4, &player->area);
    func_80009834(5, &player->area);
    dolly = func_800265F0(KIND_DOLLY, 0);
    if (dolly) {
        func_80009834(7, (Area **)((char *)dolly + 0x98));
    }
    if (D_800E233C >= 0.0) {
        D_800E233C -= D_80190068;
        if (D_800E233C < 0.0 && D_800DE134 <= 0.0f) {
            D_800DDE20 = GAME_WON;
            func_80027674(2.0f);
        }
    }
    BRIGHTEN_SCREEN();

    if (D_800E2320 > 0.0) {
        if (D_800E2320 < 1.0) {
            SHADE(1.0 - D_800E2320);
        }
        if (D_800DF6E8 > 0.0) {
            D_800E2320 = 3.0f;
        } else {
            D_800E2320 -= D_80190068;
        }
        if (D_800E2320 <= 0.0f) {
            if (--D_800E2330 < 0) {
                if (D_800DDE20 != GAME_LOST) {
                    D_800DDE20 = GAME_LOST;
                    func_80027674(2.0f);
                }
            } else {
                player->flags |= HUMAN_SHIELD;
                player->flags &= ~HUMAN_FELL;
                player->flags &= ~HUMAN_FLIES;
                player->health = D_800E2240;
                player->shieldTime = 3.0f;
                player->fuel = D_800E223C;
                player->ammo[0] = 100.0f;
                func_80075600(player, position, 0);
                D_800E224C = 1.0f;
                D_800E2250 = 1.0f;
                D_800E2294 = 0;
                D_800E229C = 0;
                player->velocity[2] = player->velocity[1] = player->velocity[0] = 0.0f;
                D_800E2280 = -1;
                message.kind = 'Reco';
                func_800267BC(KIND_TROOPERS, &message);
                func_800267BC(KIND_BOSS, &message);
                D_800E28B8 = 0.0f;
                D_800E28BC = 0.0f;
                D_800E28C0 = 0.0f;
                D_800E28C4 = 0.0f;
                D_800E225C = 1.0f;
                D_800E27A8.action = D_800E27A8.actions;
                func_80018B78(0, ACTION_AGAIN, &D_800E27A8, &player->motion);
                func_80007334(0x61, 4, 0.25f, 20000, 0);
                if (D_800E236C != 0) {
                    D_800E236C = 1;
                }
                func_8006AB64(player, D_800E236C, 0.0f);
            }
        }
    }

    if (!(D_800E2320 > 0.0)) {
        if (D_800D1388 != -1 && D_800DF6E8 < 0.0) {
            if (D_800D1390 == 0) {
                if (HELD(camera[0]) || HELD(camera[1]) || HELD(camera[2]) || HELD(camera[3])) {
                    D_800E238C = 0.0f;
                    if (D_800E2388 == 4.0) {
                        D_800E2370 = D_800E2388 + D_800E238C;
                    } else {
                        D_800E2370 = D_800E2388;
                    }
                    if (!(D_800E28D4 & HELD_CAMERA)) {
                        D_800E28D4 |= HELD_CAMERA;
                        if (HELD(camera[0])) {
                            if (D_8018F4B8 == VIEW_1) {
                                if (D_800E2370 >= 12.0) {
                                    D_800E2388 = 8.0f;
                                } else if (D_800E2370 >= 6.0) {
                                    D_800E2388 = 4.0f;
                                } else if (D_800E2370 >= 3.0) {
                                    D_800E2388 = 2.0f;
                                } else {
                                    func_8006AB64(player, VIEW_0, 0.3f);
                                }
                            } else if (D_8018F4B8 != VIEW_0) {
                                func_8006AB64(player, VIEW_0, 0.0f);
                            }
                        } else if (HELD(camera[1])) {
                            if (D_8018F4B8 == VIEW_1) {
                                if (D_800E2370 <= 3.0) {
                                    D_800E2388 = 4.0f;
                                } else if (D_800E2370 <= 6.0) {
                                    D_800E2388 = 8.0f;
                                } else if (D_800E2370 <= 12.0) {
                                    D_800E2388 = 16.0f;
                                }
                            } else if (D_8018F4B8 == VIEW_0) {
                                D_800E2388 = 2.0f;
                                func_8006AB64(player, VIEW_1, 0.3f);
                            } else {
                                func_8006AB64(player, VIEW_1, 0.0f);
                            }
                        } else if (HELD(camera[2])) {
                            func_8006AB64(player, VIEW_FREE, 0.0f);
                        } else if (HELD(camera[3])) {
                            func_8006AB64(player, VIEW_NEAR, 0.0f);
                        }
                    }
                } else {
                    D_800E28D4 &= ~HELD_CAMERA;
                    player->flags &= ~HUMAN_CROUCHES;
                }
            }
            if (HELD(view)) {
                if (D_800DE2E4 && HELD(left)) {
                    D_800E7374 = 0;
                    D_800E7378 = 7.0f;
                    message.kind = 'Wmp?';
                    func_800267BC(KIND_TROOPERS, &message);
                }
                if (D_800DE2E4 && HELD(right)) {
                    D_800E7374 = 0;
                    D_800E7378 = 5.6f;
                    message.kind = 'Bls?';
                    func_800267BC(KIND_TROOPERS, &message);
                }
                if (!(D_800E28D4 & HELD_VIEW)) {
                    D_800E28D4 |= HELD_VIEW;
                } else {
                    repeatTime += D_80190068;
                    holdTime += D_80190068;
                    if (repeatTime > 3.0 && func_80035EC0(1)) {
                        repeatTime = 0.0f;
                        switch (D_8018F4B8) {
                        case VIEW_0:
                        case VIEW_1:
                        case VIEW_FREE:
                        case VIEW_NEAR:
                            func_8006AB64(player, VIEW_2, 0.0f);
                            break;
                        case VIEW_2:
                        case VIEW_3:
                            break;
                        }
                    }
                }
            } else {
                if ((D_800E28D4 & HELD_VIEW) && holdTime < 0.9) {
                    switch (D_8018F4B8) {
                    case VIEW_1:
                        func_8006AB64(player, VIEW_0, 0.3f);
                        break;
                    case VIEW_0:
                        func_8006AB64(player, VIEW_FREE, 0.0f);
                        break;
                    case VIEW_FREE:
                        if (D_800E2364) {
                            func_8006AB64(player, VIEW_1, 0.0f);
                        } else {
                            func_8006AB64(player, VIEW_NEAR, 0.0f);
                        }
                        break;
                    case VIEW_NEAR:
                        func_8006AB64(player, VIEW_1, 0.3f);
                        break;
                    case VIEW_2:
                    case VIEW_3:
                        func_8006AB64(player, VIEW_1, 0.0f);
                        break;
                    }
                }
                D_800E28D4 &= ~HELD_VIEW;
                holdTime = 0.0f;
                repeatTime = 0.0f;
            }
        }

        use = crouch = fire = jet = D_8018F3E8 = D_8018F3E4 = D_8018F3DC = D_8018F3E0 = 0;
        if (D_800DE134 > 0.0) {
            if (D_8013E4E6 == LEVEL_4) {
                if (DURING(15.0f, 1.0f)) {
                    use = 1;
                }
                if (DURING(11.5f, 0.2)) {
                    D_8018F3DC = 1;
                }
                if (DURING(14.5f, 0.3)) {
                    D_8018F3E0 = 1;
                }
                if (DURING(11.0f, 6.0f)) {
                    D_8018F3E4 = 1;
                }
                if (DURING(18.8f, 1.0f)) {
                    crouch = 1;
                }
                if (DURING(15.0f, 0.1)) {
                    fire = 1;
                }
                if (DURING(15.2f, 0.1)) {
                    fire = 1;
                }
                if (DURING(15.4f, 0.1)) {
                    fire = 1;
                }
                /* guess: IDO pools the three 0.10 durations separately from 0.1. */
                if (DURING(18.0f, 0.10)) {
                    fire = 1;
                }
                if (DURING(18.2f, 0.10)) {
                    fire = 1;
                }
                if (DURING(19.0f, 0.10)) {
                    fire = 1;
                }
                if (DURING(19.2f, 0.1)) {
                    fire = 1;
                }
                if (DURING(19.4f, 0.1)) {
                    fire = 1;
                }
            }
            if (D_8013E4E6 == LEVEL_25) {
                if (DURING(10.0f, 1.0f)) {
                    use = 1;
                }
                if (DURING(10.5f, 0.25)) {
                    jet = 1;
                }
                if (DURING(10.5f, 0.2)) {
                    D_8018F3DC = 1;
                }
                if (DURING(11.0f, 1.0f)) {
                    D_8018F3E4 = 1;
                }
                if (DURING(16.0f, 2.0f)) {
                    D_8018F3E8 = 1;
                }
                if (DURING(19.0f, 3.0f)) {
                    D_8018F3E8 = 1;
                }
                if (DURING(15.0f, 0.25)) {
                    fire = 1;
                }
                if (DURING(16.0f, 0.25)) {
                    fire = 1;
                }
                if (DURING(17.5f, 0.25)) {
                    fire = 1;
                }
                if (DURING(18.0f, 0.25)) {
                    fire = 1;
                }
                if (DURING(28.0f, 0.25)) {
                    fire = 1;
                }
                if (DURING(28.5f, 0.25)) {
                    fire = 1;
                }
            }
        }

        if ((fire || HELD(fire)) && D_800DF6E8 <= 0.0) {
            player->flags |= HUMAN_CROUCHES;
            if (player->weapon == 2 || player->weapon == 1) {
                player->flags |= HUMAN_FIRES;
                D_800E28D4 |= HELD_FIRE;
            } else if (!(D_800E28D4 & HELD_FIRE)) {
                player->flags |= HUMAN_FIRES;
                D_800E28D4 |= HELD_FIRE;
            }
        } else {
            D_800E28D4 &= ~HELD_FIRE;
            player->flags &= ~HUMAN_CROUCHES;
        }
        if (func_80035EC0(3) && HELD(crouch)) {
            D_8018F3A8 += D_80190068;
            if (D_8018F3A8 > 15.0) {
                func_800072C0(0x41, 4, 0.2f, 30000, 0);
                func_80073888(0, 4);
                D_8018F3A8 = 0.0f;
            }
        } else {
            D_8018F3A8 = 0.0f;
        }
        ON_PRESS(crouch, HELD_CROUCH, D_800E2274 = !D_800E2274);
        ON_PRESS(use, HELD_USE, func_80074128(0));
        if ((jet || HELD(jet)) && D_800DF6E8 <= 0.0) {
            if (!(D_800E28D4 & HELD_JET)) {
                func_80073FF8(0, !(player->flags & HUMAN_FLIES));
                D_800E28D4 |= HELD_JET;
            }
        } else {
            D_800E28D4 &= ~HELD_JET;
        }
        if (HELD(weapon) && D_800DF6E8 <= 0.0) {
            if (!(D_800E28D4 & HELD_WEAPON)) {
                D_800E28D4 |= HELD_WEAPON;
                func_8006ED60(player, 1);
            }
        } else {
            D_800E28D4 &= ~HELD_WEAPON;
        }
        if (IS_SMALL(STICK_X, 0.3) && !HELD(left) && !HELD(right)) {
            if (HELD(run) && D_800DF6E8 <= 0.0) {
                if (!(player->flags & HUMAN_OPENED)) {
                    player->flags |= HUMAN_OPENS;
                }
            } else {
                player->flags &= ~HUMAN_OPENS;
                if (!HELD(run)) {
                    player->flags &= ~HUMAN_OPENED;
                }
            }
        } else {
            player->flags &= ~HUMAN_OPENS;
            if (!HELD(run)) {
                player->flags &= ~HUMAN_OPENED;
            }
        }
    }

    if (D_800E2320 > 0.0 ||
        (player->fuel <= 0.0f && (player->flags & HUMAN_FLIES) && !(player->flags & HUMAN_UNDER_WATER))) {
        func_80073FF8(0, 0);
    }
    func_8006ECC4(player);
    if (D_800E2320 > 0.0) {
        func_8000AB00(0);
    }
    if (D_800D1390) {
        D_800E2328 = 0;
        D_800E232C = 0;
    }
    func_8000ABB8((int *)&player->area);

    if (IS_LARGE(STICK_X, 0.1) || IS_LARGE(STICK_Y, 0.1) || HELD(forward) || HELD(back) || HELD(left) ||
        HELD(right) || HELD(run) || HELD(jet) || HELD(crouch) || HELD(view) || HELD(fire) || HELD(use) ||
        HELD(jump) || HELD(sideways) || HELD(stepLeft) || HELD(stepRight) || HELD(weapon) || HELD(aim) ||
        D_800E2320 > 0.0) {
        D_800E2324 = 0;
        D_800E2328 = 0;
        D_800E232C = 0;
    }
    D_800E2324 += D_80190068;
    if (D_800E2340 > 0.0) {
        D_800E2340 -= D_80190068;
    }
    if (func_80011970(player->model, 0)) {
        D_800E2328 += D_80190068;
    } else {
        D_800E2328 = 0.0f;
    }
    if (D_800E2324 > 10.0f) {
        Action *idle = &D_800E2394[ACTION_IDLE_24];  /* guess: a local pointer to the idle action */

        chance = RANDOM();
        if (chance > 0.5f) {
            idleRate = RANDOM_RANGE(-4.5f, -6.0f);
            idle->rate = idleRate;
        } else {
            idleRate = RANDOM_RANGE(4.5f, 6.0f);
            idle->rate = idleRate;
        }
        length = RANDOM_RANGE(2.0f, 6.0f);
        idle->length = length;
        if (RANDOM() > 0.5f && D_800E27A8.action->id != ACTION_IDLE_20 && D_800E27A8.action->id != ACTION_IDLE_3 &&
            D_800E27A8.action->id != ACTION_AIM) {
            func_80069694(player, 0.0f, -1.0f, -1.0f, 0);
            func_80018B78(ACTION_IDLE_3, ACTION_AGAIN, &D_800E27A8, &player->motion);
        } else {
            func_80018B78(ACTION_IDLE_24, ACTION_AGAIN, &D_800E27A8, &player->motion);
        }
        pause = RANDOM_RANGE(-10.0f, -5.0f);
        D_800E2324 = pause;
    }
}

#define FILL_AMMO() \
    for (i = 0; i < AMMO_KINDS; i++) { \
        player->ammo[i] = 100.0f; \
    }

/* The gifts of the secrets. guess: 0 takes the shield away, 1 gives all, 2 changes the shield. */
void func_80073888(int index, int mode)
{
    Human *player;
    int i;

    if (index < D_801140D8.count) {
        player = PLAYER(index);
        if (mode == 0 || mode == 1) {
            if (mode) {
                player->flags |= HUMAN_SHIELD;
            } else {
                player->flags &= ~HUMAN_SHIELD;
            }
            if (player->flags & HUMAN_SHIELD) {
                player->shieldTime = 100000.0f;
                player->flags |= HUMAN_ALL_WEAPONS;
            } else {
                player->shieldTime = 0.0f;
            }
            player->health = D_800E2240;
            player->flags |= HUMAN_PACK;
            player->fuel = D_800E223C;
            FILL_AMMO();
            func_80018B78(0, ACTION_AGAIN, &D_800E27A8, &player->motion);
        }
        if (mode == 2) {
            player->flags ^= HUMAN_SHIELD;
            if (player->flags & HUMAN_SHIELD) {
                player->health = D_800E2240;
                player->shieldTime = 100000.0f;
            } else {
                player->shieldTime = 0.0f;
            }
        }
        if (mode == 3) {
            player->health = D_800E2240;
            player->flags |= HUMAN_ALL_WEAPONS;
            player->flags |= HUMAN_PACK;
            player->fuel = D_800E223C;
            FILL_AMMO();
        }
        if (mode == 4) {
            player->flags |= HUMAN_SHIELD;
            player->shieldTime = 30.0f;
            player->health = D_800E2240;
            player->flags |= HUMAN_ALL_WEAPONS;
            FILL_AMMO();
        }
    }
}

/*
 * What the player on foot does: dies, is hurt, uses the jet pack, shoots and leaves through an exit.
 * guess: all names.
 */

/* Lines of the player's table of actions */
#define ACTION_DIE 0x17
#define ACTION_FALL 0x19
#define ACTION_FALL_FORWARD 0x1A

#define CAMERA_DEATH 7
#define CAMERA_FALL 9

#define HURT_RED 1
#define HURT_GREEN 2

#define ITEM_EXIT 0x1D          /* the offset takes three keys, the fourth is the new area */
#define AREA_EXIT 0x400
#define AREA_EXIT_ALWAYS 0x800
#define AREA_EXIT_LEVEL 0x1000

#define PROP_START 5
#define PROP_START_AGAIN 3
#define PUSH_COUNT 5

/* guess: a macro with a loop, because the original code has a block that ends behind the two assignments */
#define START_DEATH(player) \
    do { \
        (player)->health = 0.0f; \
        D_800E2320 = 3.0f; \
    } while (0)

typedef struct ExitMessage {
    int kind;                   /* 'TPrt' */
    union {
        int items[3];
        Vec3 vector;
    } offset;                   /* 0x04 */
    Area *area;                 /* 0x10 */
} ExitMessage;

extern int D_800E2934;          /* next slot in the push history */

int func_800B9750(void);

/* The player falls out of the level */
void func_80073AD4(Human *player, int forward)
{
    if (player) {
        if (!(D_800E2320 > 0.0)) {
            START_DEATH(player);
            vec3Scale(player->velocity, 0.1f, player->matrix[1]);
            player->velocity[2] = 0.0f;
            vec3Normalize(player->velocity);
            vec3Scale(player->velocity, 0.1f, player->velocity);
            player->velocity[2] = -0.1f;
            func_80010F10(D_8018F438);
            vec3Copy(D_8018F438[3], player->matrix[3]);
            D_8018F438[3][2] += 6.0;
            func_800096C0(CAMERA_FALL, VIEW_LOOK_3, D_8018F438, PLACE_MATRIX);
            mat4Copy(D_8018F3F8, player->matrix);
            vec3AddScaled(D_8018F3F8[3], D_8018F3F8[3], 0.2f, player->matrix[1]);
            func_800097D8(CAMERA_FALL, D_8018F3F8, PLACE_MATRIX);
            D_800D13B0 = 1;
            func_8000987C(CAMERA_FALL, 0.2f);
            if (forward) {
                func_80018B78(ACTION_FALL_FORWARD, ACTION_AGAIN, &D_800E27A8, &player->motion);
            } else {
                func_80018B78(ACTION_FALL, ACTION_AGAIN, &D_800E27A8, &player->motion);
            }
            player->flags |= HUMAN_FELL;
            func_800072C0(0x21, 4, 0.25f, 25000, 0);
        }
    }
}

/* The player loses health. The last argument chooses the color of the screen, 0 for none. */
void func_80073C9C(Human *player, float damage, int unused, int color)
{
    if (player) {
        if (D_800DF6E8 > 0.0) {
            return;
        }
        if (player->flags & HUMAN_SHIELD) {
            player->flags |= HUMAN_HURT;
            return;
        }
        if (D_800E2320 > 0.0) {
            return;
        }
        player->health -= damage;
        if (player->health < 1.0f) {
            player->health = 0.0f;
        }
        if (player->health > 0.0f) {
            player->flags |= HUMAN_HURT;
        } else {
            D_800E2320 = 3.0f;
            func_8000987C(CAMERA_DEATH, 0.5f);
            func_80018B78(ACTION_DIE, ACTION_AGAIN, &D_800E27A8, &player->motion);
            func_800072C0(0x21, 4, 0.25f, 25000, 0);
        }
        if (color > 0) {
            D_800E2254 = damage * 0.5 * 64.0;
            if (color == HURT_RED) {
                D_8018F3C8 = 255;
                D_8018F3CA = 128;
                D_8018F3CC = 0;
            } else if (color == HURT_GREEN) {
                D_8018F3C8 = 10;
                D_8018F3CA = 128;
                D_8018F3CC = 60;
            }
            if (D_800E2254 > 0.5) {
                D_800E2254 = 0.5f;
            }
        }
        if (damage > 0.0f && color > 0 && D_8018F3A4 <= 0.0) {
            func_800072C0(0x4F, 6, RANDOM_RANGE(1.15, 0.85) * 0.25, 0x7FBC, 0);
            func_800072C0(0x4F, 4, RANDOM_RANGE(1.15, 0.85) * 0.25, 0x7FBC, 0);
            D_8018F3A4 = RANDOM_RANGE(0.5, 0.7);
        }
    }
}

/* Switches the jet pack */
void func_80073FF8(int index, int isOn)
{
    Human *player;

    if (index < D_801140D8.count) {
        player = PLAYER(index);
        if (player->fuel <= 0.0f) {
            isOn = 0;
        }
        if (!(player->flags & HUMAN_PACK)) {
            isOn = 0;
        }
        if (isOn) {
            player->flags |= HUMAN_FLIES;
        } else {
            player->flags &= ~HUMAN_FLIES;
        }
        if (isOn) {
            player->spin[0] = 0.0f;
            player->unkDC = 4.0f;
            player->spin[1] = RANDOM() * 10.0;
            player->spin[2] = RANDOM() * 10.0 - 5.0;
        }
    }
}

/* Lets the player jump */
void func_80074128(int index)
{
    Human *player;

    if (D_800DF6E8 > 0.0) {
        return;
    }
    if (index < D_801140D8.count) {
        player = PLAYER(index);
        if (!(player->flags & HUMAN_FLIES)) {
            player->flags |= HUMAN_JUMP;
        }
    }
}

/* guess: a common statement macro for the three places that reset the weapon timer. */
#define RESET_WEAPON_TIME(p) \
    do { \
        (p)->weaponTime = 0.0f; \
    } while (0)

#define PLACE_SHOT(position, matrix, offset) \
    position[0] = (matrix)[3][0]; \
    position[1] = (matrix)[3][1]; \
    position[2] = (matrix)[3][2]; \
    position[0] = position[0] + offset[0]; \
    position[1] = position[1] + offset[1]; \
    position[2] = position[2] + offset[2]

/* A speed along the weapon, a little different for each axis and each shot */
#define SPREAD_SPEED(baseSpeed) \
    shotSpeed = (baseSpeed); \
    velocity[0] = aim[1][0] * shotSpeed; \
    velocity[1] = aim[1][1] * shotSpeed; \
    velocity[2] = aim[1][2] * shotSpeed; \
    spreadRange = 1.15 - 0.85; \
    for (i = 0; i < 3; i++) { \
        velocity[i] *= 0.85 + spreadRange * RANDOM(); \
    } \
    scale = RANDOM_RANGE(0.95, 1.05); \
    velocity[0] *= scale; \
    velocity[1] *= scale; \
    velocity[2] *= scale

/* Fires the weapon in the hand */
void func_800741A0(int index)
{
    Human *player;
    float kick;
    float power;
    float scale;
    int i;
    float charge;       /* guess: the blaster charge is separate from the speed scale */
    Vec3 offset;
    Vec3 place;
    Vec3 velocity;
    Vec3 position;
    Vec3 hand;
    Vec3 start;
    Vec3 end;
    /* guess: separate locals for the double-precision shot and sound calculations. */
    double shotSpeed;
    double spreadRange;
    double pitch;
    Vec3 up = {0.0f, 0.0f, 1.0f};
    Mat4 muzzle;
    Mat4 aim;
    float hitDistance;  /* guess: the distance was a local alongside the other trace results */
    Actor *actor;
    Area *hitArea;

    if (index < D_801140D8.count) {
        player = PLAYER(index);
        if (D_800DF6E8 >= 0.0) {
            return;
        }
        if (!player->muzzle) {
            offset[0] = 0.5f;
            offset[1] = 2.0f;
            offset[2] = -1.28f + 0.18f;
        } else {
            func_800113E8(player->muzzle, muzzle);
            offset[0] = muzzle[3][0];
            offset[1] = muzzle[3][1];
            offset[2] = muzzle[3][2];
            offset[2] += player->matrix[3][2];
            offset[2] -= player->aim[3][2];
            offset[2] += 0.18f;
            offset[0] = -offset[0];
            offset[1] = -offset[1];
        }
        mat4Copy(aim, player->aim);
        if (D_8018F4B8 == 0) {
            offset[1] -= 2.5f;
        }
        mat4Rotate(hand, offset, aim);
        start[0] = aim[3][0];
        start[1] = aim[3][1];
        start[2] = aim[3][2];
        end[0] = hand[0] + start[0];
        end[1] = hand[1] + start[1];
        end[2] = hand[2] + start[2];
        start[2] = end[2];
        hitDistance = func_80065DF0(end, start, player->area, &actor, &hitArea, 0, 1);
        if (hitDistance >= 0.0) {
            hand[0] = hand[1] = 0;
            offset[0] = offset[1] = 0;
        }
        if (player->weapon != 3 && player->weapon != 1) {
            RESET_WEAPON_TIME(player);
        }
        if (player->weapon != 0) {
            if (player->weapon != 2 && player->ammo[player->weapon] < D_800E27B8[player->weapon].cost) {
                return;
            }
            if (player->weapon == 2 && player->ammo[2] <= 0) {
                return;
            }
        }
        switch (player->weapon) {
        case 2:
            if (player->flags & HUMAN_UNDER_WATER) {
                pitch = RANDOM_RANGE(0.4, 0.8);
                func_800072C0(0x2E, 4, pitch * 0.25, 0x7FBC, 1);
            } else {
                if (D_800D5B30) {
                    kick = 1.0f;
                } else {
                    kick = D_80113100.difficulty == 1 ? 0.0f : D_80113100.difficulty == 3 ? 4 : 4;
                }
                D_800E28C8 = RANDOM_SIGNED() * kick;
                D_800E28CC = RANDOM_SIGNED() * kick;
                SPREAD_SPEED(20.0);
                PLACE_SHOT(position, aim, hand);
                func_800072C0(0x2A, 4, 0.05f, 22000, 1);
                func_80069694(player, 0, -1.0f, -1.0f, 1);
                func_80064ED4(0, position, 0, velocity, 0x60, player->area, player);
                player->ammo[2] -= D_800E27B8[2].cost * D_80190068;
                if (player->ammo[2] <= 0) {
                    func_8006EF58(player, 0);
                }
            }
            break;
        case 0:
            power = (D_80113100.difficulty - 1) * -4.0f + 15.0f;
            if (D_800D5B30) {
                power = 40.0f;
            }
            charge = player->ammo[0] / 100.0;
            charge = charge * 0.5 + 0.5;
            power *= charge;
            if (D_800D5B30) {
                kick = 1.0f;
            } else {
                kick = D_80113100.difficulty == 1 ? 0.0f : D_80113100.difficulty == 3 ? 4 : 4;
            }
            D_800E28C8 = RANDOM_SIGNED() * kick;
            D_800E28CC = RANDOM_SIGNED() * kick;
            func_80069694(player, 0, -1.0f, -1.0f, 1);
            func_800324B0(aim, offset, player->area, 5.0f, 200.0f, 30.0f, power, 0x60, (Actor *)player);
            offset[1] -= 0.2;
            mat4Rotate(place, offset, aim);
            place[0] = place[0] + aim[3][0];
            place[1] = place[1] + aim[3][1];
            place[2] = place[2] + aim[3][2];
            func_800072C0(0x68, 4, 0.25f, 28000, 0);
            player->ammo[0] -= 20.0f;
            if (player->ammo[0] < 10.0f) {
                player->ammo[0] = 10.0f;
            }
            break;
        case 3:
            if (player->weaponTime > 0.2f) {
                RESET_WEAPON_TIME(player);
                if (D_800D5B30) {
                    kick = 1.0f;
                } else {
                    kick = D_80113100.difficulty == 1 ? 0.0f : D_80113100.difficulty == 3 ? 4 : 4;
                }
                D_800E28C8 = RANDOM_SIGNED() * kick;
                D_800E28CC = RANDOM_SIGNED() * kick;
                func_80069694(player, 0, -1.0f, -1.0f, 1);
                func_8007ED74(aim, offset, 40.0f, 0.5f, 4, player);
                player->ammo[3] -= D_800E27B8[3].cost;
                if (player->ammo[3] <= 0) {
                    func_8006EF58(player, 0);
                }
            }
            break;
        case 4:
            velocity[0] = 0.0f;
            velocity[1] = 0.0f;
            velocity[2] = 0.0f;
            PLACE_SHOT(position, aim, hand);
            func_80069694(player, 0, -1.0f, -1.0f, 1);
            func_800072C0(0xF, 4, 0.2f, 28000, 0);
            func_80064ED4(1, position, up, velocity, 0x60, player->area, player);
            func_80064ED4(2, position, up, velocity, 0x60, player->area, player);
            func_80064ED4(3, position, up, velocity, 0x60, player->area, player);
            player->ammo[4] -= D_800E27B8[4].cost;
            if (player->ammo[4] <= 0) {
                func_8006EF58(player, 0);
            }
            break;
        case 5:
            if (player->flags & HUMAN_UNDER_WATER) {
                pitch = RANDOM_RANGE(0.4, 0.8);
                func_800072C0(0x2E, 4, pitch * 0.25, 0x7FBC, 1);
            } else {
                func_80069694(player, 0, -1.0f, -1.0f, 1);
                if (D_800D5B30) {
                    kick = 1.0f;
                } else {
                    kick = D_80113100.difficulty == 1 ? 0.0f : D_80113100.difficulty == 3 ? 4 : 4;
                }
                D_800E28C8 = RANDOM_SIGNED() * kick;
                D_800E28CC = RANDOM_SIGNED() * kick;
                SPREAD_SPEED(70.0);
                PLACE_SHOT(position, aim, hand);
                func_800072C0(0xE, 4, 0.25f, 28000, 0);
                func_80064ED4(4, position, 0, velocity, 0x60, player->area, player);
                func_80064ED4(5, position, up, velocity, 0x60, player->area, player);
                player->ammo[5] -= D_800E27B8[5].cost;
                if (player->ammo[5] <= 0) {
                    func_8006EF58(player, 0);
                }
            }
            break;
        case 1:
            if (player->weaponTime > 0.1f) {
                if (player->weaponTime < 0.5f) {
                    player->weaponTime -= 0.1f;
                } else {
                    RESET_WEAPON_TIME(player);
                }
                if (D_800D5B30) {
                    kick = 1.0f;
                } else {
                    kick = D_80113100.difficulty == 1 ? 0.0f : D_80113100.difficulty == 3 ? 4 : 4;
                }
                D_800E28C8 = RANDOM_SIGNED() * kick * 0.5f;
                D_800E28CC = RANDOM_SIGNED() * kick * 0.5f;
                SPREAD_SPEED(40.0);
                func_80069694(player, 0, -1.0f, -1.0f, 1);
                func_800072C0(0x12, 4, 0.25f, 28000, 1);
                PLACE_SHOT(position, aim, hand);
                func_80064ED4(6, position, 0, velocity, 0x60, player->area, player);
                player->ammo[1] -= D_800E27B8[1].cost;
                if (player->ammo[1] <= 0) {
                    func_8006EF58(player, 0);
                }
            }
            break;
        }
    }
}

/* Takes the player to where the exit of the area leads */
void func_80075264(Human *player, Vec3 position, int isAutomatic)
{
    ExitMessage message;
    Area *area;

    area = player->area;
    if (area && (area->flags & AREA_EXIT)) {
        if (D_800E2390 || !isAutomatic || (area->flags & AREA_EXIT_ALWAYS)) {
            message.kind = 'TPrt';
            message.offset.items[0] = (int)func_80019038(area, ITEM_EXIT);
            message.offset.items[1] = (int)func_80019038(area, ITEM_EXIT + 1);
            message.offset.items[2] = (int)func_80019038(area, ITEM_EXIT + 2);
            message.area = func_80019038(area, ITEM_EXIT + 3);
            if (area->flags & AREA_EXIT_LEVEL) {
                if (D_800E2390 == 0) {
                    D_800E2390 = 1;
                    func_8007C52C(player, message.offset.vector);
                    D_800DDE20 = 7;
                    func_80027674(2.0f);
                }
            } else {
                vec3Add(position, position, message.offset.vector);
                func_800267BC('Blst', &message);
                func_800267BC('Expl', &message);
                func_800267BC('Doly', &message);
                func_800267BC('Trak', &message);
                player->area = message.area;
                vec3Add(player->pose.position, player->pose.position, message.offset.vector);
                vec3Add(player->matrix[3], player->matrix[3], message.offset.vector);
            }
        }
    }
}

/* Finds the first start of the level */
Prop *func_800753EC(void)
{
    ActorList **lists;
    ActorList *list;
    Prop *prop;
    short i;

    for (lists = D_80113E00; *lists; lists++) {
        list = *lists;
        if (list->kind == 'Dfob') {
            prop = (Prop *)list->actors;
            for (i = 0; i < list->count; i++) {
                if (prop->subKind == PROP_START) {
                    return prop;
                }
                prop = (Prop *)NEXT_ACTOR(prop, list);
            }
            return 0;
        }
    }
    return 0;
}

/* Finds the start behind the given one, after the last the first again */
Prop *func_8007547C(Prop *last)
{
    ActorList **lists;
    ActorList *list;
    Prop *prop;
    Prop *first;
    short i;
    int isNext;

    isNext = 0;
    first = 0;
    for (lists = D_80113E00; *lists; lists++) {
        list = *lists;
        if (list->kind == 'Dfob') {
            prop = (Prop *)list->actors;
            for (i = 0; i < list->count; i++) {
                if (prop->subKind == PROP_START || prop->subKind == PROP_START_AGAIN) {
                    if (!first) {
                        first = prop;
                    }
                    if (isNext) {
                        return prop;
                    }
                    if (prop == last) {
                        isNext = 1;
                    }
                }
                prop = (Prop *)NEXT_ACTOR(prop, list);
            }
            return first;
        }
    }
    return 0;
}

#define PLACE_AT(player, start) \
    (player)->area = 0; \
    (player)->pose.position[0] = (start)->propPose.position[0]; \
    (player)->pose.position[1] = (start)->propPose.position[1]; \
    (player)->pose.position[2] = (start)->propPose.position[2]; \
    (player)->pose.angles[0] = (start)->propPose.angles[0]; \
    (player)->pose.angles[1] = (start)->propPose.angles[1]; \
    (player)->pose.angles[2] = (start)->propPose.angles[2]; \
    (player)->angles[0] = (start)->propPose.angles[0]; \
    (player)->angles[1] = (start)->propPose.angles[1]; \
    (player)->angles[2] = (start)->propPose.angles[2]; \
    func_80010B54((player)->matrix, &(player)->pose)

/* Places the player at the first start */
void func_8007554C(Human *player, Vec3 position)
{
    Prop *start;

    D_800D13B0 = 1;
    start = func_800753EC();
    if (!start) {
        D_80113100.unkCF0 = 0;
        position[2] = position[1] = position[0] = 0.0f;
    } else {
        PLACE_AT(player, start);
    }
}

/* Places the player at a start, or at the one from before */
void func_80075600(Human *player, Vec3 position, Prop *start)
{
    D_800D13B0 = 1;
    if (start) {
        player->start = start;
    }
    if (!player->start) {
        func_8007554C(player, position);
    } else {
        PLACE_AT(player, player->start);
    }
}

Prop *D_800E28EC = 0;           /* the start used last */
Vec3 D_800E28F0[PUSH_COUNT] = { { 0.0f, 0.0f, 0.0f } }; /* recent push directions */
/* guess: two floats between the end of the push buffer and its cursor.
 * The loop uses the address of the first float as its exclusive end. */
float D_800E292C[2] = { 1.0f, 1.0f };

/* Places the player at the next start */
void func_800756A4(Human *player)
{
    Vec3 position;
    Prop *start;

    start = func_8007547C(D_800E28EC);
    D_800E28EC = start;
    player->flags &= ~HUMAN_FLIES;
    func_80075600(player, position, start);
}

/* Remembers a direction in which the player was pushed */
void func_800756F8(const Vec3 push)
{
    D_800E28F0[D_800E2934][0] = push[0];
    D_800E28F0[D_800E2934][1] = push[1];
    D_800E28F0[D_800E2934][2] = push[2];
    D_800E2934++;
    if (D_800E2934 >= PUSH_COUNT) {
        D_800E2934 = 0;
    }
}

/* Removes the component of the velocity that opposes the average push. */
void func_80075750(Human *unused, Vec3 direction)
{
    int i;
    int empty;
    int validCount;
    double minLengthSquared = 0.0025;
    float weightPerPush;
    float correction;
    float *push;
    Vec3 sum;
    Vec3 heading;
    /* guess: separate locals for the component squares, the length test and the weights. */
    float x;
    float y;
    float z;
    float xSquared;
    float ySquared;
    float horizontalSquared;
    float verticalSquared;
    float maxUp = 0.0f;
    double lengthSquared;
    float *normal;
    const float *sample;
    float totalWeight;
    Vec3 pushes[PUSH_COUNT];
    float normalSpeed;

    empty = 0;
    sum[0] = 0.0f;
    sum[1] = 0.0f;
    sum[2] = 0.0f;
    for (i = 0; i < PUSH_COUNT; i++) {
        push = pushes[i];
        sample = D_800E28F0[i];
        push[0] = sample[0];
        push[1] = sample[1];
        push[2] = sample[2];
        if (push[2] > maxUp) {
            push[2] = maxUp;
        }

        z = push[2];
        x = push[0];
        y = push[1];
        xSquared = x * x;
        ySquared = y * y;
        horizontalSquared = xSquared + ySquared;
        verticalSquared = z * z;
        lengthSquared = verticalSquared + horizontalSquared;
        if (lengthSquared < minLengthSquared) {
            push[2] = push[1] = push[0] = 0.0f;
            empty++;
        } else {
            vec3Normalize(push);
            sum[0] = sum[0] + push[0];
            sum[1] = sum[1] + push[1];
            sum[2] = sum[2] + push[2];
        }
    }

    heading[0] = direction[0];
    heading[1] = direction[1];
    heading[2] = direction[2];
    vec3Normalize(heading);
    if (empty < PUSH_COUNT) {
        /* Each nonempty push has unit length and contributes the same weight. */
        validCount = PUSH_COUNT - empty;
        totalWeight = validCount;
        weightPerPush = 1.0f / totalWeight;
        sum[0] *= weightPerPush;
        sum[1] *= weightPerPush;
        sum[2] *= weightPerPush;

        normal = sum;
        vec3Normalize(normal);
        if (DOT3(heading, normal) < 0) {
            normalSpeed = vec3Dot(normal, direction);
            correction = -normalSpeed;
            vec3AddScaled(direction, direction, correction, normal);
        }
    }
}

/* The late update of the player on foot, and what is drawn of the model. guess: all names in this file. */

#define BUTTON(name) (D_80114668[0].mask & CONTROLS.name)
#define FREE_TO_MOVE (D_800E7374 == 0 && D_800D1390 == 0)

#define ABS(x) ((x) < 0.0f ? -(x) : (x))
#define SET3(v, x, y, z) (v)[0] = (x); (v)[1] = (y); (v)[2] = (z)
#define ADD3(out, a, b) (out)[0] = (a)[0] + (b)[0]; (out)[1] = (a)[1] + (b)[1]; (out)[2] = (a)[2] + (b)[2]
#define NO_LESS(x, low) \
    if ((x) < (low)) { \
        (x) = (low); \
    }
#define NO_MORE(x, high) \
    if ((x) > (high)) { \
        (x) = (high); \
    }

/* Moves x towards the goal by one step. */
#define APPROACH(x, goal, step) \
    if ((goal) - (x) > (step)) { \
        (x) += (step); \
    } else { \
        (x) = (goal); \
    } \
    if ((goal) - (x) < -(step)) { \
        (x) -= (step); \
    } else { \
        (x) = (goal); \
    }

#define LOST_PLACE -2100.0f     /* no height known */
#define DEEP -850.0f            /* a ground below this does not count */

#define KIND_TROOPER 0x54726F70 /* 'Trop' */
#define BOSS_IG88 0x49473838    /* 'IG88' */
#define MESSAGE_KNOCK 0x4B6E6F6B /* 'Knok' */
#define MESSAGE_NOISE 0x6E6F6973 /* 'nois' */
#define CLIP_FALL 0x66616C6C    /* 'fall' */
#define CLIP_WALK 0x6D6F7379    /* 'mosy' */
#define CLIP_RUN 0x74726F74     /* 'trot' */

#define ACTION(id, flags) func_80018B78(id, flags, &D_800E27A8, &human->motion)

/* guess: a separate jump check. The branches rejoin at 80078A18. */
#define TRY_JUMP() do { \
    if (human->height < 0.2f && !(human->flags & HUMAN_FLIES)) { \
        if (ACTION(11, 1)) { \
            human->flags |= HUMAN_LEAPS; \
            human->unkDC = 0.5f; \
        } \
    } \
} while (0)

/* What the player bumps into: the fields of 'Trop' and 'Boss' that are used here. */
typedef struct HitActor {
    Actor actor;
    Area *area;                 /* 0x70 */
    int flags;                  /* 0x74 */
    int name;                   /* 0x78 */
} HitActor;

extern char D_800D5978[];
extern Vec3 D_8018F2E0;
extern float D_8018F2EC;

void func_80007870(int text, int box, float seconds, int sound, const char *string);
void func_80011CC0(Node *node, Human *human, float ground);
void func_8005528C(Area *area, Ray *ray);
int func_800557F0(Area *area, Vec3 position, float radius, int *hit);
void func_80055AFC(Area *area, Vec3 point, Vec3 position);
void func_8005BA00(Human *human, Area *area);
void func_8007E958(Pose *pose, Area *area);
void func_800B6E2C(int kind, Vec3 position);

/* guess: the push history and this index originally shared one translation unit. */
int D_800E2934 = 0;             /* next slot in D_800E28F0 */

void func_8007596C(Human *human)
{
    static float D_800E2938 = 0.0f; /* speed */
    static int D_800E293C = 0;      /* HUMAN_UNDER_WATER in the frame before */
    static float D_800E2940 = 0.0f; /* time until the next smoke */
    float turnBack;
    float limit;
    float floor;
    float distance;
    double invDistance;
    float bob;
    float depth;
    int falls;
    Vec3 ahead3;
    const double eyeHeight = 4.5;
    float heightChange;
    Vec3 point;
    Vec3 ground;
    Vec3 previous;
    Vec3 delta;
    Vec3 place;
    const float *footZ = &human->pose.position[2];  /* source of previous[2] before a floor correction */
    int tooHigh;

    /* guess: the movement thresholds and rates are local to the player update. */
    const double walkThreshold = 0.01;
    const double runThreshold = 8.0;
    const double stepBias = 1.5;
    const double turnThreshold = 0.2;
    const double fullStick = 0.7;

    const double minSpeedSquared = 0.0001;
    const double maxRunSpeedSquared = 400.0;
    const double maxFlightSpeedSquared = 225.0;
    const double runPush = 3.0;
    const double flightPush = 1.2;
    const double thrustVariation = 0.2;

    const double turnRate = 80.0;
    const double flightTurnRate = 20.0;
    const double flightLean = 3.0;
    const double flightBank = 5.0;
    const double maxTilt = 90.0;

    Mat4 turned;
    Mat4 nodeMatrix;
    Mat4 m;
    Mat4 rotation;
    Mat4 shown;
    Vec3 up;
    Vec3 forward;

    const double degreesPerTurn = 360.0;
    const double gravityScale = 30.0;
    const double bobScale = 0.001;
    Vec3 push;
    Vec3 turn;
    Vec3 step;
    Vec3 old;
    float moveSpeed;
    float forwards;
    const float flightDrag = 0.95f;
    float speedSquared;
    const float contactHeight = 0.02f;
    float noise;
    TroopMessage message;       /* guess: the type. The frame has 0x20 bytes for it, here and in func_800AB63C */

    const double centerHeight = 4.3;
    const double minHeadroom = 3.44;     /* 80% of center height */
    const double crouchDuration = 0.2;
    float top;
    float groundZ;

    short isAhead;
    short isBack;
    short isLeft;
    short isRight;
    short isJump;
    short isShot;
    short isStepLeft;
    short isStepRight;
    const float sideMax = 4.0f;
    const float alongMax = 1.7f;
    const float stepInput = 1.6f;
    float side;
    float along;
    float pitch;
    float volume;
    int flags;

    const int *contactFlags = &human->flags;  /* previous contact for ground friction */
    int canMove;
    int hasMoved;
    int isPushed;
    const double minGroundZ = -200.0;
    const float contactEpsilon = 0.005f;
    Area *oldArea;
    const float heightEpsilon = 0.01f;
    Vec3 before;
    Vec3 moved;
    float radius;
    Ray ray;
    int onPlatform;
    int isHit;
    const float pushClearance = 0.25f;
    const float liftThreshold = 0.1f;
    float sine;
    float cosine;
    float wallRadius;
    float sinking;
    Actor *hit;
    Vec3 away;
    Vec3 oldEyes;
    Vec3 oldPlace;
    float oldHeight;

    double landingNoise;
    float fallSpeed;
    const float hardFallSpeed = 37.0f;
    const float fatalFallSpeed = 60.0f;
    int knock;

    noise = 0.0f;
    COPY3(oldEyes, human->drawn[3]);
    COPY3(oldPlace, human->matrix[3]);
    if (D_800E2280 >= 0) {
        if (D_8018F3C4 >= 0.0f) {
            delta[0] = human->matrix[3][0] - D_8018F3B8[0];
            delta[1] = human->matrix[3][1] - D_8018F3B8[1];
            delta[2] = 0.0f;
            distance = vec3Length(delta);
            if (distance != 0.0f) {
                invDistance = 1.0 / distance;
                delta[0] *= invDistance;
                delta[1] *= invDistance;
                delta[2] *= invDistance;
            }
            if (distance < D_8018F3C4) {
                COPY3(place, human->matrix[3]);
            } else {
                place[0] = D_8018F3B8[0] + delta[0] * D_8018F3C4;
                place[1] = D_8018F3B8[1] + delta[1] * D_8018F3C4;
                place[2] = D_8018F3B8[2] + delta[2] * D_8018F3C4;
            }
            place[2] = human->matrix[3][2];
            func_8000743C(D_800E2280, 4, D_8018F3B0 * 0.25, D_8018F3AC, place, 1);
        } else {
            func_800072C0(D_800E2280, 4, D_8018F3B0 * 0.25, D_8018F3AC, 1);
        }
    }
    if (D_800E2278 != 0) {
        if (human->flags & HUMAN_UNDER_WATER) {
            func_800072C0(83, 4, RANDOM_RANGE(0.35, 0.45) * 0.25, 17000, 1);
        } else {
            func_800072C0(83, 4, RANDOM_RANGE(0.65, 0.7) * 0.25, 12000, 1);
        }
    }

    func_80017B50(&flags);
    side = func_800BADD8(ABS(STICK_X), 3, sideMax, sideMax);
    along = func_800BADD8(ABS(STICK_Y), 2, alongMax, alongMax);
    isAhead = (((D_8018F3E4 || BUTTON(forward)) && FREE_TO_MOVE) || STICK_Y > 0.1) && !BUTTON(aim);
    isBack = ((BUTTON(back) && FREE_TO_MOVE) || STICK_Y < -0.1) && !BUTTON(aim);
    isLeft = (((D_8018F3E0 || BUTTON(left)) && FREE_TO_MOVE) || STICK_X < -0.1) && !BUTTON(aim) && !BUTTON(sideways);
    isRight = (((D_8018F3DC || BUTTON(right)) && FREE_TO_MOVE) || STICK_X > 0.1) && !BUTTON(aim) && !BUTTON(sideways);
    isStepLeft = (((BUTTON(left) || STICK_X < -0.1) && BUTTON(sideways)) || BUTTON(stepLeft)) && !BUTTON(aim);
    isStepRight = (((BUTTON(right) || STICK_X > 0.1) && BUTTON(sideways)) || BUTTON(stepRight)) && !BUTTON(aim);
    isJump = D_8018F3E8 || BUTTON(jump);
    isShot = BUTTON(crouch);
    if (D_8018F3E4 || BUTTON(forward) || BUTTON(back)) {
        along = 1.0f;
    }
    if (D_8018F3E0 || D_8018F3DC || BUTTON(left) || BUTTON(right)) {
        if (BUTTON(sideways)) {
            side = stepInput;
        } else {
            side = 0.8f;
        }
    }
    if (BUTTON(stepLeft) || BUTTON(stepRight)) {
        side = stepInput;
    }
    if (D_800E2320 > 0.0) {
        side = 0.0f;
        along = 0.0f;
        isAhead = 0;
        isBack = 0;
        isLeft = 0;
        isRight = 0;
        isStepLeft = 0;
        isStepRight = 0;
        isJump = 0;
        isShot = 0;
        D_800E2274 = 0;
    }
    if (D_800DF6E8 > 0.0f) {
        side = 0.0f;
        along = 0.0f;
        isAhead = 0;
        isBack = 0;
        isLeft = 0;
        isRight = 0;
        isStepLeft = 0;
        isStepRight = 0;
        isJump = 0;
        isShot = 0;
        if (D_8018F2DC != 0) {
            D_800E2274 = 1;
        }
        D_800E2324 = 0.0f;
        D_800E2328 = 0;
        D_800E232C = 0;
    }
    D_800E2374 = 0.8f;
    if (STICK_Y > 0.3 || BUTTON(forward)) {
        D_800E2374 = 0.88f;
    } else if (STICK_Y < -0.3 || BUTTON(back)) {
        D_800E2374 = 0.6f;
    }
    if (STICK_Y > 0.6 && !isStepLeft && !isStepRight) {
        side *= 0.6;
        if (side < 0.15) {
            side = 0.0f;
        }
    }
    if (isAhead && along > 0.0f) {
        along *= 1.25;
    }
    along *= 1.0;
    if (isStepLeft && isStepRight) {
        isStepLeft = isStepRight = 0;
    }
    if (isLeft && isRight) {
        isLeft = isRight = 0;
    }
    if (isAhead && isBack) {
        isAhead = isBack = 0;
    }
    if ((isAhead || isBack) && (STICK_Y > 0.6 || STICK_Y < -0.6 || BUTTON(forward) || BUTTON(back)) && !isShot) {
        D_800E2274 = 0;
    }
    if ((isStepLeft || isStepRight || isJump || BUTTON(run)) && !isShot) {
        D_800E2274 = 0;
    }
    if (isStepLeft || isStepRight) {
        if (side < 0.0f && side > -0.3) {
            side = -0.3f;
        }
        if (side > 0.0f && side < 0.3) {
            side = 0.3f;
        }
    }
    if (human->flags & HUMAN_FLIES) {
        D_800E2374 = 0.7f;
        D_800E2274 = 0;
    }
    if (D_800E2274) {
        isAhead = 0;
        isBack = 0;
        isStepLeft = 0;
        isStepRight = 0;
        along = 0.0f;
    }

    /* These go to the next area, and to a place that was kept. */
    if (flags & 0x4000) {
        D_80113100.unkCF0++;
        while (D_80113100.unkCF0 && !func_80019094(D_80113100.unkCF0, D_800D5AB0)) {
            if (++D_80113100.unkCF0 > 64000) {
                D_80113100.unkCF0 = 0;
            }
        }
    }
    if (flags & 0x400) {
        func_8007554C(human, point);
    }
    if (flags & 0x1000) {
        func_800756A4(human);
    }
    if (flags & 0x800) {
        func_80075600(human, point, 0);
    }

    if (!(human->flags & HUMAN_FLIES)) {
        isJump = 0;
    }
    tooHigh = 0;
    if (human->fuel < 5.99) {
        tooHigh = 1;
    }
    if (human->light != 0) {
        if (human->matrix[3][2] < human->light->packBottom) {
            func_80073AD4(human, 0);
        }
        if (human->matrix[3][2] > human->light->packTop) {
            tooHigh = 1;
        }
    }
    if (tooHigh) {
        isJump = 0;
    }
    if (isJump) {
        human->flags |= HUMAN_THRUST;
    } else {
        human->flags &= ~HUMAN_THRUST;
    }
    if (D_800E293C != (human->flags & HUMAN_UNDER_WATER)) {
        D_8018F3F0 = 1;
        if (human->flags & HUMAN_UNDER_WATER) {
            func_800072C0(85, 4, RANDOM_RANGE(0.7, 1.0) * 0.25, 29000, 0);
        } else {
            func_800072C0(85, 4, RANDOM_RANGE(1.0, 1.3) * 0.25, 29000, 0);
        }
        D_800E293C = human->flags & HUMAN_UNDER_WATER;
    }
    if (human->flags & HUMAN_FLIES) {
        if (D_800E2318 < 1.0) {
            D_800E2318 += 2.0 * D_80190068;
        }
        if (human->flags & HUMAN_THRUST) {
            if (D_800E2318 < 1.5) {
                D_800E2318 += 5.0 * D_80190068;
            }
        } else if (D_800E2318 > 1.0) {
            D_800E2318 = 1.0f;
        }
        pitch = (D_800E2318 + 0.5) * 0.2;
        volume = D_800E2318 * 15000.0f;
        if (tooHigh) {
            volume *= 0.5 + 1.0f * (double)RANDOM();
        }
        if (human->flags & HUMAN_UNDER_WATER) {
            pitch /= 2;
        }
    } else {
        if (D_800E2318 > 0.0) {
            D_800E2318 -= 0.25 * D_80190068;
        }
        if (D_800E2318 < 0.0) {
            D_800E2318 = 0.0f;
        }
        if (D_800E2318 != 0.0) {
            pitch = (D_800E2318 + 0.5) * 0.2;
            volume = D_800E2318 * 15000.0f;
        }
    }
    if (D_800E2318 > 0.0) {
        func_800072C0(42, 4, pitch * 0.25, volume, 1);
    }

    canMove = 1;
    if ((human->flags & HUMAN_OPENS) && !(human->flags & HUMAN_IN_AIR)) {
        if (ACTION(D_800E27B4, 1)) {
            if (D_800E27B4 == 15) {
                D_800E27B4 = 16;
            } else {
                D_800E27B4 = 15;
            }
        }
    }
    D_800E222C = 0;
    if ((human->flags & HUMAN_IN_AIR) && human->height > 10.0f) {
        falls = 1;
    } else {
        falls = 0;
    }
    if (human->flags & HUMAN_FLIES) {
        ACTION(9, 0);
    } else if (isAhead && D_800E2938 > walkThreshold && !falls) {
        if (along < side * stepBias && (isStepLeft || isStepRight)) {
            if (isStepLeft) {
                D_800E222C = 1;
                canMove = ACTION(21, 0);
            } else if (isStepRight) {
                D_800E222C = 1;
                canMove = ACTION(22, 0);
            }
        } else if (human->flags & HUMAN_CROUCHES) {
            if (D_800E2938 > runThreshold) {
                canMove = ACTION(7, 1);
            } else {
                canMove = ACTION(1, 1);
            }
        } else {
            if (D_800E2938 > runThreshold) {
                canMove = ACTION(5, 0);
            } else {
                canMove = ACTION(1, 0);
            }
        }
    } else if (isBack && D_800E2938 > walkThreshold && !falls) {
        if (along < side * stepBias && (isStepLeft || isStepRight)) {
            if (isStepLeft) {
                D_800E222C = 1;
                canMove = ACTION(21, 0);
            } else if (isStepRight) {
                D_800E222C = 1;
                canMove = ACTION(22, 0);
            }
        } else if (human->flags & HUMAN_CROUCHES) {
            if (D_800E2938 > runThreshold) {
                canMove = ACTION(8, 1);
            } else {
                canMove = ACTION(2, 1);
            }
        } else {
            if (D_800E2938 > runThreshold) {
                canMove = ACTION(6, 0);
            } else {
                canMove = ACTION(2, 0);
            }
        }
    } else if (isStepLeft && !(human->flags & HUMAN_IN_AIR)) {
        D_800E222C = 1;
        canMove = ACTION(21, 0);
    } else if (isStepRight && !(human->flags & HUMAN_IN_AIR)) {
        D_800E222C = 1;
        canMove = ACTION(22, 0);
    } else if (D_800E2274 && !(human->flags & HUMAN_IN_AIR)) {
        D_800E222C = 1;
        ACTION(19, 0);
    } else if (isLeft && side > turnThreshold && !(human->flags & HUMAN_IN_AIR)) {
        canMove = ACTION(17, 0);
    } else if (isRight && side > turnThreshold && !(human->flags & HUMAN_IN_AIR)) {
        canMove = ACTION(18, 0);
    } else if (((human->flags & HUMAN_CROUCHES) || (human->flags & HUMAN_HURT)) && !(human->flags & HUMAN_IN_AIR)) {
        func_80069694(human, 0.0f, -1.0f, -1.0f, 0);
        ACTION(20, 1);
        D_800E2324 = 0.0f;
        D_800E2328 = 0;
        D_800E232C = 0;
    }
    if (D_800E2938 < runThreshold) {
        if (D_800E27A8.action->id == 7 || D_800E27A8.action->id == 5) {
            ACTION(1, 1);
        }
        if (D_800E27A8.action->id == 8 || D_800E27A8.action->id == 6) {
            ACTION(2, 1);
        }
    }
    human->flags &= ~HUMAN_HURT;
    func_80018CB8(&D_800E27A8, &human->motion);
    func_800186B0(&human->motion);
    if (human->headAngles[0] != 0.0f || human->headAngles[1] != 0.0f || human->bodyAngles[0] != 0.0f ||
        human->bodyAngles[1] != 0.0f) {
        if (human->headAngles[0] > 30.0f) {
            human->headAngles[0] = 30.0f;
        }
        if (human->headAngles[0] < -30.0f) {
            human->headAngles[0] = -30.0f;
        }
        if (human->headAngles[1] > 30.0f) {
            human->headAngles[1] = 30.0f;
        }
        if (human->headAngles[1] < -30.0f) {
            human->headAngles[1] = -30.0f;
        }
        if (human->bodyAngles[0] > 30.0f) {
            human->bodyAngles[0] = 30.0f;
        }
        if (human->bodyAngles[0] < -30.0f) {
            human->bodyAngles[0] = -30.0f;
        }
        if (human->bodyAngles[1] > 75.0f) {
            human->bodyAngles[1] = 75.0f;
        }
        if (human->bodyAngles[1] < -75.0f) {
            human->bodyAngles[1] = -75.0f;
        }
        if (human->head != 0) {
            func_80010AF8(turned, human->headAngles[0], -human->headAngles[1], human->headAngles[2]);
            func_800113E8(human->head, nodeMatrix);
            mat4PreMultiply(nodeMatrix, turned);
            func_80011378(human->head, nodeMatrix);
        }
        if (human->body != 0) {
            func_80010AF8(turned, human->bodyAngles[0], -human->bodyAngles[1], human->bodyAngles[2]);
            func_800113E8(human->body, nodeMatrix);
            mat4PreMultiply(nodeMatrix, turned);
            func_80011378(human->body, nodeMatrix);
        }
    }
    turnBack = human->unk80 * D_80190068;
    APPROACH(human->unk78, 0.0f, turnBack)

    mat4GetRow3(human->matrix, 1, ahead3);
    mat4Copy(human->rotation, human->matrix);
    COPY3(point, human->pose.position);
    onPlatform = 1;
    SET3(up, 0, 0, 1);
    SET3(forward, 0, 1, 0);
    previous[2] = LOST_PLACE;
    point[2] += eyeHeight;
    oldArea = human->area;
    human->area = func_8000C570(human->area, point, ground, &onPlatform, 1);
    if (human->area != oldArea && D_8018F3EC != 0 && (D_8018F3EC->flags & 0x1000000)) {
        heightChange = point[2] - human->pose.position[2];
        if (heightChange > 6.0f || -heightChange > 6.0f) {
            COPY3(point, human->pose.position);
            point[2] += eyeHeight;
            human->area = 0;
        }
    }
    if (onPlatform) {
        if (human->height > -0.5 && human->height < 5.5) {
            if (ground[2] > DEEP && D_8018F4C8[2] > DEEP) {
                SUBTRACT3(D_800E2348, ground, D_8018F4C8);
            } else {
                SET3(D_800E2348, 0, 0, 0);
            }
            if (human->area != 0 && (human->area->flags & 0x200)) {
                COPY3(old, human->pose.position);
                func_8007E958(&human->pose, human->area);
                SUBTRACT3(step, human->pose.position, old);
                COPY3(D_800E2348, step);
                ADD3(oldEyes, oldEyes, step);
                ADD3(oldPlace, oldPlace, step);
                COPY3(point, human->pose.position);
                point[2] += eyeHeight;
                human->area = func_8000C570(human->area, point, ground, &onPlatform, 0);
            }
        } else {
            SET3(D_800E2348, 0, 0, 0);
        }
    } else {
        SET3(D_800E2348, 0, 0, 0);
    }
    if (human->area == 0) {
        D_800E2354++;
    } else {
        D_800E2354 = 0;
        COPY3(D_800E2358, human->matrix[3]);
        D_8018F3EC = human->area;
    }
    func_80055AFC(human->area, point, human->pose.position);
    func_80075264(human, point, !D_800E2228);
    D_800E2228 = 0;
    if (human->area == 0) {
        point[2] = human->pose.position[2];
    }
    groundZ = point[2];
    oldHeight = human->height;
    human->height = human->pose.position[2] - point[2];

    if (human->flags & HUMAN_FLIES) {
        if (point[2] > minGroundZ) {
            SET3(push, 0.0f, 0.0f, 0.0f);
            SET3(turn, 0.0f, 0.0f, 0.0f);
            if (human->height < 0.0) {
                human->height = 0.0f;
                previous[2] = *footZ;
                human->pose.position[2] = point[2];
                if (human->velocity[2] < 0.0) {
                    human->velocity[2] = 0.0f;
                }
            }
            vec3Scale(human->velocity, flightDrag, human->velocity);
            vec3Scale(human->spin, flightDrag, human->spin);
            vec3Scale(turn, -0.5f, human->angles);
            turn[0] = 0.0f;
            SET3(step, 0.0f, 0.0f, 0.0f);
            speedSquared = vec2DistanceSquared(step, human->velocity);
            if (speedSquared < minSpeedSquared) {
                speedSquared = 0.0f;
            }
            if (human->flags & HUMAN_UNDER_WATER) {
                if (human->flags & HUMAN_PACK_FAILS) {
                    human->fuel += 0.00025 * D_80190068;
                } else {
                    human->fuel += 2.5 * D_80190068;
                }
                if (human->fuel > D_800E223C) {
                    human->fuel = D_800E223C;
                }
                human->velocity[2] -= 3.75 * D_80190068;
            } else {
                human->velocity[2] -= 15.0 * D_80190068;
            }
            if (isJump) {
                human->unkDC = 4.0f;
                human->thrustTime += D_80190068;
            } else {
                human->thrustTime = 0.0f;
            }
            if (!(human->flags & HUMAN_UNDER_WATER)) {
                human->fuel -= 1.0f * D_80190068;
            }
            if (human->fuel < 0.0f) {
                human->fuel = 0.0f;
            }
            floor = 4.0f;
            if (human->flags & HUMAN_UNDER_WATER) {
                floor = 0.5f;
            }
            if (human->height < floor) {
                NO_LESS(noise, 20.0f)
                if (!(human->flags & HUMAN_UNDER_WATER)) {
                    human->fuel -= 1.0f * D_80190068;
                }
                if (human->fuel < 0.0f) {
                    human->fuel = 0.0f;
                }
                push[2] += 0.5 * (floor - human->height) + thrustVariation * RANDOM();
            }
            if (human->flags & HUMAN_SLOW) {
                vec3Scale(human->velocity, 1.0f / 3.0f, human->velocity);
            }
            if (isJump) {
                NO_LESS(noise, 50.0f)
                if (!(human->flags & HUMAN_UNDER_WATER)) {
                    human->fuel -= 10.0 * D_80190068;
                }
                if (human->fuel < 0.0f) {
                    human->fuel = 0.0f;
                }
                if (human->velocity[2] < 20.0) {
                    push[2] += 2.0 + thrustVariation * RANDOM();
                }
            }
            if (isAhead) {
                if (speedSquared < maxFlightSpeedSquared) {
                    push[1] += (flightPush + thrustVariation * RANDOM()) * along;
                }
            } else if (isBack) {
                if (speedSquared < maxFlightSpeedSquared) {
                    push[1] -= (flightPush + thrustVariation * RANDOM()) * along;
                }
            }
            if (isStepRight) {
                if (speedSquared < maxFlightSpeedSquared) {
                    push[0] += (flightPush + thrustVariation * RANDOM()) * side;
                }
            } else if (isStepLeft) {
                if (speedSquared < maxFlightSpeedSquared) {
                    push[0] -= (flightPush + thrustVariation * RANDOM()) * side;
                }
            }
            if (human->flags & HUMAN_SLOW) {
                vec3Scale(human->velocity, 3.0f, human->velocity);
                vec3Scale(push, 3.0f, push);
            }
            mat4Rotate(step, push, human->rotation);
            ADD3(human->velocity, human->velocity, step);
            func_80075750(human, human->velocity);
            vec3AddScaled(human->pose.position, human->pose.position, D_80190068, human->velocity);
        }
        human->angles[0] = human->pose.angles[0];
        if (isRight) {
            turn[0] -= flightTurnRate * side;
        }
        if (isLeft) {
            turn[0] += flightTurnRate * side;
        }
        if (isStepRight) {
            turn[2] += flightBank * side;
        }
        if (isStepLeft) {
            turn[2] -= flightBank * side;
        }
        if (isRight) {
            turn[2] += flightLean * side;
        }
        if (isLeft) {
            turn[2] -= flightLean * side;
        }
        if (isAhead) {
            turn[1] -= flightLean * along;
        }
        if (isBack) {
            turn[1] += flightLean * along;
        }
        COPY3(step, turn);
        ADD3(human->spin, human->spin, step);
        if (human->spin[0] > 80.0) {
            human->spin[0] = 80.0f;
        }
        if (human->spin[0] < -80.0) {
            human->spin[0] = -80.0f;
        }
        vec3AddScaled(human->angles, human->angles, D_80190068, human->spin);
        if (human->height < 1.0) {
            limit = human->height / 1.0 * maxTilt;
            if (limit < 0.0f) {
                limit = 0.0f;
            }
            if (human->angles[1] > limit) {
                human->angles[1] = limit;
            }
            if (human->angles[1] < -limit) {
                human->angles[1] = -limit;
            }
            if (human->angles[2] > limit) {
                human->angles[2] = limit;
            }
            if (human->angles[2] < -limit) {
                human->angles[2] = -limit;
            }
        }
        COPY3(human->pose.angles, human->angles);
        if (human->pose.angles[0] >= degreesPerTurn) {
            human->pose.angles[0] -= degreesPerTurn;
        }
        if (human->pose.angles[0] < 0.0) {
            human->pose.angles[0] += degreesPerTurn;
        }
    } else {
        human->angles[0] = human->pose.angles[0];
        push[2] = 0.0f;
        push[1] = 0.0f;
        push[0] = 0.0f;
        if (oldArea == human->area) {
            if (ground[2] > DEEP && D_8018F4C8[2] > DEEP) {
                if (ground[2] < D_8018F4C8[2]) {
                    human->height -= D_8018F4C8[2] - ground[2];
                    human->pose.position[2] -= D_8018F4C8[2] - ground[2];
                }
            }
        }
        D_800E2344 = point[2];
        if (human->height < contactHeight || (*contactFlags & HUMAN_TOUCHES)) {
            if (human->crouchTime >= crouchDuration) {
                vec2Scale(human->velocity, 0.2f, human->velocity);
            } else {
                if (STICK_Y > fullStick || -STICK_Y > fullStick || BUTTON(forward) || BUTTON(back)) {
                    D_800E2260 = 1.0f;
                }
                if (isAhead || isBack) {
                    vec2Scale(human->velocity, D_800E2260 * 0.8, human->velocity);
                } else {
                    vec2Scale(human->velocity, D_800E2260 * 0.9 * 0.8, human->velocity);
                }
            }
        }
        if (human->height > contactHeight) {
            human->flags &= ~HUMAN_LANDED;
        }
        if (human->health > 0.0f && human->height > 2.0f && !(human->flags & HUMAN_IN_JUMP) &&
            !(human->flags & HUMAN_FLIES)) {
            human->flags |= HUMAN_IN_JUMP;
            ACTION(13, 1);
        }
        if (human->flags & (HUMAN_IN_JUMP | HUMAN_LEAPS)) {
            canMove = 1;
        }
        if (human->flags & HUMAN_IN_AIR) {
            human->velocity[2] -= D_800E2224 * gravityScale * D_80190068;
        }
        SET3(step, 0.0f, 0.0f, 0.0f);
        speedSquared = vec2DistanceSquared(step, human->velocity);
        if (speedSquared < minSpeedSquared) {
            speedSquared = 0.0f;
        }
        if (isAhead && canMove) {
            if (speedSquared < maxRunSpeedSquared) {
                push[1] += runPush * along;
            }
        } else if (isBack && canMove) {
            if (speedSquared < maxRunSpeedSquared) {
                push[1] -= runPush * along;
            }
        }
        if (isStepRight && canMove) {
            if (speedSquared < maxRunSpeedSquared) {
                push[0] += runPush * side;
            }
        } else if (isStepLeft && canMove) {
            if (speedSquared < maxRunSpeedSquared) {
                push[0] -= runPush * side;
            }
        }
        sinCosDegrees((double)(float)D_80190078 * 360, &sine, &cosine);
        bob = (cosine - 1.0) * bobScale * speedSquared;
        if (ABS(bob) * 40 > noise) {
            noise = ABS(bob) * 40;
        }
        func_80011970(human->model, 0);
        if (point[2] <= minGroundZ) {
            push[2] = 0.0f;
            human->velocity[2] = 0.0f;
        }
        if ((human->flags & HUMAN_JUMP) && !(human->flags & (HUMAN_IN_JUMP | HUMAN_LEAPS))) {
            TRY_JUMP();
        }
        if ((human->flags & HUMAN_LEAPS) && !(human->flags & HUMAN_FLIES)) {
            if (D_800E27A8.action->id == 12) {
                push[2] = D_800E2220 * 15.0;
                human->flags &= ~HUMAN_LEAPS;
                human->flags |= HUMAN_IN_JUMP;
                func_800072C0(76, 4, 0.25f, 20000, 0);
            }
            if (D_800E27A8.action->id != 11) {
                human->flags &= ~HUMAN_LEAPS;
            }
        }
        mat4Rotate(step, push, human->rotation);
        ADD3(human->velocity, human->velocity, step);
        func_80075750(human, human->velocity);
        vec3AddScaled(human->pose.position, human->pose.position, D_80190068, human->velocity);
        if (human->pose.position[2] < point[2]) {
            if (human->health > 0.0f && (human->flags & HUMAN_IN_JUMP) && !(human->flags & HUMAN_FLIES)) {
                human->flags &= ~HUMAN_IN_JUMP;
                ACTION(14, 1);
            }
            previous[2] = *footZ;
            human->pose.position[2] = point[2];
            func_80018880(&human->motion, CLIP_FALL, 0.0001f);
            if (human->flags & HUMAN_FELL) {
                func_800072C0(75, 4, 0.375f, 30000, 0);
                human->flags &= ~HUMAN_FELL;
            }
            if (human->velocity[2] < 0.0) {
                fallSpeed = -human->velocity[2];
                if (fallSpeed > fatalFallSpeed) {
                    func_80073C9C(human, 1000000.0f, 1, 1);
                    human->velocity[2] = 0.0f;
                } else if (fallSpeed > hardFallSpeed) {
                    func_80073C9C(human, RANDOM_RANGE(0.7, 1.0) * 10.0, 1, 1);
                    human->velocity[2] = 0.0f;
                }
                if (human->flags & HUMAN_LANDED) {
                    if (-human->velocity[2] > 10.0) {
                        landingNoise = human->velocity[2] * -2.0;
                        if (noise < landingNoise) {
                            noise = landingNoise;
                        }
                        func_800072C0(77, 4, RANDOM_RANGE(0.8, 1.2) * 0.25, 15000, 0);
                    }
                    human->velocity[2] = 0.0f;
                } else if (human->flags & HUMAN_IN_AIR) {
                    human->velocity[2] += D_800E2224 * gravityScale * D_80190068;
                    if (human->velocity[2] > 0.0) {
                        human->velocity[2] = 0;
                    }
                }
            }
            human->height = 0.0f;
            human->flags |= HUMAN_LANDED;
        }
        SET3(turn, 0.0f, 0.0f, 0.0f);
        if (isRight) {
            turn[0] -= turnRate * side;
        }
        if (isLeft) {
            turn[0] += turnRate * side;
        }
        vec3Scale(human->spin, 0.475f, human->spin);
        COPY3(step, turn);
        ADD3(human->spin, human->spin, step);
        if (human->spin[0] > 160.0) {
            human->spin[0] = 160.0f;
        }
        if (human->spin[0] < -160.0) {
            human->spin[0] = -160.0f;
        }
        vec3AddScaled(human->angles, human->angles, D_80190068, human->spin);
        human->pose.angles[0] = human->angles[0];
        if (human->pose.angles[0] >= degreesPerTurn) {
            human->pose.angles[0] -= degreesPerTurn;
        }
        if (human->pose.angles[0] < 0.0) {
            human->pose.angles[0] += degreesPerTurn;
        }
        if (human->height < 1.0) {
            limit = human->height / 1.0 * maxTilt;
            if (limit < 0.0f) {
                limit = 0.0f;
            }
            if (human->pose.angles[1] > limit) {
                human->pose.angles[1] = limit;
            }
            if (human->pose.angles[1] < -limit) {
                human->pose.angles[1] = -limit;
            }
            if (human->pose.angles[2] > limit) {
                human->pose.angles[2] = limit;
            }
            if (human->pose.angles[2] < -limit) {
                human->pose.angles[2] = -limit;
            }
        }
        COPY3(human->angles, human->pose.angles);
    }

    if (human->unkDC > 0.0) {
        human->unkDC -= D_80190068;
    }
    human->flags &= ~HUMAN_JUMP;
    if (human->height > -0.02 && human->height < 0.02) {
        human->flags &= ~HUMAN_IN_AIR;
        if (human->area != 0) {
            if (human->area->flags & 0x10000) {
                if (human->area->flags & 0x20000) {
                    func_80073C9C(human, 100000.0f, 0, 1);
                } else {
                    func_80073C9C(human, RANDOM_RANGE(0.7, 1.0) * ((2.0f + 3.0f * (D_80113100.difficulty - 1)) * D_80190068), 0, 1);
                }
            }
            if (human->area->flags & 0x20000) {
                func_80073C9C(human, RANDOM_RANGE(0.7, 1.0) * ((10.0f + 5.0f * (D_80113100.difficulty - 1)) * D_80190068), 0, 1);
            }
        }
    } else if (oldHeight - human->height > heightEpsilon || -(oldHeight - human->height) > heightEpsilon ||
               human->velocity[2] > -0.5) {
        human->flags |= HUMAN_IN_AIR;
    } else {
        human->flags &= ~HUMAN_IN_AIR;
    }
    COPY3(D_8018F4C8, ground);
    human->pose.position[2] += centerHeight;
    radius = 2.5f;
    sinking = human->crouchTime / crouchDuration / 1.0 * 2.0;
    human->pose.position[2] -= sinking;
    if (human->flags & HUMAN_FELL) {
        limit = (3.0 - D_800E2320) * 1.5 + 1.0;
        if (limit > 1.5f) {
            limit = 1.5f;
        }
        radius *= limit;
    }
    if (D_8013E4E6 == 10) {
        radius *= 1.0;
    }
    if (human != 0 && human->radius > 0.0f) {
        human->radius = radius * 0.9;
    }
    top = human->pose.position[2];
    previous[0] = human->pose.position[0];
    previous[1] = human->pose.position[1];
    if (previous[2] == LOST_PLACE) {
        previous[2] = *footZ;
        previous[2] += sinking;
        previous[2] -= centerHeight;
    }
    depth = func_80026F54((Actor *)human, away, &hit, 0);
    if (depth > 0) {
        isPushed = 1;
        if (hit != 0) {
            if (hit->kind == KIND_TROOPER) {
                NO_LESS(noise, 40.0)
                if (((HitActor *)hit)->flags & 0x300) {
                    isPushed = 0;
                }
            } else if (hit->kind == KIND_BOSS) {
                D_8018F4D4 = hit;
                if (((HitActor *)hit)->name == BOSS_IG88) {
                    isPushed = 0;
                }
            }
        }
        depth += pushClearance;
        vec3Scale(away, depth, away);
        if (away[2] > liftThreshold) {
            human->flags &= ~HUMAN_IN_AIR;
        }
        if (isPushed) {
            vec3Add(human->pose.position, human->pose.position, away);
        }
        func_800756F8(away);
        if (hit != 0) {
            knock = MESSAGE_KNOCK;
            func_80026744(hit, &knock);
        }
    }
    isHit = func_8000D778(human->area, human->pose.position, radius, 0, 3);
    COPY3(before, human->pose.position);
    wallRadius = radius * 0.8;
    hasMoved = func_8000D458(human->area, human->pose.position, wallRadius, 0, 3, human);
    SET3(moved, 0.0f, 0.0f, 0.0f);
    if (hasMoved && !vec3Equal(before, human->pose.position)) {
        SUBTRACT3(moved, human->pose.position, before);
    }
    func_800756F8(moved);
    if (human->flags & HUMAN_OPENS) {
        human->flags &= ~HUMAN_OPENS;
        human->flags |= HUMAN_OPENED;
        ray.length = 5.0f;
        COPY3(ray.direction, ahead3);
        COPY3(ray.origin, human->pose.position);
        func_8000BB54(&ray, human->area);
        func_8005528C(human->area, &ray);
    }
    if (func_80035214(human->area, human->pose.position, previous, radius, &isHit, (Actor *)human)) {
        human->flags |= HUMAN_AT_BLOCK;
        func_80073C9C(human, RANDOM_RANGE(0.7, 1.0) * (1000.0 * D_80190068), 1, 1);
    } else {
        human->flags &= ~HUMAN_AT_BLOCK;
    }
    COPY3(before, human->pose.position);
    hasMoved = 0;
    if (func_800557F0(human->area, human->pose.position, radius, &isHit)) {
        hasMoved = 1;
    }
    SET3(moved, 0.0f, 0.0f, 0.0f);
    if (hasMoved && !vec3Equal(before, human->pose.position)) {
        SUBTRACT3(moved, human->pose.position, before);
    }
    func_800756F8(moved);
    if (isHit) {
        human->velocity[2] = 0.0f;
    }
    if (human->pose.position[2] < top - 0.2f) {
        top = human->pose.position[2];
    } else {
        top = 1000000.0f;
    }
    human->pose.position[2] -= centerHeight;
    human->pose.position[2] += sinking;
    if (isHit ||
        human->pose.position[0] - previous[0] > contactEpsilon || -(human->pose.position[0] - previous[0]) > contactEpsilon ||
        human->pose.position[1] - previous[1] > contactEpsilon || -(human->pose.position[1] - previous[1]) > contactEpsilon ||
        human->pose.position[2] - previous[2] > contactEpsilon || -(human->pose.position[2] - previous[2]) > contactEpsilon) {
        human->flags |= HUMAN_TOUCHES;
    } else {
        human->flags &= ~HUMAN_TOUCHES;
    }
    if (human->crouchTime < crouchDuration && D_800E2274 == 0 && top - groundZ < minHeadroom) {
        D_800E2274 = 1;
    }

    func_80010B54(human->matrix, &human->pose);
    COPY3(step, point);
    func_80011CC0(human->shadow, human, point[2]);
    if (human->node != 0) {
        func_800113E8(human->node, shown);
        mat4Copy(m, shown);
        SET3(m[3], 0.0f, 0.0f, 0.0f);
        func_80011378(human->node, m);
        func_80010AF8(m, 180.0f, 0.0f, 0.0f);
        m[3][2] = shown[3][2];
        m[3][2] += human->motion.current->info->unk8;
        m[3][2] -= 4.8;
        func_80010AF8(rotation, human->pose.angles[0], human->pose.angles[1], human->pose.angles[2]);
        mat4PostMultiply(m, rotation);
        m[3][2] += 4.8;
        ADD3(m[3], human->pose.position, m[3]);
        m[3][2] += 0.2;
        mat4Copy(human->drawn, m);
    } else {
        mat4Copy(human->drawn, shown);
        mat4PostMultiply(human->drawn, human->matrix);
    }
    if ((human->flags & HUMAN_FLIES) && D_800D1388 != 4) {
        if (D_800E2940 >= 0.0) {
            D_800E2940 -= D_80190068;
        } else {
            D_800E2940 = 0.04f;
            mat4Copy(m, human->drawn);
            m[3][0] = m[3][0] + m[0][0] * 0.2;
            m[3][1] = m[3][1] + m[0][1] * 0.2;
            m[3][2] = m[3][2] + m[0][2] * 0.2;
            m[3][0] = m[3][0] + m[1][0] * 0.5;
            m[3][1] = m[3][1] + m[1][1] * 0.5;
            m[3][2] = m[3][2] + m[1][2] * 0.5;
            m[3][0] = m[3][0] + m[2][0] * 1.0;
            m[3][1] = m[3][1] + m[2][1] * 1.0;
            m[3][2] = m[3][2] + m[2][2] * 1.0;
            func_80010EC0(m, 20.0f, 1.0f, 0.0f, 0.0f, m);
            if (!(D_800E2320 > 0.0)) {
                if (human->flags & HUMAN_UNDER_WATER) {
                    if (human->velocity[2] > 0.0f) {
                        func_80064A60(m[3], m[1], 0, 0.75f, 0.2f, 16, 200, 16, 84, 1);
                    } else {
                        func_80064A60(m[3], m[1], 0, 0.75f, 0.1f, 16, 200, 16, 64, 1);
                    }
                } else {
                    if (human->velocity[2] > 0.0f) {
                        func_80064A60(m[3], m[1], 0, 0.75f, 0.2f, 255, 137, 0, 84, 1);
                    } else {
                        func_80064A60(m[3], m[1], 0, 0.75f, 0.1f, 255, 137, 0, 64, 1);
                    }
                    if (human->flags & HUMAN_THRUST) {
                        m[3][0] = m[3][0] + m[2][0] * -0.1;
                        m[3][1] = m[3][1] + m[2][1] * -0.1;
                        m[3][2] = m[3][2] + m[2][2] * -0.1;
                        func_80064A60(m[3], m[1], 0, 1.0f, 0.2f, 100, 200, 255, 84, 1);
                    }
                }
            }
        }
    }
    func_8006F008(human, flags);
    human->weaponTime += D_80190068;
    if (human->flags & HUMAN_FIRES) {
        func_800741A0(0);
        NO_LESS(noise, 90.0f)
        human->flags &= ~HUMAN_FIRES;
    }
    if (human->flags & HUMAN_UNDER_WATER) {
        D_800E2294 += D_80190068;
        if (D_800E2294 > 45.0f) {
            if (D_800E2294 < 46.0) {
                func_80007870(30, 31, 3.0f, 13, D_800D5978);
            }
            if (human->health > 0) {
                D_800E22A0 -= D_80190068;
                if (D_800E22A0 < 0) {
                    D_800E22A0 = 2.0f;
                    func_80073C9C(human, 4.0 * D_80190068, 0, 2);
                } else {
                    func_80073C9C(human, 4.0 * D_80190068, 0, 0);
                }
            } else {
                func_80073C9C(human, 4.0 * D_80190068, 0, 0);
            }
        }
    } else {
        D_800E2294 = 0;
    }
    if (!(human->flags & HUMAN_FLIES)) {
        if (human->flags & HUMAN_IN_AIR) {
            if (D_80190068 < 0.25) {
                D_800E229C += D_80190068;
            }
            if (D_800E229C > 0.3) {
                D_800E2260 = 0.0f;
            }
            if (D_800E229C > 2.75f && -human->velocity[2] > hardFallSpeed) {
                func_80073AD4(human, 0);
            }
        } else {
            D_800E229C = 0.0f;
            if (human->flags & HUMAN_PACK_FAILS) {
                human->fuel += 0.001 * D_80190068;
            } else {
                human->fuel += 10.0 * D_80190068;
            }
            if (human->fuel > D_800E223C) {
                human->fuel = D_800E223C;
            }
        }
    } else {
        D_800E229C = 0.0f;
    }
    if (human->flags & HUMAN_SHIELD) {
        human->shieldTime -= D_80190068;
        if (human->shieldTime < 0) {
            human->shieldTime = 0;
            human->flags &= ~HUMAN_SHIELD;
        }
    }
    if (human->flags & HUMAN_SLOW) {
        human->slowTime -= D_80190068;
        if (human->slowTime < 0) {
            human->slowTime = 0;
            human->flags &= ~HUMAN_SLOW;
        }
    }
    if (human->ammo[0] < 100.0f) {
        human->ammo[0] += D_80190068 * 20.0;
        if (human->ammo[0] > 100.0f) {
            human->ammo[0] = 100.0f;
        }
    }
    func_8005BA00(human, human->area);
    if (D_800E227C != 0) {
        D_800E227C = 0;
        NO_LESS(noise, 350.0f)
    }
    noise *= 3.0f;
    if (noise > 2.0) {
        message.kind = MESSAGE_NOISE;
        message.noise.position = human->matrix[3];
        noise *= noise;
        message.noise.range = noise;
        func_800267BC(KIND_TROOPER, &message);
    }
    func_800B6E2C(6, human->matrix[3]);
    if (human->flags & HUMAN_FLIES) {
        human->flags &= ~HUMAN_JUMP;
        human->flags |= HUMAN_IN_JUMP;
        human->flags &= ~HUMAN_LEAPS;
    }
    if (D_800DF6E8 >= 0.0) {
        if (D_8018F2E0[2] != -1000.0f) {
            COPY3(human->pose.position, D_8018F2E0);
            human->pose.angles[0] = D_8018F2EC;
            human->pose.angles[2] = human->pose.angles[1] = 0.0f;
        }
        human->flags &= ~HUMAN_FLIES;
    }

    old[0] = human->drawn[3][0] - oldEyes[0];
    old[1] = human->drawn[3][1] - oldEyes[1];
    moveSpeed = vec2Length(old);
    forwards = old[0] * human->drawn[1][0] + old[1] * human->drawn[1][1];
    D_800E22C4[D_800E2314] = human->matrix[3][2] - oldPlace[2];
    if (D_80190068 != 0.0) {
        D_800E22C4[D_800E2314] /= D_80190068;
    }
    if ((human->flags & HUMAN_IN_AIR) || (human->flags & HUMAN_JUMP) || (human->flags & HUMAN_IN_JUMP) ||
        (human->flags & HUMAN_LEAPS)) {
        if (D_800E22C4[D_800E2314] > 0.0) {
            D_800E22C4[D_800E2314] = 0.0f;
        }
    }
    if (CONTROLS.look || D_800E27A8.action->id == 11 || (human->flags & HUMAN_FLIES) ||
        (human->flags & HUMAN_UNDER_WATER)) {
        D_800E22C4[D_800E2314] = 0.0f;
    }
    D_800E2314 = (D_800E2314 + 1) % 20;
    if (D_80190068 != 0.0) {
        moveSpeed /= D_80190068;
    }
    D_800E2938 = moveSpeed / 1.0;
    if (forwards < 0.0f) {
        func_80018880(&human->motion, CLIP_WALK, moveSpeed * 2.0 * 1.7);
        func_80018880(&human->motion, CLIP_RUN, (ABS(STICK_X) * 0.3 + 1.0) * (moveSpeed * 1.3 * 1.1));
    } else {
        func_80018880(&human->motion, CLIP_WALK, moveSpeed * -2.0 * 1.7);
        func_80018880(&human->motion, CLIP_RUN, (ABS(STICK_X) * 0.3 + 1.0) * (moveSpeed * -1.3 * 1.1));
    }
    if (D_8018F39C > 0.0f) {
        D_8018F39C += D_8018F3A0 * D_80190068;
        if (D_8018F39C >= 1.0) {
            D_8018F39C = -1.0f;
            func_80068C70(human, 1);
            D_8018F37C = D_8018F38C;
            D_8018F380 = RANDOM_RANGE(1.0, 2.0);
            D_8018F388 = 0.0f;
        }
    } else {
        D_8018F380 -= D_80190068;
        if (D_8018F380 < 0.0f) {
            D_8018F388 += D_8018F384 * D_80190068;
        }
        if (D_8018F388 > 1.0) {
            D_8018F388 = 1.0f;
        }
        if (D_8018F388 < 0.0) {
            D_8018F388 = 0.0f;
        }
    }
    func_8006952C(human);
    func_80070934(human);
}

/* Shows the parts of the model that belong to this view. */
void func_8007AAE0(Human *human)
{
    int isInside;

    if (human->model != 0) {
        func_80011378(human->model, human->drawn);
        if (D_800D1388 == 4) {
            func_8001193C(human->model, 0, 0, 0, 0);
            isInside = 1;
        } else {
            func_8001193C(human->model, 0, 0xFFFF, 0, 0);
            isInside = 0;
        }
        if (isInside) {
            if (human->pack != 0) {
                func_8001193C(human->pack, 0, 0, 0, 0);
            }
            if (human->shadow != 0) {
                func_8001193C(human->shadow, 0, 0, 0, 0);
            }
        } else {
            if (human->pack != 0) {
                if (human->flags & HUMAN_PACK) {
                    func_8001193C(human->pack, 0, 0xFFFF, 0, 0);
                } else {
                    func_8001193C(human->pack, 0, 0, 0, 0);
                }
            }
            if (human->shadow != 0) {
                if (D_800D1388 == 4 || D_800E2320 > 0.0) {
                    func_8001193C(human->shadow, 0, 0, 0, 0);
                } else {
                    func_8001193C(human->shadow, 0, 0xFFFF, 0, 0);
                }
            }
        }
    }
}

/*
 * The messages to the player on foot: sounds, hits, doors of the level and things to pick up.
 * guess: all names, and which values had a local of their own: x, y, range, hint and distance, and
 * the locals of the inner blocks, were chosen to fit the stack.
 */

#define AMMO_FULL 200.0f

/* 'pSFX' plays a sound once, 'lSFX' starts one that goes on */
typedef struct SoundMessage {
    int kind;
    unsigned char sound;        /* 0x04 */
    unsigned char volume;       /* 0x05 */
    unsigned char pitch;        /* 0x06, in 1 / 32 */
} SoundMessage;

/* A message with one value */
typedef struct ValueMessage {
    int kind;
    int value;                  /* 0x04 */
} ValueMessage;

typedef struct AmountMessage {
    int kind;
    float amount;               /* 0x04 */
} AmountMessage;

/* 'HDfo', the player touches something that can be picked up */
typedef struct PickupMessage {
    int kind;
    Pickup *item;               /* 0x04 */
} PickupMessage;

/* 'Hlth', what the display shows of a boss */
typedef struct BossMessage {
    int kind;
    int boss;                   /* 0x04 */
    float health;               /* 0x08 */
} BossMessage;

/* 'Gotn', the answer to 'HDfo' */
typedef struct TakenMessage {
    int kind;
    Human *human;               /* 0x04 */
} TakenMessage;

/* All messages that are read here */
typedef union PlayerMessage {
    int kind;
    SoundMessage sound;
    ValueMessage value;
    AmountMessage amount;
    DirectedShot shot;
    PickupMessage pickup;
    BossMessage boss;
} PlayerMessage;

extern double D_80190068;       /* seconds since the previous frame */
extern int D_800D13B0;          /* guess: the area has to be set again */
extern char D_800D4064[];       /* "Health" */
extern char D_800D47B4[];       /* "~o~rChallenge Point" */
extern char D_800D47C8[];       /* "~o~rDisruptor" */
extern char D_800D47D8[];       /* "~o~rExtra Life" */
extern char D_800D47E8[];       /* "~o~rFlamethrower" */
extern char D_800D47FC[];       /* "~o~rFull Health" */
extern char D_800D480C[];       /* "~o~rInvincibility" */
extern char D_800D4820[];       /* "~o~rJetpack" */
extern char D_800D482C[];       /* "~o~rPulse Cannon" */
extern char D_800D4840[];       /* "~o~rSeekers" */
extern char D_800D484C[];       /* "~o~rStunner" */
extern Area *D_800D5AB0;        /* all areas */
extern unsigned char D_800DE124; /* guess: pictures to wait for after a change */

int func_800B9750(void);

/* The handler of 'Humn' */
void func_8007AC64(Human *human, PlayerMessage *message, PlayerMessage *sameMessage)
{
    Pickup *item;
    TakenMessage taken;
    int used;
    float volume;
    float pitch;
    float strength;
    float amount;
    int sound;
    int packed;                 /* x and y with 11 bits each, the range with 10 */
    int hint;
    Vec3 push;
    int x;
    int y;
    int range;
    Vec3 place;
    char text[272];             /* guess: the size */

    switch (message->kind) {
    case 'pSFX':
        sound = message->sound.sound;
        volume = message->sound.volume / 255.0 * 32000.0;
        if (volume > 32000.0f) {
            volume = 32000.0f;
        }
        pitch = message->sound.pitch * 0.03125;
        if (D_800E2290 >= 0.0f) {
            func_8000743C(sound, 4, pitch * 0.25, volume, D_800E2284, 0);
        } else {
            func_800072C0(sound, 4, pitch * 0.25, volume, 0);
        }
        D_800E2290 = -1.0f;
        break;
    case 'lSFX':
        D_800E2280 = message->sound.sound;
        D_8018F3AC = message->sound.volume / 255.0 * 32000.0;
        if (D_8018F3AC > 32000.0f) {
            D_8018F3AC = 32000.0f;
        }
        D_8018F3B0 = message->sound.pitch * 0.03125;
        vec3Copy(D_8018F3B8, D_800E2284);
        D_8018F3C4 = D_800E2290;
        D_800E2290 = -1.0f;
        break;
    case 'kSFX':
        D_800E2280 = -1;
        break;
    case 'wSFX':
        packed = message->value.value;
        x = packed >> 21;
        y = (packed << 11) >> 21;
        range = (packed << 22) >> 22;
        D_800E2284[0] = x;
        D_800E2284[1] = y;
        D_800E2284[2] = human->matrix[3][2];
        D_800E2290 = range;
        break;
    case 'Swr!':
        D_800E2278 = 1;
        break;
    case 'TelP':
        D_800E2228 = 1;
        break;
    case 'Yell':
        D_800E227C = 1;
        break;
    case 'LEBO':
        if (D_800E233C <= 0.0 && D_800DF6E8 <= 0.0) {
            hint = message->value.value;
            if (hint != 29) {
                if (hint >= 25 && hint < 30) {
                    if (D_80113100.difficulty == 1) {
                        func_80007870(30, 31, 3.0f, 13, D_800E280C[hint]);
                    }
                } else {
                    func_80007870(30, 31, 3.0f, 13, D_800E280C[hint]);
                }
            }
        }
        break;
    case 'Hide': {
        Area *area;

        if (message->value.value >= 0) {
            area = func_80019094(message->value.value, D_800D5AB0);
            if (area) {
                area->flags |= 0x80000;
                D_800D13B0 = 1;
            }
        }
        break;
    }
    case 'HidM': {
        Area *area;

        if (message->value.value >= 0) {
            area = func_80019094(message->value.value, D_800D5AB0);
            if (area) {
                area->flags |= 0x100000;
                D_800D13B0 = 1;
            }
        }
        break;
    }
    case 'Show': {
        Area *area;

        if (message->value.value >= 0) {
            area = func_80019094(message->value.value, D_800D5AB0);
            if (area) {
                area->flags &= ~0x80000;
                D_800D13B0 = 1;
            }
        }
        break;
    }
    case 'ShoM': {
        Area *area;

        if (message->value.value >= 0) {
            area = func_80019094(message->value.value, D_800D5AB0);
            if (area) {
                area->flags &= ~0x100000;
                D_800D13B0 = 1;
            }
        }
        break;
    }
    case 'LEnd':
        if (D_8013E4E6 == 5) {
            func_800072C0(41, 6, 0.2f, 32700, 0);
            func_800072C0(59, 6, 0.125f, 32700, 0);
            D_800DE124 = 2;
            func_8007CA98(human, 1, 4.0f, 1.0f);
            D_800E233C = 3.5f;
        } else if (D_800DE134 <= 0.0f) {
            D_800DDE20 = 3;
            func_80027674(2.0f);
        }
        break;
    case 'Spik':
    case 'BlkD':
    case 'Eatn':
        func_80073C9C(human, RANDOM_RANGE(0.7, 1.0) * sameMessage->amount.amount, 0, 1);
        break;
    case 'Sqsh':
        func_80073C9C(human, RANDOM_RANGE(0.7, 1.0) * ((10.0f + 20.0f * (D_80113100.difficulty - 1)) * D_80190068), 1, 1);
        break;
    case 'Swrl':
        func_800072C0(83, 4, RANDOM_RANGE(0.55, 0.55) * 0.25, 26000, 1);
        break;
    case 'Whit':
        D_800E2258 += D_80190068 * 1.85f;
        if (D_800E2258 > 0.9) {
            D_800E2258 = 0.9f;
        }
        break;
    case 'xJet':
        D_800E2298 = 10.0f;
        human->flags |= HUMAN_PACK_FAILS;
        vec3Set(place, 0.0f, -1.0f, 5.0f);
        mat4TransformPoint(place, place, human->matrix);
        func_80064A60(place, 0, 1, RANDOM() * 6.0f + 6.0, 0.5f, 10, 10, 10, 100, 1);
        func_800072C0(72, 6, RANDOM_RANGE(0.5, 1.5), 32000, 0);
        break;
    case 'OrAn':
        D_800DE124 = 2;
        func_8007CA98(human, 8, 5.0f, 10.0f);
        break;
    case 'Glad':
        if (human->start) {
            vec3Set(human->start->propPose.position, 31.0f, -34.0f, 126.0f);
            vec3Set(human->start->propPose.angles, 45.0f, 0.0f, 0.0f);
        }
        break;
    case 'shot': {
        int isTrooper;
        Actor *sender;

        if ((message->shot.hit.flags & 0x40) == 0) {
            strength = sameMessage->shot.hit.strength;
            sender = message->shot.hit.sender;
            isTrooper = 0;
            if (sender && sender->kind == 'Trop') {
                isTrooper = 1;
            }
            if (D_800D5B30 && isTrooper) {
                strength *= 5.0;
            } else {
                strength *= 0.7f + 0.4f * (D_80113100.difficulty - 1);
            }
            strength = strength - strength * 0.2;
            strength *= 0.7 + (1.0 - 0.7) * RANDOM();
            if (strength < 1.0f) {
                strength = 1.0f;
            }
            func_80073C9C(human, strength, 0, 1);
            D_8018F3D0[0] = message->shot.direction[0] * -1.0;
            D_8018F3D0[1] = message->shot.direction[1] * -1.0;
            D_8018F3D0[2] = message->shot.direction[2] * -1.0;
            D_800E2340 = 0.5f;
        }
        if (message->shot.hit.flags & 0x400) {
            vec3Copy(push, message->shot.direction);
            vec3Normalize(push);
            vec3Scale(push, 1.5f, push);
            push[2] = 1;
            func_80069D48(human, push);
            taken.kind = 'push';
            func_80026744(message->shot.hit.sender, &taken);
        }
        break;
    }
    case 'push':
        vec3Copy(push, message->shot.direction);
        vec3Normalize(push);
        vec3Scale(push, 1, push);
        func_80069D48(human, push);
        func_80073C9C(human, RANDOM_RANGE(0.7, 1.0) * sameMessage->amount.amount, 1, 1);
        break;
    case 'HDfo': {
        Actor *hitActor;
        float distance;         /* to a wall between the player and the thing, or 0 */
        Area *hitArea;

        item = message->pickup.item;
        taken.kind = 'Gotn';
        taken.human = human;
        if (item->subKind == 3) {
            human->start = (Prop *)item;
            break;
        }
        distance = func_80065DF0(item->matrix[3], human->look[3], human->area, &hitActor, &hitArea, 0.0f, 0);
        if (distance > 0.0) {
            break;
        }
        if (D_800E2320 > 0.0) {
            break;
        }
        switch (item->type) {
        case 2:
            if (human->health < D_800E2240) {
                func_80026744((Actor *)item, &taken);
                amount = item->amount;
                if (amount < 100.0f) {
                    if (amount < 15.0f) {
                        amount = BY_DIFFICULTY(5.0f, 10, 10);
                    } else {
                        amount = 20.0f;
                    }
                }
                amount = (int)amount;
                if (amount > 0.0) {
                    human->health += amount;
                } else {
                    func_80073C9C(human, -amount, 0, 1);
                }
                if (human->health > D_800E2240) {
                    human->health = D_800E2240;
                }
                if (amount > 99.0f) {
                    func_800BFFF0(text, D_800D47FC);
                } else {
                    func_800BFFF0(text, "~o~r%d %s", (int)amount, D_800D4064);
                }
                func_8006D960(text);
                func_800072C0(101, 4, 0.25f, 30000, 0);
            }
            break;
        case 3:
            func_80026744((Actor *)item, &taken);
            human->flags |= HUMAN_SHIELD;
            human->shieldTime = item->amount;
            func_800BFFF0(text, D_800D480C);
            func_8006D960(text);
            func_800072C0(65, 4, 0.2f, 30000, 0);
            break;
        case 4:
            func_80026744((Actor *)item, &taken);
            if (D_800E2330 < 999) {
                D_800E2330++;
            }
            D_800E224C = 1.0f;
            func_800BFFF0(text, D_800D47D8);
            func_8006D960(text);
            func_800072C0(57, 4, 0.25f, 30000, 0);
            break;
        case 21:
            D_8018F370++;
            func_80026744((Actor *)item, &taken);
            func_800BFFF0(text, D_800D47B4);
            func_8006D960(text);
            func_800072C0(57, 4, 0.25f, 30000, 0);
            break;
        case 5:
            if (item->target) {
                used = 'Mort';
                func_80026744(item->target, &used);
            }
            D_800E2250 = 1.0f;
            func_80026744((Actor *)item, &taken);
            human->flags |= HUMAN_PACK;
            human->fuel += item->amount;
            if (human->fuel > D_800E223C) {
                human->fuel = D_800E223C;
            }
            func_800BFFF0(text, D_800D4820);
            func_8006D960(text);
            func_800072C0(57, 4, 0.25f, 30000, 0);
            if (D_8013E4E6 == 14 && D_80113100.difficulty == 1) {
                func_80007870(30, 31, 3.0f, 13, D_800E280C[28]);
            }
            break;
        case 6:
            if (human->fuel < D_800E223C) {
                func_80026744((Actor *)item, &taken);
                human->fuel += item->amount;
                if (human->fuel > D_800E223C) {
                    human->fuel = D_800E223C;
                }
                if (human->fuel < 0) {
                    human->fuel = 0;
                }
                func_800072C0(20, 4, 0.25f, 30000, 0);
            }
            break;
        case 13:
            if (human->ammo[1] < AMMO_FULL) {
                func_80026744((Actor *)item, &taken);
                human->ammo[1] += 30.0f + -5.0f * (D_80113100.difficulty - 1);
                human->flags |= HUMAN_WEAPON_1;
                func_800BFFF0(text, D_800D482C);
                func_8006D960(text);
                func_800072C0(21, 4, 0.25f, 30000, 0);
                if (human->ammo[1] > AMMO_FULL) {
                    human->ammo[1] = AMMO_FULL;
                }
            }
            break;
        case 14:
            if (human->ammo[2] < AMMO_FULL) {
                func_80026744((Actor *)item, &taken);
                human->ammo[2] += 30.0f + -5.0f * (D_80113100.difficulty - 1);
                human->flags |= HUMAN_WEAPON_2;
                func_800BFFF0(text, D_800D47E8);
                func_8006D960(text);
                func_800072C0(21, 4, 0.25f, 30000, 0);
                if (human->ammo[2] > AMMO_FULL) {
                    human->ammo[2] = AMMO_FULL;
                }
            }
            break;
        case 15:
            if (human->ammo[3] < AMMO_FULL) {
                if (human->ammo[3] == 0.0f && D_800E22A4 == 0) {
                    D_800E22A4 = 1;
                    if (D_8013E4E6 == 4 && D_80113100.difficulty == 1) {
                        func_80007870(30, 31, 3.0f, 13, D_800E280C[27]);
                    }
                }
                func_80026744((Actor *)item, &taken);
                human->ammo[3] += BY_DIFFICULTY(5, 10, 5);
                human->flags |= HUMAN_WEAPON_3;
                func_800BFFF0(text, D_800D4840);
                func_8006D960(text);
                func_800072C0(21, 4, 0.25f, 30000, 0);
                if (human->ammo[3] > AMMO_FULL) {
                    human->ammo[3] = AMMO_FULL;
                }
            }
            break;
        case 16:
            if (human->ammo[4] < AMMO_FULL) {
                func_80026744((Actor *)item, &taken);
                human->ammo[4] += 5.0f + -1.0f * (D_80113100.difficulty - 1);
                human->flags |= HUMAN_WEAPON_4;
                func_800BFFF0(text, D_800D484C);
                func_8006D960(text);
                func_800072C0(21, 4, 0.25f, 30000, 0);
                if (human->ammo[4] > AMMO_FULL) {
                    human->ammo[4] = AMMO_FULL;
                }
            }
            break;
        case 17:
            if (human->ammo[5] < AMMO_FULL) {
                func_80026744((Actor *)item, &taken);
                human->ammo[5] += BY_DIFFICULTY(2, 1, 1);
                human->flags |= HUMAN_WEAPON_5;
                func_800072C0(21, 4, 0.25f, 30000, 0);
                func_800BFFF0(text, D_800D47C8);
                func_8006D960(text);
                if (human->ammo[5] > AMMO_FULL) {
                    human->ammo[5] = AMMO_FULL;
                }
            }
            break;
        case 8:
        case 9:
        case 10:
        case 11:
            switch (item->type) {
            case 8:
                human->flags |= HUMAN_KEY_1;
                break;
            case 9:
                human->flags |= HUMAN_KEY_2;
                break;
            case 10:
                human->flags |= HUMAN_UNK1000000;
                break;
            case 11:
                human->flags |= HUMAN_KEY_3;
                break;
            }
            func_80026744((Actor *)item, &taken);
            if (item->target) {
                used = 'Mort';
                func_80026744(item->target, &used);
            }
            func_800072C0(20, 4, 0.25f, 30000, 0);
            break;
        case 19:
            func_80026744((Actor *)item, &taken);
            D_800E2240 += item->amount;
            func_800BFFF0(text, D_800D47FC);
            func_8006D960(text);
            func_800072C0(100, 4, 0.125f, 30000, 0);
            break;
        case 20:
            func_80026744((Actor *)item, &taken);
            D_800E223C += item->amount;
            if (D_800E223C < 0) {
                D_800E223C = 0;
            }
            func_800072C0(65, 4, 0.25f, 30000, 0);
            break;
        }
        break;
    }
    case 'Hlth':
        D_8018F4C4 = message->boss.boss;
        D_8018F4BC = sameMessage->boss.health;
        D_8018F4C0 = 2.0f;
        break;
    case 'Paws':
        D_800E28D4 |= 0x11;
        D_800E224C = 1.0f;
        D_800E2250 = 1.0f;
        func_8006ECC4(human);
        break;
    }
}

/* guess: checkpoint save/restore state and cutscene camera sweep. PAL ends an object behind
 * func_8007CBD0, with 4 zero bytes in front of func_8007CD30 in info_actor.c. */

typedef struct CameraPath {
    Vec3 from;                  /* 0x00 */
    Vec3 to;                    /* 0x0C */
} CameraPath;

#define CAMERA_PATHS 12

short D_800E2944 = -1;          /* kind of the running path, or -1 */

/* The way of the camera for each kind. Kind 11 is empty until func_8007CA0C sets it. */
CameraPath D_800E2948[CAMERA_PATHS] = {
    { { -316.0f, -46.0f, 6.0f }, { -357.0f, 77.0f, 5.0f } },
    { { -444.0f, -332.0f, 42.0f }, { -429.0f, -564.0f, 15.0f } },
    { { -268.0f, 941.0f, 397.0f }, { -259.0f, 896.0f, 206.0f } },
    { { -2.0f, -7.0f, 9.0f }, { -9.0f, 7.0f, 6.0f } },
    { { -868.0f, -179.0f, 30.0f }, { -860.0f, -161.0f, 198.0f } },
    { { -20.0f, 42.0f, 11.0f }, { 34.0f, 78.0f, 11.0f } },
    { { -74.0f, 24.0f, 22.0f }, { 22.0f, -20.0f, 24.0f } },
    { { 122.0f, -52.0f, 38.0f }, { 123.0f, -10.0f, 10.0f } },
    { { 122.5f, 19.0f, 24.0f }, { 126.0f, 36.0f, 31.0f } },
    { { -303.0f, -334.0f, 21.0f }, { -303.0f, -334.0f, 21.0f } },
    { { 80.0f, 4.0f, 222.0f }, { 80.0f, 4.0f, 222.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};
/* the point that it looks at */
CameraPath D_800E2A68[CAMERA_PATHS] = {
    { { -174.0f, -218.0f, 6.0f }, { -351.0f, 98.0f, 6.0f } },
    { { -429.0f, -564.0f, 15.0f }, { -429.0f, -1000.0f, 55.0f } },
    { { -271.0f, 950.0f, 216.0f }, { -287.0f, 943.0f, 208.0f } },
    { { -7.0f, -2.0f, 1.0f }, { -7.0f, 11.0f, 6.0f } },
    { { -860.0f, -171.0f, 203.0f }, { -833.0f, -164.0f, 192.0f } },
    { { -33.0f, 23.0f, 11.0f }, { 38.0f, 73.0f, 11.0f } },
    { { -60.0f, 8.0f, 24.0f }, { -60.0f, 8.0f, 24.0f } },
    { { 128.0f, -35.0f, 5.0f }, { 123.0f, 7.0f, 10.0f } },
    { { 126.0f, 21.0f, 24.0f }, { 127.0f, 19.0f, 29.0f } },
    { { -292.0f, -293.0f, 6.0f }, { -292.0f, -293.0f, 6.0f } },
    { { 42.0f, 58.0f, 232.0f }, { 42.0f, 58.0f, 232.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};

void func_8007C52C(Human *human, const Vec3 refPos)
{
    Vec3 relPos;
    Dolly *dolly;
    int i;

    SUBTRACT3(relPos, human->matrix[3], refPos);
    dolly = (Dolly *)func_800265F0('Doly', 0);

    COPY3(D_8018F4D8.relPos, relPos);
    D_8018F4D8.transform = *(ActorTransform *)&human->pose;
    D_8018F4D8.bounds = *(ActorBounds *)&human->radius;
    D_8018F4D8.flags = human->flags;
    D_8018F4D8.unk6C = human->unk78;
    D_8018F4D8.unk70 = human->unk7C;
    D_8018F4D8.unk74 = human->unk80;
    D_8018F4D8.height = human->height;
    D_8018F4D8.thrustTime = human->thrustTime;
    D_8018F4D8.health = human->health;
    D_8018F4D8.weapon = human->weapon;
    D_8018F4D8.unkAA = human->unkBA;
    D_8018F4D8.fuel = human->fuel;
    for (i = 0; i < AMMO_KINDS; i++) {
        D_8018F4D8.ammo[i] = human->ammo[i];
    }
    D_8018F4D8.weaponTime = human->weaponTime;
    D_8018F4D8.unkCC = human->unkDC;
    D_8018F4D8.crouchTime = human->crouchTime;
    D_8018F4D8.shieldTime = human->shieldTime;
    D_8018F4D8.slowTime = human->slowTime;
    D_8018F4D8.unkDC = human->unkEC;
    COPY3(D_8018F4D8.angles, human->angles);
    COPY3(D_8018F4D8.velocity, human->velocity);
    COPY3(D_8018F4D8.spin, human->spin);
    COPY3(D_8018F4D8.headAngles, human->headAngles);
    COPY3(D_8018F4D8.bodyAngles, human->bodyAngles);
    COPY3(D_8018F4D8.lookAngles, human->lookAngles);
    mat4Copy(D_8018F4D8.look, human->look);
    mat4Copy(D_8018F4D8.aim, human->aim);
    mat4Copy(D_8018F4D8.rotation, human->rotation);
    mat4Copy(D_8018F4D8.drawn, human->drawn);
    D_8018F4D8.dollyTransform = dolly->transform;
    COPY3(D_8018F4D8.dollyGoal, dolly->goal);
    D_8018F4D8.nodeMask = func_80011970(human->model, 0);
    func_8000AFAC();
}

void func_8007C81C(Human *human, const Vec3 refPos)
{
    Vec3 pos;
    Vec3 delta;
    int i;

    pos[0] = refPos[0] + D_8018F4D8.relPos[0];
    pos[1] = refPos[1] + D_8018F4D8.relPos[1];
    pos[2] = refPos[2] + D_8018F4D8.relPos[2];
    SUBTRACT3(delta, pos, D_8018F4D8.transform.matrix[3]);
    func_800265F0('Doly', 0);

    human->flags = D_8018F4D8.flags;
    human->flags &= ~0x1;
    human->flags &= ~0x2;
    human->flags &= ~0x4;
    human->flags &= ~0x10;
    human->flags &= ~0x20;
    human->flags &= ~0x100;
    human->flags &= ~0x200;
    human->flags &= ~0x400;
    human->flags &= ~0x4000000;
    human->flags &= ~0x8000000;
    human->flags &= ~0x10000000;
    func_8006AB64(human, D_800E236C, 0.0f);
    human->health = D_8018F4D8.health;
    human->weapon = D_8018F4D8.weapon;
    human->unkBA = D_8018F4D8.unkAA;
    human->fuel = D_8018F4D8.fuel;
    for (i = 0; i < AMMO_KINDS; i++) {
        human->ammo[i] = D_8018F4D8.ammo[i];
    }
    human->shieldTime = D_8018F4D8.shieldTime;
    human->slowTime = D_8018F4D8.slowTime;
    func_8001193C(human->model, 0, D_8018F4D8.nodeMask, 0, 0);
    func_8006EF58(human, human->weapon);
}

void func_8007CA0C(Actor *actor, int kind, const Vec3 from, const Vec3 to, const Vec3 fromTarget,
                   const Vec3 toTarget)
{
    vec3Copy(D_800E2948[kind].from, from);
    vec3Copy(D_800E2948[kind].to, to);
    vec3Copy(D_800E2A68[kind].from, fromTarget);
    vec3Copy(D_800E2A68[kind].to, toTarget);
}

void func_8007CA98(Human *human, int kind, float time, float step)
{
    D_8018F750 = time;
    D_8018F754 = step;
    D_800E2944 = kind;
    func_80010F10(D_8018F758);
    COPY3(D_8018F758[3], D_800E2A68[D_800E2944].from);
    D_8018F2B8 = D_8018F758;
    D_8018F2C0[0] = 0.0f;
    D_8018F2C0[1] = 0.0f;
    D_8018F2C0[2] = 0.0f;
    COPY3(D_8018F2D0, D_800E2948[D_800E2944].from);
    D_8018F2DC = 0;
    D_800DF6E8 = time + step;
    COPY3(D_8018F2E0, human->pose.position);
    D_8018F2EC = human->pose.angles[0];
    func_80009998(9);
}

void func_8007CBD0(Actor *actor)
{
    float t;
    Vec3 delta;

    if (D_800DF6E8 <= 0.0f) {
        D_800E2944 = -1;
    }
    if (D_800E2944 >= 0) {
        t = (D_800DF6E8 - D_8018F754) / D_8018F750;
        if (t < 0.0f) {
            return;
        }
        t *= t;
        t = 1.0 - t;
        t *= t;
        SUBTRACT3(delta, D_800E2948[D_800E2944].to, D_800E2948[D_800E2944].from);
        vec3AddScaled(D_8018F2D0, D_800E2948[D_800E2944].from, t, delta);
        SUBTRACT3(delta, D_800E2A68[D_800E2944].to, D_800E2A68[D_800E2944].from);
        vec3AddScaled(D_8018F758[3], D_800E2A68[D_800E2944].from, t, delta);
    }
}
