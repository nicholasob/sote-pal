#ifndef SOTE_BOSS_H
#define SOTE_BOSS_H

#include "aim.h"
#include "motion.h"
#include "prop.h"
#include "shield.h"
#include "waypoint.h"

/* guess: the shared layout of an actor of kind 'Boss'. */
#define PART_COUNT 13

/* The records of aim.c */
#define TASK_COUNT 4
#define TASK_ACTIVE 0x8000
#define TASK_STOP_MASK 0x7FFF   /* keeps the bits below TASK_ACTIVE, not the same number as ~TASK_ACTIVE */
#define LOWEST_PRIORITY -0xFF

/* Task.kind, the place of the routine in gBossTaskHandlers */
#define TASK_NONE 0
#define TASK_TURN 1             /* turns to the target: values[0] is 0 for not at all, values[1] the degrees per call */
#define TASK_UNUSED 2
#define TASK_CHASE 3            /* the target becomes the goal */
#define TASK_WHILE_ALIVE 4      /* only reports work, no boss has it */
#define TASK_IDLE 5             /* does nothing */

#define TASK_MASK_ALL 0xFFFF    /* TaskList.mask */

typedef struct Task {
    float values[5];
    int kind;                   /* 0x14, TASK_NONE to TASK_IDLE */
    int priority;               /* 0x18 */
    int unk1C;
    float interval;             /* 0x20 */
    float last;                 /* 0x24, time of the last call */
    int flags;                  /* 0x28 */
} Task;

typedef struct TaskList {
    Task tasks[TASK_COUNT];
    unsigned short order[TASK_COUNT];   /* 0xB0 */
    int mask;                   /* 0xB8, only tasks with one of these flags run */
    int minPriority;            /* 0xBC */
    int total;                  /* 0xC0 */
    int limit;                  /* 0xC4 */
    float time;                 /* 0xC8 */
    Vec3 goal;                  /* 0xCC, pointRayUpdate uses goal through flatDistance as a PointRay */
    Vec3 toGoal;                /* 0xD8 */
    float goalRadius;           /* 0xE4, so near the goal is reached */
    float distance;             /* 0xE8, to the goal */
    float flatDistance;         /* the same without the height */
} TaskList;

typedef struct GunTimer {
    float time;                 /* 0x548, until the next shot */
    int step;                   /* 0x54C, in the table of times */
    int gun;                    /* 0x550, which weapon: *_GUN_* */
    float introTime;            /* 0x554, seconds since BOSS_STARTUP; 'IG88' also counts it, only 'load' reads it */
} GunTimer;

/* GunTimer.gun. The other bosses do not select weapons with this field. */
#define GLADIATOR_GUN_BEAM 0    /* a ray from the head that sweeps from side to side */
#define GLADIATOR_GUN_FLAME 1   /* alternates sides, as GLADIATOR_GUN_PULSE */
#define GLADIATOR_GUN_MISSILES 2 /* fires from both sides at once */
#define GLADIATOR_GUN_PULSE 3   /* like the pulse cannon of the player, but larger */
#define IG88_GUN_BLASTER 0
#define IG88_GUN_PULSE 1        /* like the pulse cannon of the player */
#define BOBA_GUN_BLASTER 0
#define BOBA_GUN_FLAME 1
#define BOBA_GUN_MISSILE 2
#define BOBA_GUN_EMPTY -1       /* the missile has left */

/*
 * Boss.state. The original holds these names in a table, see stateNames in bossSetState.
 * The notes come from the code. gCutsceneTime is above 0 while the camera shows the boss.
 */
enum BossState {
    BOSS_ACTIVE,                /* goes to its goal or its target */
    BOSS_ASLEEP,                /* until MESSAGE_START or MESSAGE_SHOW_BOSS, the ship also until MESSAGE_APPEAR */
    BOSS_CRASHING,              /* nothing leads here */
    BOSS_DYING,                 /* explodes or falls down */
    BOSS_DEAD,
    BOSS_FIRING,
    BOSS_HIT,                   /* flinches, only 'boba' and 'IG88' */
    BOSS_TURNING,               /* on the spot, 'ATST' and the first stage of 'glad' while they walk */
    BOSS_STANDING,
    BOSS_LIFTOFF,               /* the way up of a jump. 'slav' rises from the ground */
    BOSS_STARTUP,               /* the camera shows the boss before the fight */
    BOSS_ABOUT_TO_DIE,          /* the health is used up */
    BOSS_HOVER,                 /* 'boba' stays in the air */
    BOSS_LANDING,               /* the way down of a jump */
    BOSS_THINKING,              /* 'ATST' stands for some seconds and does not shoot */
    BOSS_VISIBLE,               /* 'slav' waits on the ground during 'boba''s intro, hidden when 'boba' lands */
    BOSS_RUNAWAY                /* 'IG88' runs to a waypoint far away */
};

