#ifndef SOTE_BIKE_H
#define SOTE_BIKE_H

#include "actor.h"
#include "area.h"
#include "level_state.h"
#include "motion.h"

/*
 * Swoop-bike actors ('Bike'): id 0 is the player, ids 1..10 are the swoop gang.
 * Bike 1 is the last of the gang and paces the player. Bikes 2..10 start with BIKE_GLUED: each stays ahead of the bike
 * with the number before its own, until that one crashes and sends MESSAGE_UNGLUE.
 */
typedef struct Bike {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04, 0 is the player, 1..10 are the swoop gang */
    short actorFlags;           /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float bounds[4];            /* 0x60, as in Actor */
    float speed;                /* 0x70, player throttle speed, or PathFollower.speed for gang bikes */
    char pathData[0x24];        /* 0x74, remaining fields of PathFollower (0x70..0x97) for gang bikes */
    Pose shown;                 /* 0x98, player pose before the current frame's move */
    Pose eye;                   /* 0xB0, CAMERA_EYES subject pose */
    Pose farEye;                /* 0xC8, CAMERA_AROUND subject pose */
    unsigned int flags;         /* 0xE0, BIKE_* */
    Area *area;                 /* 0xE4, current area of the track */
    float forwardSpeed;         /* 0xE8, signed forward speed in units/s (speed * 280) */
    char unkEC[8];
    float sway;                 /* 0xF4, gang-bike sway amplitude, from bumps at its front or middle */
    Node *node;                 /* 0xF8 */
    Node *flatNode;             /* 0xFC, turned like the bike and stretched by the slope. 0 in the race */
    Node *shadow;               /* 0x100, lies on the ground along its slope. 0 in the race */
    Node *rider;                /* 0x104, rider model node, hidden in CAMERA_EYES */
    float unk108;               /* 0x108, gang timer reset randomly every 0.3..0.6 s, never read */
    int unk10C;                 /* 0x10C */
    struct Bike *gluedTo;       /* 0x110, the gang bike right behind this one; its crash frees this one */
    float glueStep;             /* 0x114, spline segments ahead of gluedTo while BIKE_GLUED, twice that if it is free */
    float wobble;               /* 0x118, gang-bike wobble amplitude, from bumps at its rear */
    int state;                  /* 0x11C, BIKE_RIDES..BIKE_GONE */
    float time;                 /* 0x120, seconds in BIKE_CRASHES, where it starts at 0.5, or in BIKE_GONE */
    float duration;             /* 0x124, BIKE_CRASHES ends when time reaches it */
    int health;                 /* 0x128, set to 100 on respawn; zeroed on gang wall hit */
    Motion motion;              /* 0x12C, rider animation ('Bike' clip) */
} Bike;

/* Bits of Bike.flags */
#define BIKE_PLAYER 1
#define BIKE_GLUED 2            /* gang bike chained ahead of gluedTo until gluedTo crashes */
#define BIKE_SPINS_OUT 4        /* gang bike leaves the path and spins out before crashing */

/* An unglued rider starts at this speed and never slows below it while pacing the player. */
#define GANG_MIN_SPEED BY_DIFFICULTY(0.03, 0.08, 0.11)

/* Values of Bike.state */
#define BIKE_RIDES 0
#define BIKE_CRASHES 4
#define BIKE_UNK5 5             /* unused state: resets duration, no button for bank or wheelie counts */
#define BIKE_GONE 6             /* hidden on the track and on the map */

/* Values of gBikeHintState: Leebo's race messages and the post-loss restart delay. */
#define HINT_START 0            /* queues the opening delay */
#define HINT_START_WAIT 1       /* waits 4 s, then shows gTextStopGang */
#define HINT_IDLE 5             /* set on respawn: skips opening hint and re-arms HINT_CLOSE */
#define HINT_CLOSE 10           /* gang past 90%: shows gTextGangNearLuke */
#define HINT_LOST 20            /* gang reached Luke: shows gTextLukeLost */
#define HINT_LOST_WAIT 21       /* waits 5 s, then loses a life and restarts or ends */
#define HINT_WON 29             /* all gang bikes down: queues 2 s delay */
#define HINT_WON_WAIT 30        /* waits 2 s, then shows gTextGangBeaten */

/* What bikeUpdateLate sends to the clip actor 'sdck'. */
typedef struct BikeMessage {
    int kind;                   /* MESSAGE_SET_CLIP_SPEED */
    int name;
    float value;
} BikeMessage;

/* bike.c */
extern Pose gBikeRespawnPose;   /* where the player last changed place on the map, restored on respawn */

void bikeUpdateCheckpoint(Bike *bike);
void bikeSetState(Bike *bike, int state);
void bikeTeleportToNextCheckpoint(Bike *bike);
float bikeGetProgress(Bike *bike);
void bikeUpdateDisplay(Bike *player);
void bikeShowMessage(const char *text);
void bikeUpdateLate(Bike *bike);
void bikeDraw(Bike *bike);
void bikeReceive(Actor *actor, void *message, void *sameMessage);

/* bike_gang.c */
void bikeUpdateGang(Bike *bike);

/* bike_state.c, where the comments are */
extern float gBikeRespawnFade;  /* seconds left of the black screen fade-in after respawning */
extern int gBikeHintState;      /* HINT_* state for Leebo's race messages and post-loss delay */
extern int gGangArrived;        /* nonzero once a gang bike reaches the end before being stopped */
extern float gBikeCrashFlash;
extern float gBikeHintTime;
extern short gBikeAccelerateDelay;
extern short gBikeBrakeDelay;
extern float gBikeImpactTime;
extern float gBikeKick;
extern float gBikeImpactBank;
extern float gBikeStallTime;
extern int gBikeKickLocked;
extern float gBikeClipStartTime;
extern float gBikeClipTargetTime;
extern float gBikeClipBlend;
extern float gGangSwayPhases[2];
extern float gGangYawOffset;
extern float gGangLastYawOffset;
extern float gGangSideOffset;
extern float gGangLastSideOffset;
extern float gGangBankOffset;
extern float gGangLastBankOffset;
extern float gGangBumpTime;
extern float gBikeAirTime;
extern float gGangSpinoutTime;
extern Pose gBikeCheckpoints[10];
extern short gBikeCheckpoint;

#endif
