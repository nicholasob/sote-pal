#ifndef SOTE_SPEEDER_H
#define SOTE_SPEEDER_H

#include "actor_message.h"
#include "atat.h"
#include "path.h"

/* Indices into Speeder.flaps, flapAngles and flapPlaces. */
#define SPEEDER_FLAP_RIGHT_BANK 0
#define SPEEDER_FLAP_LEFT_BANK 1
#define SPEEDER_FLAP_RIGHT_BRAKE 2
#define SPEEDER_FLAP_LEFT_BRAKE 3
#define SPEEDER_FLAP_COUNT 4

/*
 * Snowspeeders on Hoth, actors of the kind 'Spdr'. Index 0 is flown by the player;
 * indices 1..3 are AI wingmen.
 */
typedef struct Speeder {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    int isPlayer;               /* 0x70 */
    PathFollower follower;      /* 0x74, flight path for AI wingmen */
    float speed;                /* 0x9C */
    int unkA0;                  /* 0xA0, 150.0f in Hoth level data, unread */
    float faster;               /* 0xA4, max speed increase per frame, without effect: see speederUpdateLate */
    float slower;               /* 0xA8, max speed decrease per frame, without effect too */
    float height;               /* 0xAC, height above terrain */
    Node *node;                 /* 0xB0 */
    Node *flaps[SPEEDER_FLAP_COUNT];        /* 0xB4, or 0 */
    short flapAngles[SPEEDER_FLAP_COUNT];   /* 0xC4 */
    Mat4 flapPlaces[SPEEDER_FLAP_COUNT];    /* 0xCC, relative to the speeder */
    Node *flatNode;             /* 0x1CC, or 0. Hangs in shadow, turned like the speeder and stretched */
    Node *shadow;               /* 0x1D0, lies on the ground along its slope */
    void *scroll;               /* 0x1D4, or 0. See textureScroll */
    char unk1D8[8];
    float turnPush;             /* 0x1E0, roll kick from a laser hit */
    float risePush;             /* 0x1E4, pitch kick from a laser hit */
    Actor *goalActor;           /* 0x1E8, AT-AT walker orbited by an AI wingman, or 0 */
    float fireTime;             /* 0x1EC, cooldown until the next shot */
    int state;                  /* 0x1F0, SPEEDER_FLY to SPEEDER_OUTRO */
    float time;                 /* 0x1F4, seconds in this state. Stops in SPEEDER_TOO_FAR, goes on in SPEEDER_OUTRO */
    int duration;               /* 0x1F8, duration in seconds of SPEEDER_FALL or SPEEDER_BREAK */
    int sparkTime;              /* 0x1FC, frame counter for sparksShow during SPEEDER_BREAK */
    int unk200;
    float health;               /* 0x204 */
    Vec3 goal;                  /* 0x208, battle-area center (or stage exit point during outro) */
    float goalDistance;         /* 0x214, battle-area radius (1300.0f, or 50.0f during outro) */
    struct SpawnGroup **stages; /* 0x218, null-terminated list of SpawnGroup lists, one per Hoth stage */
    Vec3 sparkVelocities[4];    /* 0x21C */
    int sparks[4];              /* 0x24C */
} Speeder;

/* Speeder.state. State 1 has no name; speederSetState does nothing for it and nothing tests it. */
#define SPEEDER_FLY 0           /* normal flight; player steers or AI follows path */
#define SPEEDER_TOO_FAR 2       /* beyond goalDistance and facing away: blinks "Return to Battle!" and turns back */
#define SPEEDER_UNK3 3          /* never set: flies straight without steering, altitude limits or firing */
#define SPEEDER_BREAK 4         /* explodes in place with sparks and smoke before SPEEDER_GONE */
#define SPEEDER_FALL 5          /* shot down: spirals out of control trailing fire and smoke */
#define SPEEDER_GONE 6          /* destroyed: loses a life or wingman; player fades to white and respawns */
#define SPEEDER_OFF 7           /* never set: parked off-map at (-5000, -5000, -5000), no update, hidden */
#define SPEEDER_OUTRO 8         /* stage-clear fly-away autopilot; levels pitch and forces external view */

/* Stages of the Battle of Hoth (gSpeederStage). */
#define HOTH_STAGE_PROBES 0     /* Stage One: four Probe Droids */
#define HOTH_STAGE_ATSTS 1      /* Stage Two: AT-STs and Probe Droids */
#define HOTH_STAGE_ATAT 2       /* Stage Three: one AT-AT with AT-ST and Probe Droid escort */
#define HOTH_STAGE_FINAL 3      /* Stage Four: two AT-ATs, AT-STs and Probe Droids; Shield Generator falls */
#define HOTH_STAGE_COUNT 4

/* Values of gSpeederCameraMode. */
#define SPEEDER_CAM_EXTERNAL 0  /* detached CAMERA_WATCH: intro/outro, crash orbit or stationary flyby */
#define SPEEDER_CAM_CHASE 1     /* chase camera (CAMERA_NEAR) behind the speeder */
#define SPEEDER_CAM_COCKPIT 2   /* first-person cockpit view (CAMERA_EYES) */
#define SPEEDER_CAM_TARGET 3    /* CAMERA_WATCH looks past the speeder to gCableAtat or the goal */

#define CABLE_CORNERS 4
#define CABLE_POINTS (1 + 2 * CABLE_CORNERS) /* first contact and two full turns around the legs */
#define PINGS 16