/* Boss.stage of 'glad'. It gets full health again in each of the first three. */
#define GLADIATOR_STAGE_WALK 0  /* on its legs */
#define GLADIATOR_STAGE_HOVER 1 /* without the legs, flies after the player */
#define GLADIATOR_STAGE_HEAD 2  /* without the arms and most of the body, flies along the waypoints */
#define GLADIATOR_STAGE_GONE 3  /* the last explosion */
/* Boss.stage of 'load': the arm that hits next (first is left/-X, second is right/+X in model and shots) */
#define LOADER_STAGE_FIRST_ARM 0
#define LOADER_STAGE_SECOND_ARM 1

/*
 * Places in nodes, parts, partHealth and partActors, as far as the code uses them. The level data shows where the
 * parts are: the offsets of the part actors are along the axes of the boss, x to the right and z up from the floor.
 */
#define ATST_BOSS_PART_HEAD 0   /* 15 to 23 high. Its node shows while the head does not turn, see atstBossShowTurret */
#define ATST_BOSS_PART_HIP 1    /* guess: the name. 12 to 15 high, in the middle */
#define ATST_BOSS_PART_FRONT_GUN 2
#define ATST_BOSS_PART_LEFT_GUN 3
#define ATST_BOSS_PART_RIGHT_GUN 4
#define ATST_BOSS_PART_LEFT_LEG 5
#define ATST_BOSS_PART_RIGHT_LEG 6
#define ATST_BOSS_PART_TURRET 7 /* only a node, the head while it turns to the target */
#define GLADIATOR_PART_PELVIS 0 /* parent of legs (6, 7), body (1), and pelvis mesh (child 3, hidden in stage 2) */
#define GLADIATOR_PART_BODY 1   /* 18 high */
#define GLADIATOR_PART_ARM_1 2  /* arms beside the body; nodes and partActors are on opposite sides */
#define GLADIATOR_PART_ARM_2 3  /* as above */
#define GLADIATOR_PART_LEG_1 6  /* from the floor up to 14 */
#define GLADIATOR_PART_LEG_2 7
#define GLADIATOR_PART_HEAD 8   /* 23 high */
#define LOADER_PART_LIFT 0      /* rises when the arms begin to hit, see gLoaderDroidLiftStep */
#define LOADER_PART_SHOULDERS 1 /* upper torso carrying both arms */
#define LOADER_PART_FIRST_ARM 2 /* left (-X) in model and shots, and its four sections in 3 to 6 */
#define LOADER_PART_SECOND_ARM 7 /* right (+X) in model and shots, and its four sections in 8 to 11 */
#define LOADER_PART_WEAK_SPOT 12 /* can be hit only while part 0 is raised, and costs the most health */
#define SLAVE_ONE_PART_GUN 0    /* turns to the target */
#define SLAVE_ONE_PART_LEFT_WING 1 /* wings, 12 to the sides */
#define SLAVE_ONE_PART_RIGHT_WING 2 /* as above */
#define SLAVE_ONE_PART_BODY 3   /* guess: the name. Its shield spans 17 below to 10 above; node is the wing bar */
#define SLAVE_ONE_PART_ENGINE_1 4 /* three rear thruster nozzles */
#define SLAVE_ONE_PART_ENGINE_2 5 /* as above */
#define SLAVE_ONE_PART_ENGINE_3 6 /* as above */
#define SLAVE_ONE_PART_FLAME_1 7 /* translucent flame quads behind engines; view-angle scale is unused */
#define SLAVE_ONE_PART_FLAME_3 9 /* as above */

