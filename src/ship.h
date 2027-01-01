#ifndef SOTE_SHIP_H
#define SOTE_SHIP_H

#include "actor_message.h"
#include "area.h"
#include "ship_turret.h"

/* In the asteroid field and on the way to the Skyhook there are no areas. The ship follows a path
 * and the player aims the turret. Over the Skyhook there are areas and the player steers the ship. */
#define IS_TURRET_LEVEL (gAreas == 0)
#define IS_FREE_FLIGHT (gAreas != 0)

/* The Outrider, the ship of the player in space, an actor of the kind 'Stft'. */

typedef struct Ship {
    int kind;                   /* 0x00, KIND_SHIP */
    short id;                   /* 0x04 */
    short actorFlags;           /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;            /* 0x64 */
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C */
    int isPlayer;               /* 0x70 */
    char unk74[0x28];
    float speed;                /* 0x9C */
    float unkA0;                /* 0xA0 */
    float accel;                /* 0xA4 */
    float decel;                /* 0xA8 */
    unsigned int flags;         /* 0xAC, SHIP_RIDES_TURRET */
    int unkB0;                  /* 0xB0 */
    Node *bodyNode;             /* 0xB4, the model seen from outside, hidden for CAMERA_EYES */
    Node *parts[4];             /* 0xB8, 0 rear engine glow; 1 upper and 2 lower gun turrets (turn with turret aim) */
    short partAngles[4];        /* 0xC8, of part 0: its size in thousandths, of 1 and 2: an angle */
    char unkD0[0x104];
    Node *shadow;               /* 0x1D4, guess: hidden and shown with bodyNode */
    Node *starDestroyer;        /* 0x1D8, the Star Destroyer on Skyhook Battle, shown at start, hidden at end */
    Node *tunnelParts[12];      /* 0x1DC, Skyhook core/towers (0..3) and arm tunnels (4..11), see shipUpdateTunnels */
    char unk20C[0xC];
    float rollKick;             /* 0x218, added to the roll by a hit, fades */
    float pitchKick;            /* 0x21C, the same for the pitch */
    ShipTurret *turret;         /* 0x220, null on the Skyhook */
    Area *area;                 /* 0x224 */
    float blasterCooldown;      /* 0x228 */
    float missileCooldown;      /* 0x22C */
    int state;                  /* 0x230, SHIP_FLIES to SHIP_GONE */
    float stateTime;            /* 0x234, seconds in this state. Only SHIP_FLIES, SHIP_FALLS and SHIP_EXPLODES count */
    int fallDuration;           /* 0x238, seconds of SHIP_FALLS */
    int unk23C;                 /* 0x23C */
    int health;                 /* 0x240, 500 at most */
    Vec3 boundsCenter;          /* 0x244, the center of the flight area */
    float boundsRadius;         /* 0x250, its radius, beyond it the ship is SHIP_TOO_FAR */
} Ship;

/* Ship.state. 1 and 4 have no name, shipSetState does nothing for them and nothing tests them. */
#define SHIP_FLIES 0
#define SHIP_TOO_FAR 2          /* beyond boundsRadius and turned away: the display blinks a warning */
#define SHIP_UNARMED 3          /* as SHIP_FLIES, but the guns do not fire. Nothing in the code sets it */
#define SHIP_FALLS 5            /* destroyed: tumbles for fallDuration s on a path, explodes at once over the Skyhook */
#define SHIP_EXPLODES 6         /* a life is lost; 3.3 seconds later the player starts again */
#define SHIP_GONE 7             /* moved far away, neither updated nor drawn */

/* Ship.flags */
#define SHIP_RIDES_TURRET 1     /* takes the matrix of its turret, which follows the path */

/* The flight code and the display share this list. */
#define SHIP_RADAR_LIMIT 32

extern RadarEntry gShipRadarTargets[SHIP_RADAR_LIMIT];
extern int gShipRadarCount;     /* number of radar targets */

/* gShipCraft. A cheat lets the player fly another craft over the Skyhook. */
#define CRAFT_OUTRIDER 0
#define CRAFT_XWING 1           /* four guns that fire in pairs, at the ends of the wings */
#define CRAFT_TIE 2             /* fires with the sound of the TIE fighters and has no missiles */
#define CRAFT_COUNT 3

/* gShipTargetKind and the targetKind of MESSAGE_TARGET_HEALTH: the Skyhook target last hit */
#define HIT_TURRET 0
#define HIT_CORE 1              /* a part of the reactor core */
#define HIT_STAR_DESTROYER 100  /* by MESSAGE_STAR_DESTROYER_HIT */

/* MESSAGE_TARGET_HEALTH, sent to the ship by what it has hit, for its display */
typedef struct TargetHealthMessage {
    int kind;                   /* 0x00 */
    int targetKind;             /* 0x04, HIT_TURRET or HIT_CORE */
    int maxHealth;              /* 0x08 */
    float *health;              /* 0x0C */
} TargetHealthMessage;

extern short gMissilesLeft;     /* missiles left */
extern float gMissilesShownTime;    /* time left for the display of the missiles */
extern short gShipCraft;
extern int gShipInSkyhook;
extern int gShipInvincible;
extern float gShipMuzzleFlash;
extern float gSkyhookExplosionTime;

void shipUpdate(Ship *ship);
void shipSteer(Ship *ship);
void shipUpdateTunnels(Ship *ship);
void shipUpdateLate(Ship *ship);
void shipDraw(Ship *ship);
void shipReceive(Ship *ship, void *message, void *sameMessage);

int shipIsActive(void);
void shipUpdateEnding(Ship *ship, int start);
void shipFinishIntro(Ship *ship);
void shipSetupView(Ship *ship, int useShipNear);
void shipDrawDisplay(Ship *ship, int outside);
void shipUpdateDisplay(Ship *ship);
void shipSetState(Ship *ship, int state);
void shipFireWeapon(Ship *ship, int weapon);
void shipResetBounds(Ship *ship);

#endif