/* The tow cable */
extern int gCableAttached;          /* nonzero while the cable is attached to gCableAtat */
extern Atat *gCableAtat;            /* the nearest AT-AT on the radar while it stands, also the one on the cable */
extern short gCablePointCount;      /* number of wrapped leg-corner anchor points in gCablePoints */
extern short gCableCorner;          /* index (0 to 3) of the last AT-AT leg corner touched by the cable */
extern short gCableWrapDirection;   /* wrap direction around the legs: 1, -1, or 0 until established */
extern float gCableDropTime;        /* seconds left while a detached cable falls before disappearing */
extern float gCableProgress;        /* launch extension of the tow cable from 0.0 to 1.0 */
extern Vec3 gCableCorners[CABLE_CORNERS]; /* leg-corner offsets around an AT-AT, counter-clockwise */

extern Speeder *gSpeeders;              /* array of 'Spdr' actors; index 0 is the player */
extern int gSpeederRadarCount;          /* number of entries in gSpeederRadarEntries */
extern RadarEntry gSpeederRadarEntries[PINGS];
extern Actor *gSpeederLastHitTarget;    /* enemy actor shown on the target name/health readout */
extern Actor *gSpeederHitTarget;        /* enemy actor reported hit this frame by MESSAGE_HURT */
extern int gSpeedersLeft;               /* remaining friendly speeders (player plus wingmen) */
extern int gEnemiesLeft;                /* enemies left in the current Hoth stage */
extern float gCableTextTime;            /* seconds left for the tow-cable status message */
extern int gCableTextSprite;            /* overlay entry for the tow-cable status message */
extern int gCablesLeft;                 /* tow cables remaining (-1 unlimited on Easy) */
extern int gSpeederInvincible;          /* bit 0 toggles the invincibility cheat via speederToggleInvincible */
extern Pose gSpeederStartPoses[][4];    /* starting poses of the four speeders for each stage */
extern float gCableTripTextTime;        /* seconds left showing "Challenge Point Awarded" after a trip */

extern float gSpeederOutroTime;         /* elapsed stage-clear outro time in seconds (counts up to 6 or 12) */
extern float gSpeederFriendTextTime;    /* seconds left for the friendly-fire warning text */
extern int gSpeederFriendText;          /* active friendly-fire warning overlay entry */
extern int gSpeederFriendTextIndex;     /* next index (0 to 2) into gSpeederFriendTexts */
extern float gSpeederFlybyTime;         /* seconds left in Stage One's opening flyby camera */

/* The watch camera (CAMERA_WATCH) that orbits or holds a fixed position looking at an actor. */
extern float gSpeederCameraAngle;       /* orbit azimuth in degrees */
extern float gSpeederCameraDistance;    /* orbit radius, or < 0 to hold fixed at gSpeederCameraPlace */
extern float gSpeederCameraHeight;      /* vertical offset */
extern float gSpeederCameraSpin;        /* orbit angular speed in degrees per second */
extern float gSpeederCameraDelay;       /* seconds to wait before moving */
extern int gSpeederCameraActive;        /* nonzero while speederUpdateCamera updates CAMERA_WATCH */
extern int gSpeederCameraMode;          /* SPEEDER_CAM_* */
extern int gSpeederStage;               /* current Hoth battle stage (HOTH_STAGE_*) */
extern float gSpeederIntroTime;         /* seconds left in the stage intro camera and title */
extern int gSpeederTitleY;              /* screen Y of the stage title. The pilot is 16 pixels below it */
extern Vec3 gSpeederCameraPlace;        /* fixed world position when gSpeederCameraDistance < 0 */
extern Mat4 gSpeederCameraSubject;
extern Actor *gSpeederCameraTarget;     /* actor the watch camera looks at */
extern Vec3 gSpeederCameraOffset;       /* look-at offset relative to gSpeederCameraTarget */
extern Mat4 gSpeederCameraLookAt;

extern int gSpeederTurnSide;        /* autopilot turn direction: 1 right, -1 left */
extern Vec3 gSpeederGoalDirection;  /* unit vector from the speeder to speeder->goal */
extern float gSpeederGoalDistance;  /* distance from the speeder to speeder->goal */
extern float gSpeederGoalSide;      /* horizontal cross term toward goal, positive on the right */
extern float gSpeederGoalFacing;    /* cosine of the angle between heading and goal */
extern float gDisplayBlinkTime;
extern float gDisplayTargetTime;
extern float gLowShieldBeepTime;

void cableRelease(void);
void cableTripAtat(void);
void cableWrapCorner(Speeder *speeder, int direction);
void cableFindAtat(Speeder *speeder);
void cableAttach(Speeder *speeder);
int cableCanAttach(Speeder *speeder);
void cableFire(Speeder *speeder);
void cableUpdate(Speeder *speeder);
void speederUpdateCamera(Speeder *speeder);
void speederAimIntroCamera(Speeder *speeder);
void speederResetChaser(Speeder *speeder);
void speederDrawDisplay(Speeder *speeder, int hidden);
void speederUpdateDisplay(Speeder *speeder);

void speederFire(Speeder *speeder);
void speederSetStageCenter(Speeder *speeder);
int speederCheckStageClear(Speeder *speeder);
int speederResetState(Speeder *speeder);
void speederUpdate(Speeder *speeder);
void speederUpdateLate(Speeder *speeder);
void speederDraw(Speeder *speeder);
void speederReceive(Speeder *speeder, void *message, void *sameMessage);
void speederSetState(Speeder *speeder, int state);
void speederStartStage(Speeder *speeder, int stage);
void speederToggleInvincible(int id, int on);

#endif