typedef struct Boss {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C */
    Area *area;                 /* 0x70 */
    Prop *home;                 /* 0x74, places the boss in the level. Its target gets MESSAGE_DEATH */
    int name;                   /* 0x78, BOSS_ATST to BOSS_SLAVE_ONE */
    Node *rootNode;             /* 0x7C, skeleton root node (above legs, body and head) */
    Motion motion;              /* 0x80 */
    float unk9C;                /* guess: x and z to rootAhead, set to 0 with it and never read */
    float rootAhead;            /* 0xA0, how far the clip has moved the skeleton root along y; 'ATST' walks by delta */
    float unkA4;
    float clipTime;             /* of the clip. 'ATST' may stop only near 18 and 36, 'glad' near 0 and 22 */
    float strideLength;
    Node *node;                 /* 0xB0 */
    Node *shadowNode;
    Vec3 shadow;                /* 0xB8 */
    Vec3 heading;               /* 0xC4 */
    Node *nodes[PART_COUNT];    /* 0xD0 */
    Mat4 parts[PART_COUNT];     /* 0x104 */
    Vec3 partAngles[PART_COUNT]; /* 0x444 */
    float partHealth[PART_COUNT]; /* 0x4E0 */
    Shield *partActors[PART_COUNT]; /* 0x514 */
    GunTimer shots;             /* 0x548 */
    Vec3 patrol[3];             /* 0x558 */
    float patrolRadius;         /* 0x57C */
    int patrolIndex;            /* 0x580 */
    int state;                  /* 0x584, BOSS_ACTIVE to BOSS_RUNAWAY, see bossSetState */
    int stage;                  /* 0x588, *_STAGE_* */
    int timer;                  /* 0x58C, frames */
    int firstArmPart;           /* the first section of the arm that moves in this step */
    float firstArmSpeed;        /* of the sections, units per frame */
    int sparkTime;              /* frames */
    int secondArmPart;
    float secondArmSpeed;
    float minX;                 /* 0x5A4, the room of the boss */
    float maxX;
    float minY;
    float maxY;                 /* 0x5B0 */
    float minZ;
    float maxZ;
    float floorHeight;          /* 0x5BC, above the floor */
    float moveSpeed;            /* 0x5C0, also in a jump */
    float health;               /* 0x5C4 */
    Aim aim;                    /* 0x5C8 */
    TaskList tasks;             /* 0x5F8 */
    ActionIndex action;         /* 0x6E8 */
    float minFacing;            /* 0x6F0, cosine: only a target at least this far ahead is seen and aimed at */
    float turnSpeed;            /* 0x6F4 */
    float flinchTime;           /* seconds until the next hit can lead to BOSS_HIT */
    char unk6FC[0xC];
    Vec3 sparkVelocities[4];    /* 0x708 */
    int sparks[4];              /* 0x738 */
    float damage;               /* 0x748, since the last frame */
    float cooldown;             /* 0x74C, seconds without damage. Only ever set to 0 */
    int firstArmStep;           /* frame of the blow, 0 to ARM_STEP_END */
    int secondArmStep;
    float firstArmTurn;         /* degrees up or down */
    float secondArmTurn;
    char unk760[0x10];
    Mat4 turret;                /* 0x770, the head of 'ATST' */
    int unk7B0;
    int waypointCount;          /* 0x7B4 */
    Waypoint *waypoints;        /* 0x7B8 */
    int nextWaypoint;           /* 0x7BC */
    int linkFlag;               /* 0x7C0, LINK_... of the way there */
    int waypoint;               /* 0x7C4, the one before */
} Boss;

/* A waypoint in the level data. Links count from 1, a negative one is a way to jump. */
typedef struct WaypointPlace {
    Vec3 position;
    short links[LINK_COUNT];    /* 0x0C */
} WaypointPlace;

#define TARGET_AREA(target) (((Boss *)(target))->area)  /* Human.area is also at 0x70 */

/* aim.c */
void taskListSort(TaskList *list);
void taskListReset(TaskList *list);
void taskListRun(Boss *boss, TaskList *list, float elapsed);

#define ACTION_DONE 5           /* guess: what an action routine returns when it had something to do */

/* boss.c */
void bossTurnToTarget(Boss *boss, Mat4 m);
void func_8003DDF4(void);
void bossShoot(Mat4 m, const Vec3 offset, Area *area, float time, float speed, float length,
               float strength, unsigned int flags, Actor *owner);
void bossJumpSetArc(float duration, float from, float to, float top);
void bossJumpStep(Boss *boss);
int bossSeesTarget(Boss *boss, int other);
void pointDropToGround(Vec3 point, float *drop, float height);
int bossTaskTurn(Boss *boss, const Task *task);
int bossTaskUnused(Boss *boss, const Task *task);
int bossTaskChase(Boss *boss, const Task *task);
int bossTaskWhileAlive(Boss *boss, const Task *task);
int bossTaskPatrol(Boss *boss, const Task *task);
int bossTaskIdle(Boss *boss, const Task *task);
void loaderDroidResetArms(Boss *boss);
void loaderDroidMoveArm(Boss *boss, int *step, int *part, float *speed, int arm, float angle);
void atstBossTurnTurret(Boss *boss);
int waypointFindVisible(const Waypoint *points, const Vec3 to, Area *area, const Nearest *nearest);
int bossNextWaypoint(Boss *boss, const Waypoint *points, int count, int *flag);
void waypointsFromLevel(Waypoint *points, const WaypointPlace *places, int count);
int bossNextWaypointFromCurrent(Boss *boss, int *flag);
void cutsceneAimAtPlayer(void);

/* The camera while it shows a boss, or follows a path. gCutsceneTime counts how long. */
extern float (*gCutsceneViewTarget)[4]; /* the matrix that it looks at */
extern Vec3 gCutsceneViewOffset;        /* offset from there */
extern Vec3 gCutsceneViewPosition;      /* where it is */
extern Vec3 gCutscenePlayerPosition;
extern float gCutscenePlayerHeading;
extern Boss *gCutsceneViewBoss; /* the boss that the camera shows, or 0 */

#endif
