#include "actor_kinds.h"
#include "angles.h"
#include "asteroid.h"
#include "camera.h"
#include "control_layout.h"
#include "display_work.h"
#include "frame_time.h"
#include "human_camera.h"
#include "impact.h"
#include "level.h"
#include "lighting.h"
#include "menu.h"
#include "message_kinds.h"
#include "missile.h"
#include "numbers.h"
#include "options.h"
#include "overlay.h"
#include "particle_spawn.h"
#include "render.h"
#include "render_nodes.h"
#include "scene.h"
#include "ship.h"
#include "shot.h"
#include "speeder.h"
#include "texts.h"
#include "tie_flight.h"
#include "trace.h"
#include "transform.h"
#include "view_setup.h"
#include "libc/print.h"

/*
 * The Outrider, the ship of the player in space ('Stft'): in the levels where it follows a path and the player
 * only turns its gun (gAreas is null, see ship_turret.c), and over the Skyhook, where the player flies it.
 * guess: one source file from shipIsActive to shipReceive. The storage leaves
 * shipUpdateEnding as the only other start of an object. No direct reference was found to the 16 bytes at
 * 0x8018FF68 or the three floats at 0x800E3024. See docs/facts.md for alternative layouts.
 */

#define SPAWN(message) ((SpawnMessage *)(message))

/* What the warning on the display is about, see gShipWarningKind */
#define WARNING_ASTEROID 'Astr'
#define WARNING_TURRET 'Turr'
#define WARNING_BOMB 'TBmb'

#define SHIP_BLASTER 'blas'
#define SHIP_MISSILE 'misl'

/* gShipMessageStep: which mission message comes next. Each one leads to the next number, and after 3, 10, 20 and 30
 * there is none. All but the first wait for gShipMessageDelay, which the first and the second set. */
#define BRIEF_NONE 0
#define BRIEF_START 1               /* set when the level begins */
#define BRIEF_SECOND 2
#define BRIEF_THIRD 3               /* over the Skyhook only */
#define BRIEF_TURRETS_GONE 10       /* the last turret of the Skyhook is lost: destroy the power core */
#define BRIEF_CORES_GONE 20         /* the last core is lost: get out */
#define BRIEF_STATION_EXPLODES 30   /* 14 seconds into the explosion */

#define RADAR_RADIUS_SQUARED 400.0f         /* 20 pixels from the center of the radar */
#define RADAR_RANGE_SQUARED 400.0f          /* 2000 world units, scaled by 0.01 before squaring */
#define RADAR_PING_RANGE_SQUARED 9000000.0  /* 3000 world units over the Skyhook */

/*
 * Entries of the overlay (see overlay.c) that this file places. The cockpit struts (0x14..0x17) and console
 * (0x18) are shown only while the model of the ship is hidden, and the struts light up when the blasters fire.
 */
#define ENTRY_AIM 0                 /* crosshair: centered over the Skyhook, or on the target in turret levels */
#define ENTRY_LOCK_RIGHT_TOP 1      /* the four corners around the target */
#define ENTRY_LOCK_LEFT_TOP 2
#define ENTRY_LOCK_RIGHT_BOTTOM 3
#define ENTRY_LOCK_LEFT_BOTTOM 4
#define ENTRY_TOO_FAR 0xD           /* blinks in SHIP_TOO_FAR (no sprite or text is loaded here in ship levels) */
#define ENTRY_COCKPIT_LEFT 0x14
#define ENTRY_COCKPIT_RIGHT 0x15
#define ENTRY_COCKPIT_LOWER_LEFT 0x16   /* these two in turret levels */
#define ENTRY_COCKPIT_LOWER_RIGHT 0x17
#define ENTRY_COCKPIT_BOTTOM 0x18   /* cockpit dashboard console, only over the Skyhook */
#define ENTRY_HEALTH 0x19           /* from green to red with the health of the ship */
#define ENTRY_RADAR 0x1A
#define ENTRY_ARROW_LEFT 0x1B       /* where the nearest enemy is, when all are behind the camera */
#define ENTRY_ARROW_RIGHT 0x1C
#define ENTRY_CHALLENGE 0x22        /* the text when a challenge point is found */
#define ENTRY_TARGET_STAR_VIPER 0x23    /* the next five: a picture of the target with its name */
#define ENTRY_TARGET_XWING 0x24
#define ENTRY_TARGET_TIE_FIGHTER 0x25
#define ENTRY_TARGET_TURRET 0x26        /* of the Skyhook: a KIND_PROBE more than 500 from its axis */
#define ENTRY_TARGET_CORE_OR_BOMBER 0x27 /* the reactor of the Skyhook, or a TIE bomber among the asteroids */
#define ENTRY_BLIPS 0x28            /* eight entries, radar blips (orange for enemies, blue for RADAR_ALLY) */
#define ENTRY_LIVES_TEXT 0x32
#define ENTRY_MISSILES 0x33         /* missiles left or loading, or the bonus life */
#define ENTRY_LINE_1 0x34           /* fighters left or destroyed, or the name of the Skyhook target last hit */
#define ENTRY_LINE_2 0x35           /* the bombers left, or the health of the target */
#define ENTRY_WARNING 0x36

typedef struct WarningMessage {
    int kind;                   /* 0x00 */
    int source;                 /* 0x04 */
    float distSq;               /* 0x08, squared */
} WarningMessage;

extern char gTextBonusLife[];           /* "~cBonus Life" */
extern char gTextMissiles[];            /* "~cMissiles:" */
extern char gTextAsteroidWarning[];     /* "~o~cAsteroid Collision Warning" */
extern char gTextDestroyed[];           /* "~o~cDESTROYED" */
extern char gTextFightersDestroyed[];   /* "~o~cFighters Destroyed:" */
extern char gTextIncomingBomb[];        /* "~o~cIncoming Bomb!" */
extern char gTextMissilesLoading[];     /* "~o~cMissiles Loading" */
extern char gTextReactorCore[];         /* "~o~cReactor Core" */
extern char gTextStarDestroyer[];       /* "~o~cStar Destroyer" */
extern char gTextTieBombers[];          /* "~o~cTIE Bombers:" */
extern char gTextTieFighters[];         /* "~o~cTIE Fighters:" */
extern char gTextTurretWarning[];       /* "~o~cTurret Range Warning" */
extern char gTextTurret[];              /* "~o~cTurret" */
extern char gTextDestroyStationTurrets[];
extern char gTextFlyToSkyhook[];
extern char gTextAvoidAsteroids[];
extern char gTextGetOutOfHere[];
extern char gTextReachedSkyhook[];
extern char gTextFightOffTies[];
extern char gTextDestroyPowerCore[];
extern char gTextEmpireAttacks[];
extern char gTextWhereIsDash[];

/*
 * Initialized globals of the ship: display, combat, cameras and the course of the level (0x800E2F80..0x800E300B).
 * The initialized statics of the functions follow in the order of the functions.
 * The comments name other files that use a variable.
 */
float gBombWarningTime = 0.0f;      /* time left of the bomb warning, set by MESSAGE_BOMB_NEAR */
short gCameraButtonDelay = 0;       /* frames after the release until the camera button counts again, also in bike.c */
float gShipTitleTime = -1.0f;       /* timer set to 4 seconds on MESSAGE_SHOW_TITLE and counted down, never displayed */
float gShipIntroTime = -1.0f;       /* 0 when the ship starts over the Skyhook; shipFinishIntro sets -1 at once */
int gShipMessageStep = 0;           /* BRIEF_NONE to BRIEF_STATION_EXPLODES: the next mission message */
float gShipMessageDelay = 0.0f;     /* seconds before the next ship mission message is shown */
int gShipInSkyhook = 0;             /* the ship flies inside the Skyhook, see shipUpdateTunnels */
int gSkipEpilogue = 0;              /* menu.c, sequence.c */
short gShipCraft = 0;               /* CRAFT_OUTRIDER to CRAFT_TIE, changed by cheats (save_and_input.c) */
float gSkyhookEscapeTime = -1.0f;   /* seconds left to escape after the last core is lost, 30 at first */
float gTieFighterSpawnDelay = 0.0f; /* seconds before the next TIE fighter wave may spawn on the path */
int gShipInvincible = 0;            /* a cheat: the ship loses no health, except by scraping (save_and_input.c) */
int gShipRadarCount = 0;            /* radar target count */
float gShipWarningDistanceSquared = 100000000.0f; /* nearest hazard distance squared, below 250000 the warning shows */
int gShipWarningSource = 0;             /* from MESSAGE_ASTEROID_NEAR, 0 in a frame without one. Never read */
short gTieFightersLeft = 60;            /* TIE fighters still to destroy in the asteroid field */
short gTieBombersLeft = 20;             /* TIE bombers (TIE_TYPE_BOMBER) still to destroy */
short gTieFightersOnRadar = 0;          /* TIE fighters (TIE_TYPE_FIGHTER) on the radar */
short gTieBombersOnRadar = 0;           /* TIE bombers on the radar */
float gTieFightersShownTime = 0.0f;     /* time left for the display of the fighters */
float gTieBombersShownTime = 0.0f;      /* time left for the display of the bombers */
short gMissilesLeft = 5;                /* missiles left (save_and_input.c, ship_turret.c) */
float gMissilesShownTime = 0.0f;        /* time left for the display of the missiles (ship_turret.c) */
short gShipBlinkStep = 0;               /* goes up every 0.05 seconds, its bits make the display blink */
short gShipCameraSlideDirection = 0;    /* CAMERA_AROUND moves down (1) or up (-1) when the gun points down or up */
float gShipFlashPhase = 0.0f;           /* runs from 1 down to 0 in half a second, again and again */
float gShipWarningPhase = 0.0f;         /* the same in a quarter of a second, for the arrows and the warning */
/* post-respawn black fade timer; restores the chosen camera while above -0.5. */
float gShipRespawnFade = 0.0f;
float gShipHitFlash = 0.0f;             /* strength of the orange cover after a hit */
float gShipCameraSlide = 0.0f;          /* 0 (above, +20) to 1 (below, -20), slide of CAMERA_AROUND in turret levels */
float D_800E2FF8 = 0.0f;
float D_800E2FFC = 0.0f;
float gShipCameraDistance = 80.0f;      /* distance of CAMERA_FREE from the ship (50 to 150 over the Skyhook) */
float gShipMuzzleFlash = 0.0f;          /* 1 when the blasters fire, then falls: lights the cockpit (ship_turret.c) */
float gSkyhookExplosionTime = -1.0f;    /* seconds since the Skyhook began to explode, -1 before (probe_actor.c) */

/* guess: ship and camera state shared with the HUD. */
float gShipChallengeTextTime;   /* time left of the text that a challenge point was found */
float gShipWarningBeepTime;     /* seconds until the next hazard warning beep sound plays */
int D_8018FB18;
float gShipBonusLifeTime;       /* seconds left to flash Bonus Life after earning an extra life */
short gFightersDestroyed;       /* fighters destroyed on the way to the Skyhook; awards bonus lives */
short gSkyhookCoresLeft;        /* Skyhook reactor core sections remaining, from 4 down to 0 */
short gSkyhookTurretsLeft;      /* Skyhook arm turrets remaining, from 4 down to 0 */
float gShipTargetMaxHealth;     /* maximum health of the last hit Skyhook target for the percentage readout */
float *gShipTargetHealth;       /* health of the last target that was hit, null for a lost turret or Star Destroyer */
short gShipTargetKind;          /* HIT_TURRET, HIT_CORE or HIT_STAR_DESTROYER: the last target hit over the Skyhook */
short gChosenCamera;
int gShipControlLocked;         /* the turret does not obey: until the first stick move or button, and in a fall */
/* radar target entries collected from MESSAGE_RADAR pings each frame */
RadarEntry gShipRadarTargets[SHIP_RADAR_LIMIT];
int gShipWarningKind;           /* active warning code: WARNING_ASTEROID, WARNING_TURRET, or WARNING_BOMB */
Vec3 gShipFallAngles;           /* accumulated tumble angles while the ship is SHIP_FALLS */
Vec3 gShipFallSpin;             /* random angular velocities in degrees per second while the ship falls */
int gShipCameraFixed;           /* nonzero to hold CAMERA_FREE at a fixed world spot instead of following the ship */
int D_8018FF60;
float gShipFlightEndTime;       /* countdown in seconds after MESSAGE_FLIGHT_END before finishing the level */

/* The ship: status check, the explosion of the Skyhook, the start, and the lights and projection. */

/* Returns 1 while the player ship is solid, alive, and under player control. */
int shipIsActive(void)
{
    Ship *ship;

    ship = (Ship *)actorFind(KIND_SHIP, 0);
    if (ship == 0) {
        return 0;
    }
    if (gShipControlLocked != 0) {
        return 0;
    }
    if (ship == 0 || !(ship->radius > 0.0f)) {
        return 0;
    }
    if (ship->state == SHIP_FALLS || ship->state == SHIP_EXPLODES) {
        return 0;
    }
    return 1;
}

/* Runs the Skyhook destruction cutscene, camera pullback, and level victory. */
void shipUpdateEnding(Ship *ship, int start)
{
    static float flash = 0.0f;    /* guess: D_800E300C */

    /* guess: camera motion and the timing of the final explosions. */
    Vec3 dir;
    const float cameraXY = 500.0f;
    const double centering = 0.95;
    const double cameraTime = 10.0;
    const double cameraSpeed = 800.0, turnRate = 30.0;
    double travel;
    const int viewId = CAMERA_FREE;

    Vec3 pos;
    const double burstTime = 12.0, messageTime = 14.0, endTime = 21.0;
    const double flashDecay = 4.0;
    const double burstThreshold = 0.5;
    const float minOffset = -1500.0f, offsetSpan = 3000.0f;

    if (start != 0) {
        gSkyhookExplosionTime = 0.01f;
        mat4Translation(gFreeCameraMatrix, cameraXY, cameraXY, -1000.0f);
        MAKE_UNTOUCHABLE(ship);
        soundPlay(SOUND_GREAT_BLAST, 7, 0.125f, 32700, 0);
        soundPlay(SOUND_GREAT_BLAST, 7, 0.05f, 32700, 0);
        soundPlay(SOUND_GREAT_BLAST, 7, 0.025f, 32700, 0);
    }
    if (gSkyhookExplosionTime < 0.0) {
        return;
    }
    /* The Outrider and the Star Destroyer are hidden.
     * The camera looks at the ship's place, which moves toward the middle. */
    gSkyhookExplosionTime += gFrameSeconds;
    gMusicTrackVolume = 26000;
    ship->speed = 0.1f;
    if (ship->starDestroyer != 0) {
        HIDE_NODE(ship->starDestroyer);
    }
    if (ship->bodyNode != 0) {
        HIDE_NODE(ship->bodyNode);
    }
    ship->matrix[3][0] *= centering;
    ship->matrix[3][1] *= centering;
    ship->pose.position[0] *= centering;
    ship->pose.position[1] *= centering;
    /* For twelve seconds blasts go off around the station, and some of them turn the picture white for a moment. */
    if (gSkyhookExplosionTime < burstTime) {
        if (RANDOM() > burstThreshold) {
            pos[0] = 0.0f;
            pos[1] = 0.0f;
            pos[2] = -1500.0f;
            pos[0] += minOffset + offsetSpan * RANDOM();
            pos[1] += minOffset + offsetSpan * RANDOM();
            pos[2] += minOffset + offsetSpan * RANDOM();
            particleAdd(pos, 0, PARTICLE_KIND_PUFF, RANDOM_RANGE(50.0, 350.0));
            if (randomNumber() & 1) {
                soundPlay(SOUND_GREAT_BLAST, 6, RANDOM_RANGE(0.4, 0.7) * 0.25, 32700, 0);
                soundPlay(SOUND_EXPLOSION, 6, RANDOM_RANGE(0.7, 1.0) * 0.25, 32000, 0);
                flash = RANDOM_RANGE(0.75, 1.0);
            } else {
                soundPlay(SOUND_EXPLOSION_2, 6, RANDOM_RANGE(0.7, 1.0) * 0.25, 32000, 0);
            }
        }
    }
    if (flash >= 0.0) {
        flash -= gFrameSeconds * flashDecay;
        if (gGameState != GAME_WON) {
            if (flash < 1.0) {
                overlaySetPosition(COVER_RED_GREEN, 255, 255);
                overlaySetPosition(COVER_BLUE_ALPHA, 255, (short)(flash * 255.0f));
            } else {
                overlaySetPosition(COVER_RED_GREEN, 0, 0);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, 0);
            }
        }
    }
    /* The camera moves away and around the station for ten seconds.
     * After 14 seconds a message comes, after 21 the level is won. */
    COPY3(dir, gFreeCameraMatrix[3]);
    vec3Normalize(dir);
    if (gSkyhookExplosionTime < cameraTime) {
        travel = cameraSpeed * gFrameSeconds;
        gFreeCameraMatrix[3][0] += travel * dir[0];
        gFreeCameraMatrix[3][1] += travel * dir[1];
        mat4RotateAfter(gFreeCameraMatrix, gFreeCameraMatrix, turnRate * gFrameSeconds, 0.0f, 0.0f, 1.0f);
    }
    if (gSkyhookExplosionTime > messageTime && gShipMessageStep < BRIEF_STATION_EXPLODES) {
        gShipMessageStep = BRIEF_STATION_EXPLODES;
    }
    if (gSkyhookExplosionTime > endTime) {
        END_LEVEL(GAME_WON);
    }
    cameraSetSubject(viewId, VIEW_LOOK_3, gFreeCameraMatrix, PLACE_MATRIX);
    cameraSetTarget(viewId, ship->matrix, PLACE_MATRIX);
    gRefreshAreas = 1;
    gFreeCameraArea = gAreas;
    cameraSetArea(viewId, &gFreeCameraArea);
    cameraSwitch(viewId);
}

/* Makes the ship solid and places and shows the Star Destroyer once on Skyhook Battle. */
void shipFinishIntro(Ship *ship)
{
    Mat4 identity;

    gShipIntroTime += gFrameSeconds;
    MAKE_SOLID(ship);
    if (ship->starDestroyer != 0) {
        mat4Identity(identity);
        nodeSetMatrix(ship->starDestroyer, identity);
        SHOW_NODE(ship->starDestroyer);
    }
    gShipIntroTime = -1.0f;
}

/* Configures directional lighting, projection clip planes, and fog for flight. */
void shipSetupView(Ship *ship, int useShipNear)
{
    /* guess: the ship sets only the near distance of the lighting group. */
    SceneLight scene;
    Vec3 ambient;
    Vec3 diffuse;
    Vec3 dir;
    Mat4 camMatrix;

    if (gSkyhookEscapeTime > 0.0) {
        ambient[0] = 50.0f;
        ambient[1] = 67.0f;
        ambient[2] = 80.0f;
        diffuse[0] = RANDOM_RANGE(128.0, 255.0);
        diffuse[1] = 64.0f;
        diffuse[2] = 64.0f;
        dir[0] = RANDOM_RANGE(0.1, 1.0);
        dir[1] = RANDOM_RANGE(0.1, 1.0);
        dir[2] = RANDOM_RANGE(0.1, 1.0);
        lightSet(1, ambient, diffuse, dir);
    } else {
        diffuse[0] = 255.0f;
        diffuse[1] = 255.0f;
        diffuse[2] = 255.0f;
        dir[0] = 1.0f;
        dir[2] = 1.0f;
        ambient[0] = 50.0f;
        ambient[1] = 67.0f;
        ambient[2] = 80.0f;
        dir[1] = 0.0f;
        lightSet(1, ambient, diffuse, dir);
    }
    if (IS_TURRET_LEVEL) {
        viewSetProjection(-1.0f, -1.0f, 10.0f, 4000.0f);
    } else {
        scene.range.near = 20.0f;
        if (useShipNear != 0) {
            float halfDist;

            cameraGetMatrix(camMatrix);
            halfDist = vec3Distance(ship->matrix[3], camMatrix[3]) / 2;
            if (halfDist < 20.0f) {
                scene.range.near = halfDist;
            }
        }
        viewSetProjection(-1.0f, -1.0f, scene.range.near, 18000.0f);
        fogSet(-1, -1, 0, 0, 0);
    }
}

/*
 * The display of the ship: cockpit, radar, the marks around the target, missiles and warnings.
 * guess: the locals. The frame allows four more.
 * The instructions cannot identify their original names or positions.
 */

/*
 * guess: these three macro boundaries. They affect register allocation and scheduling.
 */

/* As in rail_player.c. Eight countdowns use this form, four are plain subtractions. */
#define COUNT_DOWN(time) \
    do { (time) -= gFrameSeconds; } while (0)

/* Where one radar target is: on the screen, its offset from the ship and the squared distance. Seen at 80095818. */
#define LOCATE_TARGET(entry) \
    do { \
        onScreen = viewProjectPoint((entry).position, screenPos); \
        diff[0] = (entry).position[0] - ship->pose.position[0]; \
        diff[1] = (entry).position[1] - ship->pose.position[1]; \
        diff[2] = (entry).position[2] - ship->pose.position[2]; \
        distSq = diff[0] * diff[0] + diff[1] * diff[1]; \
    } while (0)

/*
 * Draw an edge arrow on the side of the nearest target.
 * Omitting the semicolon at the first call changes register allocation from 80096764.
 */
#define DRAW_ARROW(id, x, distance, other) \
    if ((distance) < (other) && (distance) < 100000000.0) { \
        overlaySetPosition(id, x, 100); \
    }

/* Updates all ship display sprites, radar blips, lock reticle, and status texts.
 * outside: the model of the ship is shown, the view is not from the cockpit. */
void shipDrawDisplay(Ship *ship, int outside)
{
    static int lastTarget = -1;      /* 0x800E3010, the target of the last frame */
    /*
     * guess: four floats between gShipFlightEndTime and ticks, as in the speeder HUD at 800894C4.
     * A 16-byte array or a file static here also fits. No access identifies the type.
     */
    static float D_8018FF68[4];
    static unsigned int ticks;       /* 0x8018FF78 */
    static float lockFade;           /* 0x8018FF7C */
    static float lastHealth;         /* 0x8018FF80, health of the target on the last frame */
    static float shipHealth;         /* 0x8018FF84 */
    static float lockTime = 0.0f;    /* 0x800E3014, seconds on this target */
    HudHeader hud;
    int brightness;
    int rollAngle;
    int pitchAngle;
    int radarX;
    int radarY;
    int sec;
    int sector[9];
    int spriteId;
    int type;                   /* TIE_TYPE_* */
    int rightX;
    int leftX;
    ShipTurret *turret;
    int prevBest;
    int bestTarget;
    int iconX;
    int iconY;
    unsigned char shadeByte;
    char text[256];
    Vec2 tilt;
    int tiltI[2];
    float shade;
    Vec3 diff;
    Vec3 radarPos;
    Vec3 dir;
    Vec3 projPos;
    Vec3 targetWorld;
    Vec3 screenPos;
    Vec3 radarBlip;
    Vec3 color;
    Vec3 cross;
    int onScreen;
    float radSq;
    int anyOnScreen;
    float pitch;
    float angle;
    float distSq;
    float radarDistSq;
    float sinYaw;
    float cosYaw;
    float light;
    float lightRight;           /* guess: separate local */
    float health;
    float tiltDistSq;
    float dot;
    float frac;
    float blinkAlpha;
    float damage;               /* guess: separate local */
    float baseX;
    float baseY;
    short sid;
    int sprite;                 /* guess: separate local */
    float bestDot;
    float minLeft;
    float minRight;
    RadarEntry *target;         /* guess: separate local */

    minLeft = 100000000.0f;
    minRight = 100000000.0f;
    turret = ship->turret;

    /* How far the ship is tilted, for the brightness below.
     * The direction that the player looks in turns the radar and the light from the sides. */
    rollAngle = (int)ship->pose.angles[2];
    while (rollAngle < -180) {
        rollAngle += 360;
    }
    while (rollAngle > 180) {
        rollAngle -= 360;
    }
    if (rollAngle > 0) {
        rollAngle = -rollAngle;
    }
    rollAngle *= 2;

    pitchAngle = (int)ship->pose.angles[1];
    while (pitchAngle < -180) {
        pitchAngle += 360;
    }
    while (pitchAngle > 180) {
        pitchAngle -= 360;
    }
    if (pitchAngle > 0) {
        pitchAngle = -pitchAngle;
    }
    pitchAngle *= 4;

    if (IS_TURRET_LEVEL) {
        sinCosDegrees(turret->viewPose.angles[0], &sinYaw, &cosYaw);
    } else {
        sinCosDegrees(ship->pose.angles[0], &sinYaw, &cosYaw);
    }

    /* The cockpit is darker the more the ship rolls and pitches, and near the last radar target */
    brightness = rollAngle + pitchAngle + 255;
    shade = 255.0f;
    for (hud.i = 0; hud.i < gShipRadarCount; hud.i++) {
        diff[0] = gShipRadarTargets[hud.i].position[0] - ship->pose.position[0];
        diff[1] = gShipRadarTargets[hud.i].position[1] - ship->pose.position[1];
        diff[2] = gShipRadarTargets[hud.i].position[2] - ship->pose.position[2];
        radSq = (ship->radius * 2) * (ship->radius * 2);
        if (radSq < 1.0) {
            radSq = 1.0f;
        }
        /* guess: first the squared distance, then the shade made from it */
        shade = diff[0] * diff[0] + diff[1] * diff[1];
        if (shade > radSq) {
            shade = 255.0f;
        } else {
            shade = (shade / radSq) * 255.0f;
        }
    }
    if (shade < brightness) {
        brightness = (int)shade;
    }
    if (brightness > 255) {
        brightness = 255;
    }
    if (brightness < 96) {
        brightness = 96;
    }

    /* Shift the cockpit with ship roll and pitch; turret levels zero tilt and slide the view instead. */
    if (IS_TURRET_LEVEL) {
        tilt[0] = turret->aim.angles[0] - turret->viewPose.angles[0];
        while (tilt[0] < -180.0f) {
            tilt[0] += 360.0f;
        }
        while (tilt[0] > 180.0f) {
            tilt[0] -= 360.0f;
        }
        if (tilt[0] > 90.0f) {
            tilt[0] = 180.0f - tilt[0];
        }
        if (tilt[0] < -90.0f) {
            tilt[0] = -180.0f - tilt[0];
        }
        tilt[0] *= 0.5;
        if (tilt[0] > 50.0f) {
            tilt[0] = 50.0f;
        }
        if (tilt[0] < -50.0f) {
            tilt[0] = -50.0f;
        }

        pitch = turret->viewPose.angles[1];
        tilt[1] = pitch;
        while (tilt[1] < -180.0f) {
            tilt[1] += 360.0f;
        }
        while (tilt[1] > 180.0f) {
            tilt[1] -= 360.0f;
        }
        tilt[1] *= 3.5;
        if (tilt[1] > 70.0f) {
            tilt[1] = 70.0f;
        }
        if (tilt[1] < -70.0f) {
            tilt[1] = -70.0f;
        }
        tilt[0] = 0.0f;
        tilt[1] = 0.0f;
        if (pitch < -10.0 && gShipCameraSlide <= 0.0) {
            gShipCameraSlideDirection = 1;
        } else if (pitch > 10.0 && gShipCameraSlide >= 1.0) {
            gShipCameraSlideDirection = -1;
        }
    } else {
        tilt[0] = -ship->pose.angles[2];
        while (tilt[0] < -180.0f) {
            tilt[0] += 360.0f;
        }
        while (tilt[0] > 180.0f) {
            tilt[0] -= 360.0f;
        }
        if (tilt[0] > 90.0f) {
            tilt[0] = 180.0f - tilt[0];
        }
        if (tilt[0] < -90.0f) {
            tilt[0] = -180.0f - tilt[0];
        }
        tilt[0] *= 0.5;
        if (tilt[0] > 40.0f) {
            tilt[0] = 40.0f;
        }
        if (tilt[0] < -40.0f) {
            tilt[0] = -40.0f;
        }

        tilt[1] = ship->pose.angles[1];
        while (tilt[1] < -180.0f) {
            tilt[1] += 360.0f;
        }
        while (tilt[1] > 180.0f) {
            tilt[1] -= 360.0f;
        }
        tilt[1] *= 0.5;
        if (tilt[1] > 40.0f) {
            tilt[1] = 40.0f;
        }
        if (IS_TURRET_LEVEL) {
            if (tilt[1] < -30.0f) {
                tilt[1] = -30.0f;
            }
        } else {
            if (tilt[1] < -20.0f) {
                tilt[1] = -20.0f;
            }
        }
    }

    tiltDistSq = tilt[0] * tilt[0] + tilt[1] * tilt[1];
    tiltI[0] = (int)(tilt[0] + 0.5);
    tiltI[1] = (int)(tilt[1] + 0.5);

    /* The clocks for all that blinks.
     * Every picture is taken away first, and an awarded challenge point flashes in many colors. */
    gShipFlashPhase -= gFrameSeconds + gFrameSeconds;
    if (gShipFlashPhase < 0.0) {
        gShipFlashPhase = 1.0f;
    }
    gShipWarningPhase -= 4.0 * gFrameSeconds;
    if (gShipWarningPhase < 0.0) {
        gShipWarningPhase = 1.0f;
    }
    COUNT_DOWN(gDisplayBlinkTime);
    while (gDisplayBlinkTime < 0.0) {
        gDisplayBlinkTime += 0.05f;
        gShipBlinkStep++;
        if (gShipBlinkStep >= 0x10000000) {
            gShipBlinkStep = 0;
        }
    }

    health = (float)ship->health / 500.0f;
    for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
        overlaySetPosition(hud.i, OFF_SCREEN, 0);
    }

    if (gShipChallengeTextTime > 0.0) {
        COUNT_DOWN(gShipChallengeTextTime);
        overlaySetPosition(ENTRY_CHALLENGE, 160, 60);
        overlaySetText(ENTRY_CHALLENGE, gTextChallengePointAwarded);
        overlaySetColor(ENTRY_CHALLENGE, (unsigned char)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                        (unsigned char)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                        (unsigned char)(RANDOM_RANGE(0.5, 1.0) * 255.0), 255);
    } else {
        overlaySetPosition(ENTRY_CHALLENGE, OFF_SCREEN, 0);
        gShipChallengeTextTime = 0.0f;
    }

    /* The cockpit */
    hud.y = tiltI[1];
    hud.y -= 66;
    if (IS_FREE_FLIGHT) {
        hud.y += 53;
    }
    hud.y -= 60;
    hud.x = tiltI[0] - 36;
    if (!outside) {
        overlaySetPosition(ENTRY_COCKPIT_LEFT, hud.x, hud.y);
    }
    if (IS_TURRET_LEVEL) {
        hud.y += 237;
        if (!outside) {
            overlaySetPosition(ENTRY_COCKPIT_LOWER_LEFT, hud.x, hud.y);
        }
        hud.y -= 237;
    }
    hud.x += 174;
    if (!outside) {
        overlaySetPosition(ENTRY_COCKPIT_RIGHT, hud.x, hud.y);
    }
    if (IS_TURRET_LEVEL) {
        hud.y += 237;
        if (!outside) {
            overlaySetPosition(ENTRY_COCKPIT_LOWER_RIGHT, hud.x, hud.y);
        }
        hud.y -= 237;
    }
    if (outside || IS_TURRET_LEVEL) {
        hud.x = 235;
        hud.y = 100;
    } else {
        hud.x -= 174;
        hud.y += 237;
        if (!outside) {
            overlaySetPosition(ENTRY_COCKPIT_BOTTOM, hud.x, hud.y);
        }
    }
    baseX = (float)(hud.x + 36);
    baseY = (float)(hud.y - 176);

    /* In the cockpit over the Skyhook a green crosshair stands in the middle of the screen. */
    if (!outside && IS_FREE_FLIGHT) {
        hud.x = 9;
        hud.y = 9;
        overlaySetPosition(ENTRY_AIM, (short)(160.0 - hud.x), (short)(120.0 - hud.y));
        if (tiltDistSq > 2500.0f) {
            hud.alpha = 0;
        } else {
            hud.alpha = (int)(200.0f - (tiltDistSq / 2500.0f) * 200.0f);
        }
        if (hud.alpha < 0) {
            hud.alpha = 0;
        }
        /* guess: 255; the limit leaves only the branch of the test before it */
        if (hud.alpha > 255) {
            hud.alpha = 255;
        }
        overlaySetColor(ENTRY_AIM, 0, 255, 0, 100);
    }

    /* Health, lives and radar */
    if (outside || IS_TURRET_LEVEL) {
        iconX = (int)(baseX - 250.0f);
        iconY = (int)(baseY + 260.0f);
        overlaySetPosition(ENTRY_HEALTH, iconX, iconY);
        formatText(text, "~f3x%d", gLives);
        overlaySetText(ENTRY_LIVES_TEXT, text);
        overlaySetPosition(ENTRY_LIVES_TEXT, iconX + 64, iconY + 12);
        radarX = (int)(baseX - 26.0f);
        radarY = (int)(baseY + 96.0f);
        overlaySetPosition(ENTRY_RADAR, radarX, radarY);
    } else {
        iconX = (int)(baseX + 37.0f);
        iconY = (int)(baseY + 197.0f);
        overlaySetPosition(ENTRY_HEALTH, iconX, iconY);
        radarX = (int)baseX + 209;
        radarY = (int)baseY + 192;
        overlaySetPosition(ENTRY_RADAR, radarX, radarY);
    }

    shadeByte = (unsigned char)(brightness * 0.6);
    overlaySetColor(ENTRY_COCKPIT_BOTTOM, shadeByte, shadeByte, shadeByte, 255);

    /* The left side of the cockpit is lit when the ship faces one way, the right side the other way */
    light = ((sinYaw + 1.0) * 0.5) * 0.7 + (1.0 - 0.7);
    if (light > 0.9) {
        light = 0.9f;
    }
    for (hud.i = 0; hud.i < 3; hud.i++) {
        color[hud.i] = brightness * light;
    }
    if (gShipMuzzleFlash > 0.0) {
        color[0] += 100.0f * gShipMuzzleFlash * gShipMuzzleFlash;
        color[1] += 50.0f * gShipMuzzleFlash * gShipMuzzleFlash;
    }
    for (hud.i = 0; hud.i < 3; hud.i++) {
        color[hud.i] = color[hud.i] > 255.0f ? 255.0f : color[hud.i];
    }
    overlaySetColor(ENTRY_COCKPIT_LEFT, color[0], color[1], color[2], 255);
    overlaySetColor(ENTRY_COCKPIT_LOWER_LEFT, color[0], color[1], color[2], 255);

    lightRight = ((-sinYaw + 1.0) * 0.5) * 0.7 + (1.0 - 0.7);
    if (lightRight > 0.9) {
        lightRight = 0.9f;
    }
    for (hud.i = 0; hud.i < 3; hud.i++) {
        color[hud.i] = brightness * lightRight;
    }
    if (gShipMuzzleFlash > 0.0) {
        color[0] += 100.0f * gShipMuzzleFlash * gShipMuzzleFlash;
        color[1] += 50.0f * gShipMuzzleFlash * gShipMuzzleFlash;
    }
    for (hud.i = 0; hud.i < 3; hud.i++) {
        color[hud.i] = color[hud.i] > 255.0f ? 255.0f : color[hud.i];
    }
    overlaySetColor(ENTRY_COCKPIT_RIGHT, color[0], color[1], color[2], 255);
    overlaySetColor(ENTRY_COCKPIT_LOWER_RIGHT, color[0], color[1], color[2], 255);

    overlaySetColor(ENTRY_RADAR, 0, 128, 255, 200);
    if ((gShipBlinkStep & 2) && ship->state == SHIP_TOO_FAR) {
        overlaySetPosition(ENTRY_TOO_FAR, 160, 50);
        overlaySetColor(ENTRY_TOO_FAR, 255, 255, 0, 255);
    } else {
        overlaySetPosition(ENTRY_TOO_FAR, OFF_SCREEN, 0);
    }

    if (gShipTitleTime > 0.0f) {
        COUNT_DOWN(gShipTitleTime);
    }

    /* The color of the health: white for a frame when it drops, else from green to red */
    if (health < shipHealth) {
        hud.red = 255;
        hud.green = 255;
        hud.blue = 255;
        hud.alpha = 255;
        damage = shipHealth - health;
        gShipHitFlash = damage * 64.0;
        if (gShipHitFlash > 1.0) {
            gShipHitFlash = 1.0f;
        }
    } else {
        hud.red = (int)((1.0 - (health - 0.5) * 2) * 255.0);
        hud.green = (int)(health * 2 * 255.0f);
        if (hud.red < 0) {
            hud.red = 0;
        }
        if (hud.red > 255) {
            hud.red = 255;
        }
        if (hud.green < 0) {
            hud.green = 0;
        }
        if (hud.green > 255) {
            hud.green = 255;
        }
        hud.blue = 0;
        hud.alpha = 255;
    }

    /* Below 20 percent the health blinks and beeps.
     * It is blue while the ship is invincible, and flickers in all colors for a bonus life. */
    if (gLowShieldBeepTime >= 0.0f) {
        gLowShieldBeepTime -= gFrameSeconds;
    }
    if (gSkyhookExplosionTime <= 0.0 && ship != 0 && ship->radius > 0.0f) {
        if (health < 0.2 && (gShipBlinkStep & 8)) {
            hud.alpha = (int)(hud.alpha * gShipFlashPhase);
            if (health > 0.01f && gLowShieldBeepTime <= 0.0f) {
                soundPlay(SOUND_WARNING, 6, 1.0f, 19000, 0);
                gLowShieldBeepTime = 0.2f;
            }
        }
    }
    if (hud.alpha > 200) {
        hud.alpha = 200;
    }
    if (gShipInvincible != 0) {
        hud.red = 128;
        hud.green = 128;
        hud.blue = 255;
    }
    if (gShipBonusLifeTime > 0) {
        gShipBonusLifeTime -= gFrameSeconds;
        hud.alpha = 255;
        hud.red = (int)(RANDOM() * 191.0f + 64.0f);
        hud.green = (int)(RANDOM() * 191.0f + 64.0f);
        hud.blue = (int)(RANDOM() * 191.0f + 64.0f);
    }
    overlaySetColor(ENTRY_HEALTH, hud.red, hud.green, hud.blue, hud.alpha);
    overlaySetColor(ENTRY_LIVES_TEXT, hud.red, hud.green, hud.blue, hud.alpha);

    /* Update radar blips and pick the closest craft or probe to the line of fire (allies included). */
    bestTarget = -1;
    shipHealth = health;
    if (IS_TURRET_LEVEL) {
        bestDot = 0.5f;
    } else {
        bestDot = 0.95f;
        if (gDisplayTargetTime > 5.0) {
            bestDot = 0.5f;
        }
    }

    for (hud.i = 0; hud.i < 8; hud.i++) {
        sector[hud.i] = 0;
    }
    hud.count = 0;
    sector[8] = 0;
    anyOnScreen = 0;

    for (hud.i = 0; hud.i < gShipRadarCount; hud.i++) {
        prevBest = bestTarget;
        LOCATE_TARGET(gShipRadarTargets[hud.i]);
        if (onScreen != PROJECT_BEHIND) {
            anyOnScreen = 1;
            COPY3(radarBlip, screenPos);
            radarBlip[0] += -160.0f;
            radarBlip[1] += -120.0f;
            radarBlip[0] *= 0.05;
            radarBlip[1] *= 0.05;
            radarBlip[2] *= 0.05;
            if (radarBlip[0] * radarBlip[0] + radarBlip[1] * radarBlip[1] > RADAR_RADIUS_SQUARED) {
                onScreen = PROJECT_BEHIND;
            }
            radarBlip[0] += 20.0f;
            radarBlip[1] += 20.0f;
        }
        /* Outside the picture the nearest target on the left and on the right counts for the arrows at the edge. */
        if (onScreen != PROJECT_ON_SCREEN) {
            if (turret == 0) {
                vec3Cross(cross, diff, ship->matrix[1]);
            } else {
                vec3Cross(cross, diff, turret->view[1]);
            }
            if (cross[2] < 0.0f) {
                if (distSq < minLeft) {
                    minLeft = distSq;
                }
            } else {
                if (distSq < minRight) {
                    minRight = distSq;
                }
            }
        }
        /* The radar shows up to eight things in front of the camera, allies blue, enemies orange. */
        radarPos[0] = (diff[0] * cosYaw + diff[1] * sinYaw) * 0.01;
        radarPos[1] = (diff[1] * cosYaw - diff[0] * sinYaw) * -0.01;
        radarDistSq = radarPos[0] * radarPos[0] + radarPos[1] * radarPos[1];
        angle = atan2Degrees(radarPos[0], -radarPos[1]) + 22.5;
        if (angle < 0.0f) {
            angle += 360.0f;
        }
        if (angle > 360.0f) {
            angle -= 360.0f;
        }
        sec = (int)(angle / 45.0);
        if (sec < 0) {
            sec = 0;
        }
        if (sec > 7) {
            sec = 7;
        }
        if (sector[sec] < 1) {
            sector[sec] = 1;
        }
        if ((gShipRadarTargets[hud.i].flags & RADAR_AIMS) && sector[sec] < 2) {
            sector[sec] = 2;
        }
        /* The target closest to the line of fire is chosen. In the first five seconds of a health display, which a hit
         * on the Skyhook or the Star Destroyer starts, only a KIND_PROBE is. */
        COPY3(dir, diff);
        vec3Normalize(dir);
        if (turret == 0) {
            dot = ship->matrix[1][0] * dir[0] + ship->matrix[1][1] * dir[1] + ship->matrix[1][2] * dir[2];
        } else {
            dot = turret->gun[1][0] * dir[0] + turret->gun[1][1] * dir[1] + turret->gun[1][2] * dir[2];
        }
        if (dot > bestDot) {
            bestTarget = hud.i;
            bestDot = dot;
            lockFade = 1.0f;
        }
        /* radarBlip gives the screen position. radarDistSq tests the range of pings accepted by shipReceive. */
        if (onScreen != PROJECT_BEHIND && radarDistSq < RADAR_RANGE_SQUARED && hud.count < 8) {
            hud.x = (int)(radarBlip[0] + radarX);
            hud.y = (int)(radarBlip[1] + radarY);
            sprite = hud.count + ENTRY_BLIPS;
            overlaySetPosition(sprite, hud.x, hud.y);
            if (gShipRadarTargets[hud.i].flags & RADAR_ALLY) {
                overlaySetColor(sprite, 0, 128, 255, 255);
            } else {
                overlaySetColor(sprite, 255, 128, 0, 255);
            }
            hud.count++;
        }
        if (gDisplayTargetTime > 5.0 && gShipRadarTargets[bestTarget].kind != KIND_PROBE) {
            bestTarget = prevBest;
        }
    }
    for (; hud.count < 8; hud.count++) {
        overlaySetPosition(hud.count + ENTRY_BLIPS, OFF_SCREEN, 0);
    }

    if (IS_TURRET_LEVEL) {
        /* guess: empty. PAL tests this at 80095DD8 and branches over the store at 80095DE0. */
    }
    ticks++;
    /* While the missiles are loaded again the display says so, and then there are five.
     * Otherwise it shows how many are left. */
    if (gMissileReloadTime > 0.0) {
        gMissilesLeft = 0;
        if (ship != 0 && ship->radius > 0.0f) {
            formatText(text, gTextMissilesLoading);
            overlaySetPosition(ENTRY_MISSILES, 160, 214);
            frac = gMissileReloadTime / 30.0;
            overlaySetColor(ENTRY_MISSILES, (unsigned char)(255.0f * frac), (unsigned char)((1.0 - frac) * 255.0), 0,
                            (unsigned char)(255.0f * gShipFlashPhase));
            overlaySetText(ENTRY_MISSILES, text);
        }
        COUNT_DOWN(gMissileReloadTime);
        if (gMissileReloadTime <= 0.0) {
            soundPlay(SOUND_REWARD, 7, 0.55f, 32000, 0);
            soundPlay(SOUND_REWARD, 7, 0.55f, 32000, 0);
            gMissilesLeft = 5;
            gMissilesShownTime = 5.0f;
        }
    } else {
        if (gMissilesShownTime < 0.25) {
            gMissilesShownTime = 0.25f;
        }
        if (gMissilesShownTime > 0.0) {
            COUNT_DOWN(gMissilesShownTime);
            formatText(text, "%s %d", gTextMissiles, gMissilesLeft);
            overlaySetPosition(ENTRY_MISSILES, iconX + 32, iconY - 10);
            if (gMissilesShownTime > 0.25) {
                overlaySetColor(ENTRY_MISSILES, (ticks & 1) * 127 + 128, 128, 0, 255);
            } else {
                overlaySetColor(ENTRY_MISSILES, 0, 255, 0, 128);
            }
            if (gShipBonusLifeTime > 0.0f) {
                overlaySetColor(ENTRY_MISSILES, (unsigned char)(RANDOM() * 191.0f + 64.0f),
                                (unsigned char)(RANDOM() * 191.0f + 64.0f),
                                (unsigned char)(RANDOM() * 191.0f + 64.0f), 255);
                formatText(text, gTextBonusLife);
            }
            overlaySetText(ENTRY_MISSILES, text);
        } else {
            overlaySetPosition(ENTRY_MISSILES, OFF_SCREEN, 0);
        }
    }

    /* A bomb, an asteroid or a turret that comes close makes a warning blink and beep. A bomb goes first. */
    if (gBombWarningTime > 0) {
        gBombWarningTime -= gFrameSeconds;
        gShipWarningDistanceSquared = 0;
        gShipWarningKind = WARNING_BOMB;
    } else {
        gBombWarningTime = 0;
    }
    if (gShipWarningDistanceSquared < 250000.0) {
        gShipWarningPhase -= 4.0 * gFrameSeconds;
        if (gShipWarningPhase < 0.0) {
            gShipWarningPhase = 1.0f;
        }
        overlaySetPosition(ENTRY_WARNING, 160, 180);
        overlaySetColor(ENTRY_WARNING, (unsigned char)(255.0f * gShipWarningPhase), 128, 0,
                        (unsigned char)(255.0f * gShipWarningPhase));
        if (gShipWarningKind == WARNING_ASTEROID) {
            overlaySetText(ENTRY_WARNING, gTextAsteroidWarning);
        }
        if (gShipWarningKind == WARNING_TURRET) {
            overlaySetText(ENTRY_WARNING, gTextTurretWarning);
        }
        if (gShipWarningKind == WARNING_BOMB) {
            overlaySetText(ENTRY_WARNING, gTextIncomingBomb);
        }
        COUNT_DOWN(gShipWarningBeepTime);
        if (gShipWarningBeepTime < 0.0) {
            soundPlay(SOUND_WARNING, 6, 1.0f, 24000, 0);
            gShipWarningBeepTime = 0.3f;
        }
        gShipWarningDistanceSquared = 1000000.0f;
    } else {
        overlaySetPosition(ENTRY_WARNING, OFF_SCREEN, OFF_SCREEN);
    }

    /* In the turret levels an arrow points to the nearest target when all are behind the camera,
     * and the fighters and bombers are counted. */
    if (IS_TURRET_LEVEL) {
        rightX = 268;
        leftX = 20;
        rightX -= -(gShipWarningPhase * 30.0f);
        leftX += gShipWarningPhase * 30.0f;

        if (!anyOnScreen) {
            DRAW_ARROW(ENTRY_ARROW_RIGHT, rightX, minRight, minLeft);
        }
        if (!anyOnScreen) {
            DRAW_ARROW(ENTRY_ARROW_LEFT, leftX, minLeft, minRight);
        }
        hud.alpha = (int)((1.0 - gShipWarningPhase) * 255.0);
        overlaySetColor(ENTRY_ARROW_LEFT, 255, 32, 0, hud.alpha);
        overlaySetColor(ENTRY_ARROW_RIGHT, 255, 32, 0, hud.alpha);
        if (gTieFightersShownTime > 0.0) {
            COUNT_DOWN(gTieFightersShownTime);
            if (gLevel == LEVEL_SKYHOOK_FLIGHT) {
                formatText(text, "%s %d", gTextFightersDestroyed, gFightersDestroyed);
            } else {
                formatText(text, "%s %d", gTextTieFighters, gTieFightersLeft);
            }
            overlaySetPosition(ENTRY_LINE_1, 160, 25);
            overlaySetColor(ENTRY_LINE_1, 0, (ticks & 1) * 127 + 128, 0, 255);
            overlaySetText(ENTRY_LINE_1, text);
        } else {
            overlaySetPosition(ENTRY_LINE_1, OFF_SCREEN, 0);
        }
        if (gTieBombersShownTime > 0.0) {
            COUNT_DOWN(gTieBombersShownTime);
            formatText(text, "%s %d", gTextTieBombers, gTieBombersLeft);
            overlaySetPosition(ENTRY_LINE_2, 160, 35);
            overlaySetColor(ENTRY_LINE_2, 0, (ticks & 1) * 127 + 128, 0, 255);
            overlaySetText(ENTRY_LINE_2, text);
        } else {
            overlaySetPosition(ENTRY_LINE_2, OFF_SCREEN, 0);
        }
    }

    /* The marks around the target */
    if (bestTarget >= 0 && !(gShipRadarTargets[bestTarget].flags & RADAR_ALLY)) {
        COPY3(targetWorld, gShipRadarTargets[bestTarget].position);
        if (viewProjectPoint(targetWorld, projPos) == PROJECT_ON_SCREEN) {
            hud.x = (int)projPos[0];
            hud.y = (int)projPos[1];

            if (lockTime > 0.2) {
                if (!outside) {
                    if (IS_TURRET_LEVEL) {
                        overlaySetPosition(ENTRY_AIM, hud.x - 10, hud.y - 10);
                    }
                    overlaySetColor(ENTRY_AIM, 255, 0, 0, 255.0f - RANDOM() * 128.0f);
                }
            }
            if (bestDot > 0.9995 || lockTime > 1.0) {
                short x1;
                short y1;
                short x2;
                short y2;
                short size = 8;

                blinkAlpha = RANDOM() * 255.0f;

                if (gMissileReloadTime <= 0.0) {
                    if (!outside) {
                        if (lockTime > 1.0) {
                            unsigned char a;
                            size = (randomNumber() & 3) + 8;
                            a = (unsigned char)blinkAlpha;
                            overlaySetColor(ENTRY_LOCK_RIGHT_TOP, 255, 255, 0, a);
                            overlaySetColor(ENTRY_LOCK_LEFT_TOP, 255, 255, 0, a);
                            overlaySetColor(ENTRY_LOCK_RIGHT_BOTTOM, 255, 255, 0, a);
                            overlaySetColor(ENTRY_LOCK_LEFT_BOTTOM, 255, 255, 0, a);
                        } else {
                            unsigned char a = (unsigned char)blinkAlpha;
                            overlaySetColor(ENTRY_LOCK_RIGHT_TOP, 0, 128, 255, a);
                            overlaySetColor(ENTRY_LOCK_LEFT_TOP, 0, 128, 255, a);
                            overlaySetColor(ENTRY_LOCK_RIGHT_BOTTOM, 0, 128, 255, a);
                            overlaySetColor(ENTRY_LOCK_LEFT_BOTTOM, 0, 128, 255, a);
                        }
                        x1 = size + hud.x;
                        y1 = hud.y - size - 4;
                        x2 = hud.x - size - 32;
                        y2 = hud.y + size;
                        overlaySetPosition(ENTRY_LOCK_RIGHT_TOP, x1, y1);
                        overlaySetPosition(ENTRY_LOCK_LEFT_TOP, x2, y1);
                        overlaySetPosition(ENTRY_LOCK_RIGHT_BOTTOM, x1, y2);
                        overlaySetPosition(ENTRY_LOCK_LEFT_BOTTOM, x2, y2);
                    }
                }
            }
        }
    }

    overlaySetPosition(ENTRY_TARGET_XWING, OFF_SCREEN, 0);
    overlaySetPosition(ENTRY_TARGET_STAR_VIPER, OFF_SCREEN, 0);
    overlaySetPosition(ENTRY_TARGET_TIE_FIGHTER, OFF_SCREEN, 0);
    overlaySetPosition(ENTRY_TARGET_TURRET, OFF_SCREEN, 0);
    overlaySetPosition(ENTRY_TARGET_CORE_OR_BOMBER, OFF_SCREEN, 0);

    /* A new target makes a sound, and the time that it stays in aim is counted.
     * A target that is lost stays on the display for a second. */
    if (lockFade >= 0.0f) {
        lockFade -= gFrameSeconds;
    } else {
        lastTarget = -1;
    }
    if (bestTarget >= 0 && bestTarget == lastTarget) {
        lockTime += gFrameSeconds;
    } else {
        lockTime = 0.0f;
    }
    if (bestTarget >= 0 && bestTarget != lastTarget) {
        soundPlay(SOUND_NEW_TARGET, 6, 0.5f, 32000, 0);
    }
    if (bestTarget < 0 && lastTarget >= 0 && lockFade > 0.0f) {
        bestTarget = lastTarget;
    }

    /* The picture of the target, colored by its health */
    if (bestTarget >= 0) {
        target = &gShipRadarTargets[bestTarget];
        spriteId = -1;

        if (target->kind == KIND_TIE_FIGHTER) {
            type = RADAR_TYPE(target->flags);
            if (type & TIE_TYPE_FIGHTER) {
                spriteId = ENTRY_TARGET_TIE_FIGHTER;
            }
            if (type & TIE_TYPE_STAR_VIPER) {
                spriteId = ENTRY_TARGET_STAR_VIPER;
            }
            if (type & TIE_TYPE_XWING) {
                spriteId = ENTRY_TARGET_XWING;
            }
            if (type & TIE_TYPE_BOMBER) {
                if (gLevel == LEVEL_SKYHOOK_FLIGHT) {
                    spriteId = ENTRY_TARGET_STAR_VIPER;
                } else {
                    spriteId = ENTRY_TARGET_CORE_OR_BOMBER;
                }
            }
        } else if (target->kind == KIND_PROBE) {
            if (target->position[0] * target->position[0]
                    + target->position[1] * target->position[1]
                > 250000.0) {
                spriteId = ENTRY_TARGET_TURRET;
            } else {
                spriteId = ENTRY_TARGET_CORE_OR_BOMBER;
            }
        }

        if (spriteId != -1) {
            hud.alpha = 255;
            if (outside || IS_TURRET_LEVEL) {
                hud.x = (int)(baseX - 31.0f);
                hud.y = (int)(baseY + 251.0f);
            } else {
                hud.x = (int)(139.0f + baseX);
                hud.y = (int)(190.0f + baseY);
            }
            if (gDisplayTargetTime <= 0.0 && lastTarget == bestTarget && lastHealth != target->health) {
                hud.red = 255;
                hud.green = 255;
                hud.blue = 255;
            } else {
                hud.red = (int)((1.0 - (target->health - 0.5) * 2) * 255.0 * lockFade);
                hud.green = (int)(target->health * 2 * 255.0f * lockFade);
                if (hud.red < 0) {
                    hud.red = 0;
                }
                if (hud.red > 255) {
                    hud.red = 255;
                }
                if (hud.green < 0) {
                    hud.green = 0;
                }
                if (hud.green > 255) {
                    hud.green = 255;
                }
                hud.blue = 0;
            }
            sid = spriteId;
            overlaySetPosition(sid, hud.x, hud.y);
            if (hud.alpha > 200) {
                hud.alpha = 200;
            }
            overlaySetColor(sid, hud.red, hud.green, hud.blue, hud.alpha);
            overlayAddFlags(sid, ENTRY_ADDS_AREA);
        }
        lastTarget = bestTarget;
        lastHealth = target->health;
    }

    /* Over the Skyhook: the name and health of the target last hit */
    if (IS_FREE_FLIGHT) {
        if (gDisplayTargetTime > 0.0) {
            overlaySetColor(ENTRY_LINE_1, 255, 255, 0,
                            (unsigned char)((gDisplayTargetTime > 1.0 ? 1.0 : gDisplayTargetTime) * hud.alpha));
            overlaySetPosition(ENTRY_LINE_1, 160, 190);
            if (gShipTargetKind == HIT_CORE) {
                overlaySetText(ENTRY_LINE_1, gTextReactorCore);
            } else if (gShipTargetKind == HIT_STAR_DESTROYER) {
                overlaySetText(ENTRY_LINE_1, gTextStarDestroyer);
            } else {
                overlaySetText(ENTRY_LINE_1, gTextTurret);
            }
            overlaySetColor(ENTRY_LINE_2, 255, 255, 0,
                            (unsigned char)((gDisplayTargetTime > 1.0 ? 1.0 : gDisplayTargetTime) * hud.alpha));
            overlaySetPosition(ENTRY_LINE_2, 160, 200);
            if (gShipTargetKind == HIT_STAR_DESTROYER) {
                formatText(text, "~f3~o~c100%%");
            } else if (gShipTargetKind == HIT_CORE) {
                formatText(text, "~f3~o~c%d%%", gSkyhookCoresLeft * 25);
            } else if (gShipTargetHealth == 0) {
                formatText(text, gTextDestroyed);
            } else {
                /* guess: the same variable again, here the percentage left */
                tiltDistSq = (*gShipTargetHealth / gShipTargetMaxHealth) * 100.0;
                if (tiltDistSq < 0.0f) {
                    tiltDistSq = 0.0f;
                }
                if (tiltDistSq > 100.0f) {
                    tiltDistSq = 100.0f;
                }
                formatText(text, "~f3~o~c%d%%", (int)tiltDistSq);
            }
            overlaySetText(ENTRY_LINE_2, text);
        } else {
            overlaySetPosition(ENTRY_LINE_1, OFF_SCREEN, OFF_SCREEN);
            overlaySetPosition(ENTRY_LINE_2, OFF_SCREEN, OFF_SCREEN);
        }
    }

    /* While the ship is missing or not solid only entries 30 to 33 stay, with gHideDisplay nothing */
    if (ship == 0 || !(ship->radius > 0.0f)) {
        for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
            if (hud.i < ENTRY_SPEAKER || hud.i > ENTRY_STATIC_2) {
                overlaySetPosition(hud.i, OFF_SCREEN, 0);
            }
        }
    } else if (gHideDisplay != 0) {
        for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
            overlaySetPosition(hud.i, OFF_SCREEN, 0);
        }
    }

    if ((IS_FREE_FLIGHT && gShipCraft == CRAFT_TIE) || (IS_FREE_FLIGHT && gShipCraft == CRAFT_XWING)
        || gSkyhookExplosionTime > 0.0 || gDemoTime > 0.0) {
        for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
            overlaySetPosition(hud.i, OFF_SCREEN, 0);
        }
    }
}

/* Updates the ship display, overlay hint sprites, lighting, and projection. */
void shipUpdateDisplay(Ship *ship)
{
    int flags;
    int outside;

    inputReadFlags(&flags);
    outside = nodeGetVisible(ship->bodyNode, 0) != 0;
    shipDrawDisplay(ship, outside);
    overlayUpdate(ENTRY_STATIC_1, ENTRY_STATIC_2);
    shipSetupView(ship, outside);
}

/* The ship: states, weapons and the flight area. */

/* Transitions the ship to a new flight state and runs its entry setup. */
void shipSetState(Ship *ship, int state)
{
    Vec3 forward;
    Vec3 toTarget;
    NoiseMessage message;

    ship->state = state;
    switch (state) {
    case SHIP_FLIES:
        MAKE_SOLID(ship);
        ship->stateTime = 0.0f;
        break;
    case 1:
    case 4:
        break;
    case SHIP_TOO_FAR:
        MAKE_SOLID(ship);
        /* Already turned back to the center: fly on */
        mat4GetRowVec3(ship->matrix, 1, forward);
        toTarget[0] = ship->boundsCenter[0] - ship->matrix[3][0];
        toTarget[1] = ship->boundsCenter[1] - ship->matrix[3][1];
        toTarget[2] = ship->boundsCenter[2] - ship->matrix[3][2];
        vec3Normalize(toTarget);
        if (vec3Dot(forward, toTarget) > 0.5f) {
            shipSetState(ship, SHIP_FLIES);
        }
        break;
    case SHIP_UNARMED:
        MAKE_SOLID(ship);
        break;
    case SHIP_FALLS:
        if (gSkyhookEscapeTime > 0.0) {
            shipUpdateEnding(ship, 1);
            gSkipEpilogue = 1;
        }
        MAKE_UNTOUCHABLE(ship);
        if (ship->isPlayer != 0) {
            cameraMoveTo(CAMERA_SCENE, 0.5f);
            gShipControlLocked = 1;
        }
        gShipFallSpin[0] = RANDOM() * 90.0f;
        gShipFallSpin[1] = RANDOM() * 90.0f;
        gShipFallSpin[2] = RANDOM() * 90.0f;
        gShipFallAngles[2] = 0.0f;
        gShipFallAngles[1] = 0.0f;
        gShipFallAngles[0] = 0.0f;
        ship->fallDuration = 3;
        ship->stateTime = 0.0f;
        ship->rollKick = 10.0f;
        ship->pitchKick = -2.0f;
        message.kind = MESSAGE_KILL_ON_PATH;
        actorSendAll(KIND_TIE_FIGHTER, &message);
        break;
    case SHIP_EXPLODES:
        particleAdd(ship->pose.position, 0, PARTICLE_KIND_FLAME, RANDOM() * 0.2 + 2.0);
        particleAdd(ship->pose.position, 0, PARTICLE_KIND_FLAME, RANDOM() * 0.2 + 2.0);
        particleAdd(ship->pose.position, 0, PARTICLE_KIND_FLAME, RANDOM() * 0.2 + 2.0);
        if (gSkyhookEscapeTime > 0.0) {
            shipUpdateEnding(ship, 1);
            gSkipEpilogue = 1;
        }
        MAKE_UNTOUCHABLE(ship);
        gLives--;
        if (gLives < 0) {
            END_LEVEL(GAME_LOST);
        }
        ship->stateTime = 0.0f;
        break;
    case SHIP_GONE:
        vec3Set(ship->pose.position, -5000.0f, -5000.0f, -5000.0f);
        vec3Set(ship->pose.angles, -5000.0f, -5000.0f, -5000.0f);
        mat4FromPose(ship->matrix, &ship->pose);
        break;
    }
}

/* Fires the ship blasters for the active craft or launches a homing missile. */
void shipFireWeapon(Ship *ship, int weapon)
{
    static unsigned char toggle = 0;    /* guess: D_800E3018 */
    /* guess: cannon pair, matrix rows and branch-local speed limits. */
    Vec3 offset;
    int cannonPair;
    Mat4 matrix;
    float *origin;
    const float *side;
    int outside;
    int fired;
    float speed;

    outside = nodeGetVisible(ship->bodyNode, 0) != 0;
    if (weapon == SHIP_BLASTER) {
        ship->blasterCooldown = 0.3f;
        gShipMuzzleFlash = 1.0f;
        COPY_MATRIX(matrix, ship->matrix);
        if (!outside) {
            origin = matrix[3];
            side = matrix[0];
            vec3AddScaled(origin, origin, 15.0f, side);
        }
        if (IS_FREE_FLIGHT && gShipCraft == CRAFT_XWING) {
            cannonPair = toggle++ & 1;
            if (cannonPair) {
                offset[0] = 12.0f;
                offset[1] = 10.0f;
                offset[2] = 5.6f;
                shotFire(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, SHOT_BOTH_SIDES | SHOT_BY_PLAYER,
                         (Actor *)ship);
                offset[0] = -12.0f;
                offset[1] = 10.0f;
                offset[2] = -5.6f;
                shotFire(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, SHOT_BOTH_SIDES | SHOT_BY_PLAYER,
                         (Actor *)ship);
            } else {
                offset[0] = 12.0f;
                offset[1] = 10.0f;
                offset[2] = -5.6f;
                shotFire(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, SHOT_BOTH_SIDES | SHOT_BY_PLAYER,
                         (Actor *)ship);
                offset[0] = -12.0f;
                offset[1] = 10.0f;
                offset[2] = 5.6f;
                shotFire(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, SHOT_BOTH_SIDES | SHOT_BY_PLAYER,
                         (Actor *)ship);
            }
            soundPlay(SOUND_LASER, 4, 0.5f, 28000, 0);
        } else if (IS_FREE_FLIGHT && gShipCraft == CRAFT_TIE) {
            offset[0] = 0.0f;
            offset[1] = 0.0f;
            offset[2] = -1.0f;
            shotFire(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, SHOT_BOTH_SIDES | SHOT_TIE, (Actor *)ship);
            soundPlay(SOUND_TIE_LASER, 4, 0.25f, 28000, 0);
        } else {
            cannonPair = toggle++ & 1;
            if (cannonPair) {
                offset[0] = 1;
                offset[1] = 10.0f;
                offset[2] = -5.6f;
                shotFire(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, SHOT_BOTH_SIDES | SHOT_BY_PLAYER,
                         (Actor *)ship);
                offset[0] = -1.0f;
                offset[1] = 10.0f;
                offset[2] = -5.6f;
                shotFire(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, SHOT_BOTH_SIDES | SHOT_BY_PLAYER,
                         (Actor *)ship);
            } else {
                offset[0] = 1;
                offset[1] = 10.0f;
                offset[2] = 5.6f;
                shotFire(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, SHOT_BOTH_SIDES | SHOT_BY_PLAYER,
                         (Actor *)ship);
                offset[0] = -1.0f;
                offset[1] = 10.0f;
                offset[2] = 5.6f;
                shotFire(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, SHOT_BOTH_SIDES | SHOT_BY_PLAYER,
                         (Actor *)ship);
            }
            soundPlay(SOUND_SHIP_LASER, 6, 0.25f, 30900, 0);
        }
    } else if (weapon == SHIP_MISSILE && (IS_TURRET_LEVEL || gShipCraft != CRAFT_TIE)) {
        ship->missileCooldown = 1.0f;
        offset[0] = 0.0f;
        offset[1] = 0.0f;
        offset[2] = 0.0f;
        if (gMissileReloadTime <= 0.0) {
            if (gMissilesLeft > 0) {
                /* Both comparisons use doubles, both assignments use float constants. */
                if (IS_TURRET_LEVEL) {
                    const double threshold = 400.0;

                    speed = ship->speed + 50.0;
                    if (speed < threshold) {
                        speed = 200.0f;
                    }
                } else {
                    const double threshold = 450.0;

                    speed = ship->speed + 120.0;
                    if (speed < threshold) {
                        speed = 450.0f;
                    }
                }
                fired = missileFire(ship->matrix, offset, speed, 1, MISSILE_OUTRIDER, ship);
                if (fired) {
                    gMissilesLeft--;
                    if (gMissilesLeft <= 0) {
                        gMissileReloadTime = 15.0f;
                    }
                }
            }
            gMissilesShownTime = 5.0f;
        }
    }
}

/* The flight area: a sphere of 8000 around the origin. */
void shipResetBounds(Ship *ship)
{
    float defaultDist;          /* guess: named reset values */
    float zeroVal;
    Vec3 zero;

    zeroVal = 0.0f;
    zero[0] = zeroVal;
    zero[1] = zeroVal;
    zero[2] = zeroVal;
    defaultDist = 8000.0f;
    ship->boundsRadius = defaultDist;
    COPY3(ship->boundsCenter, zero);
}

/* The ship: main update, steering and the tunnels of the Skyhook. */

/* The least speed at this difficulty, and how far the speed is from there to 500.
 * shipUpdateLate flies with the same limits. */
#define MIN_SPEED (200.0f + 75.0f * (gLevelState.difficulty - 1))
#define SPEED_PART(ship) (((ship)->speed - MIN_SPEED) / (500.0 - MIN_SPEED))

/* Once a frame: the course of the level and its messages, the display, sounds, TIE fighter waves, the states,
 * the cameras and, over the Skyhook, the fire of the Star Destroyer. */
void shipUpdate(Ship *ship)
{
    int flags;
    int fadeAlpha;
    int msgBuf[4];
    Vec3 delta;
    Vec3 sparkPos;
    float dist;
    float pitch;
    float volume;
    int spawnReady;
    static float emptyTime = 0.0f;  /* 0x800E301C, how long the radar has been empty */
    static float spawnTime = 0.0f;  /* 0x800E3020, time since the last wave was due */

    spawnReady = 0;
    /* The level is won a few seconds after the flight has ended.
     * The eyes sit in the cockpit, and the ship has at most 500 health. */
    if (gShipFlightEndTime > 0.0f) {
        gShipFlightEndTime -= gFrameSeconds;
        if (gShipFlightEndTime <= 0.0f && gGameState != GAME_WON) {
            gGameState = GAME_WON;
            fadeStart(2.0f);
        }
    }

    if (IS_FREE_FLIGHT) {
        if (IS_FREE_FLIGHT && gShipCraft == CRAFT_XWING) {
            cameraSetOffset(CAMERA_EYES, 0, 0, 0, 0, 0, 0);
        } else if (IS_FREE_FLIGHT && gShipCraft == CRAFT_TIE) {
            cameraSetOffset(CAMERA_EYES, 0, 0, 0, 0, 0, 0);
        }
        cameraSetOffset(CAMERA_EYES, 23.5f, 6.0f, 0, 0, 0, 0);
    }

    gLevelTime += gFrameSeconds;
    if (gShipIntroTime >= 0.0) {
        shipFinishIntro(ship);
    }
    if (ship->health > 500) {
        ship->health = 500;
    }
    gLevelState.drawFlags |= DRAW_STARS | DRAW_BACKGROUND;

    if (gGameState == GAME_BEGIN) {
        /* The level begins: everything back to its start */
        gShipMessageStep = BRIEF_START;
        gShipMessageDelay = 0;
        overlayResetMessage();
        gShipWarningBeepTime = 0.0f;
        gChosenCamera = NO_CAMERA;
        gShipFlightEndTime = -1.0f;
        gCheatHoldTime = 0.0f;
        gShipBonusLifeTime = 0.0f;
        gFightersDestroyed = 0;
        D_8018FF60 = 0;
        missionSelectByLevel(gLevel);
        if (IS_TURRET_LEVEL) {
            gLevelTime = 0.0;
        }
        if (IS_TURRET_LEVEL) {
            gControlLayout = SLOT.controlLayouts[LAYOUT_OF_TURRET];
            SET_CONTROLS_OPTION(gControlLayout & 0xF);
            optionsApply();
        } else {
            gControlLayout = SLOT.controlLayouts[LAYOUT_OF_SHIP];
            SET_CONTROLS_OPTION(gControlLayout & 0xF);
            optionsApply();
        }
        if (gLevel == LEVEL_ASTEROIDS) {
            gChallengePointsTotal = 6;
        } else {
            gChallengePointsTotal = 0;
        }
        gChallengePoints = 0;
        gLargeAsteroidsSpawned = 0;
        gAsteroidsUntilLarge = 6;
        gShipChallengeTextTime = 0;
        gTieFightersStopped = 0;
        gShipInSkyhook = 0;
        gShipControlLocked = 1;
        /* Some pictures of the display are mirror images of others.
         * The counts of enemies, turrets and cores start anew, and the picture fades in. */
        overlayAddFlags(ENTRY_LOCK_LEFT_TOP, ENTRY_FLIP_X);
        overlayAddFlags(ENTRY_LOCK_RIGHT_BOTTOM, ENTRY_FLIP_Y);
        overlayAddFlags(ENTRY_LOCK_LEFT_BOTTOM, ENTRY_FLIP_X | ENTRY_FLIP_Y);
        overlayAddFlags(6, ENTRY_FLIP_X);
        overlayAddFlags(ENTRY_COCKPIT_RIGHT, ENTRY_FLIP_X);
        overlayAddFlags(ENTRY_COCKPIT_LOWER_LEFT, ENTRY_FLIP_Y);
        overlayAddFlags(ENTRY_COCKPIT_LOWER_RIGHT, ENTRY_FLIP_X | ENTRY_FLIP_Y);
        overlayAddFlags(ENTRY_ARROW_RIGHT, ENTRY_FLIP_X);
        gShipCameraFixed = 0;
        D_800E2FF8 = 0.0f;
        D_800E2FFC = 0.0f;
        gShipCameraDistance = 70.0f;
        gShipCraft = CRAFT_OUTRIDER;
        gSkyhookEscapeTime = -1.0f;
        gSkipEpilogue = 0;
        gDisplayTargetTime = 0.0f;
        gShipTargetHealth = 0;
        gTieFightersLeft = 60;
        gTieBombersLeft = 20;
        MAKE_UNTOUCHABLE(ship);
        msgBuf[0] = MESSAGE_FLIGHT_START;
        actorSend(actorFind(KIND_SHIP_TURRET, 0), msgBuf);
        if (IS_TURRET_LEVEL) {
            if (gLevel == LEVEL_ASTEROIDS) {
                gMissileReloadTime = 30.0f;
            } else {
                gMissileReloadTime = 0;
            }
            gMissilesLeft = 5;
        }
        gSkyhookExplosionTime = -1.0f;
        gSkyhookCoresLeft = 4;
        gSkyhookTurretsLeft = 4;
        if (gLevel == LEVEL_ASTEROIDS) {
            gTieFighterSpawnDelay = 20.0f;
        } else {
            gTieFighterSpawnDelay = 0;
        }
        msgBuf[0] = MESSAGE_RESET;
        actorSendAll(KIND_TIE_FIGHTER, msgBuf);
        actorSendAll(KIND_PROBE, msgBuf);
        if (IS_FREE_FLIGHT) {
            gShipIntroTime = 0;
        }
        gGameState = GAME_FADE_IN;
        fadeStart(0.6f);
        levelFadeIn();
    } else if (gGameState == GAME_FADE_IN) {
        levelFadeIn();
    } else if (gGameState == GAME_WON) {
        levelLeave(TO_NEXT_LEVEL);
    } else if (gGameState == GAME_LOST) {
        levelLeave(TO_GAME_OVER);
    } else {
        /* The mission messages */
        if (IS_TURRET_LEVEL) {
            if (gShipMessageStep == BRIEF_NONE) {
            } else if (gShipMessageStep == BRIEF_START) {
                if (gLevel == LEVEL_ASTEROIDS) {
                    gShipMessageStep++;
                    gShipMessageDelay = 7.0f;
                    overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 6.0f, OVERLAY_TRANSMISSION, gTextFightOffTies);
                } else {
                    gShipMessageStep = BRIEF_NONE;
                    overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 7.0f, OVERLAY_TRANSMISSION, gTextFlyToSkyhook);
                }
            } else if (gShipMessageStep == BRIEF_SECOND) {
                if (gShipMessageDelay < 0.0f) {
                    gShipMessageStep = BRIEF_NONE;
                    overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 6.0f, OVERLAY_TRANSMISSION,
                                       gTextAvoidAsteroids);
                } else {
                    gShipMessageDelay -= gFrameSeconds;
                }
            }
        } else {
            switch (gShipMessageStep) {
            case BRIEF_NONE:
                break;
            case BRIEF_START:
                gShipMessageStep++;
                gShipMessageDelay = 10.0f;
                overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_GREEN, gTextReachedSkyhook);
                break;
            case BRIEF_SECOND:
                if (gShipMessageDelay < 0.0f) {
                    gShipMessageDelay = 6.0f;
                    gShipMessageStep++;
                    overlayShowMessage(ENTRY_SPEAKER_2, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION,
                                       gTextEmpireAttacks);
                } else {
                    gShipMessageDelay -= gFrameSeconds;
                }
                break;
            case BRIEF_THIRD:
                if (gShipMessageDelay < 0.0f) {
                    gShipMessageStep++;
                    overlayShowMessage(ENTRY_SPEAKER_2, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION,
                                       gTextDestroyStationTurrets);
                } else {
                    gShipMessageDelay -= gFrameSeconds;
                }
                break;
            case BRIEF_TURRETS_GONE:
                if (gShipMessageDelay < 0.0f) {
                    gShipMessageStep++;
                    overlayShowMessage(ENTRY_SPEAKER_2, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION,
                                       gTextDestroyPowerCore);
                } else {
                    gShipMessageDelay -= gFrameSeconds;
                }
                break;
            case BRIEF_CORES_GONE:
                if (gShipMessageDelay < 0.0f) {
                    gShipMessageStep++;
                    overlayShowMessage(ENTRY_SPEAKER_2, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION,
                                       gTextGetOutOfHere);
                } else {
                    gShipMessageDelay -= gFrameSeconds;
                }
                break;
            case BRIEF_STATION_EXPLODES:
                if (gShipMessageDelay < 0.0f) {
                    gShipMessageStep++;
                    overlayShowMessage(ENTRY_SPEAKER_2, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION,
                                       gTextWhereIsDash);
                } else {
                    gShipMessageDelay -= gFrameSeconds;
                }
                break;
            }
        }
    }

    if (IS_FREE_FLIGHT) {
        shipUpdateEnding(ship, 0);
        if (gMissileDelay >= 0.0) {
            gMissileDelay -= gFrameSeconds;
        }
    }

    if (ship->state == SHIP_GONE) {
        return;
    }

    if (ship->id == 0) {
        /* Engine sound (higher-pitched with speed, quieter in the cockpit) and the flight area */
        soundSetRange(100.0f, 2000.0f);
        shipUpdateDisplay(ship);
        if (ship->state == SHIP_FALLS) {
            volume = (ship->stateTime / (float)ship->fallDuration) * 7000.0 + 18000.0;
            pitch = ((1.0 - 0.5) * (ship->stateTime / (float)ship->fallDuration) + 0.5)
                  - (ship->pose.angles[1] * 2) / 1440.0f;
            soundPlay(SOUND_FLAME, 6, pitch / 4, (int)volume, 1);
        } else if (ship->state != SHIP_EXPLODES) {
            volume = 21000.0f;
            if (nodeGetVisible(ship->bodyNode, 0) == 0) {
                volume -= 2000.0f;
            }
            pitch = 0.25 + 0.5 * SPEED_PART(ship) - (-ABS(ship->pose.angles[1]) * 2) / 1440.0f;
            soundPlay(SOUND_FLAME, 6, pitch / 4, (int)volume, 1);
        }
        if (ship->state != SHIP_EXPLODES && ship->state != SHIP_FALLS) {
            shipResetBounds(ship);
        }
        if (ship->health <= 0
            && (ship->state == SHIP_FLIES || ship->state == SHIP_UNARMED || ship->state == SHIP_TOO_FAR)) {
            shipSetState(ship, SHIP_FALLS);
        }
    }

    if (ship->isPlayer != 0) {
        if (gTieFighterSpawnDelay > 0.0f) {
            gTieFighterSpawnDelay -= gFrameSeconds;
        }
        if (gTieFighterSpawnDelay < 0.0f) {
            gTieFighterSpawnDelay = 0;
        }
        /* New TIE fighters: over the Skyhook in every frame, on the path after a while, sooner if the radar is empty */
        if (IS_FREE_FLIGHT) {
            Actor *spawnTarget;
            int spawnMsg[8];        /* guess: room for each of the messages, as in missile.c and tie_flight.c */
            /*
             * guess: PAL keeps four words here (0x154..0x163) and two at the same place in the second block
             * (0x128..0x12F) that no instruction touches. Named values which the compiler folds away fit
             * both: the spread, and here also type and count, which the second block has anyway.
             */
            const float spread = 500.0f;
            const float rise = 100.0f;
            int spawnTypes = -1;    /* every type */
            int spawnCount = 4;

            spawnTarget = actorFind(KIND_TIE_FIGHTER, 0);
            SPAWN(spawnMsg)->position[0] = ((float)randomNumber() / 1073741824.0f - 1.0f) * spread;
            SPAWN(spawnMsg)->position[1] = ((float)randomNumber() / 1073741824.0f - 1.0f) * spread;
            SPAWN(spawnMsg)->position[2] = ((float)randomNumber() / 1073741824.0f - 1.0f) * rise;
            vec3Normalize(SPAWN(spawnMsg)->position);
            SPAWN(spawnMsg)->position[0] *= 700.0;
            SPAWN(spawnMsg)->position[1] *= 700.0;
            SPAWN(spawnMsg)->position[2] *= 700.0;
            SPAWN(spawnMsg)->position[0] = SPAWN(spawnMsg)->position[0] + ship->matrix[3][0];
            SPAWN(spawnMsg)->position[1] = SPAWN(spawnMsg)->position[1] + ship->matrix[3][1];
            SPAWN(spawnMsg)->position[2] = SPAWN(spawnMsg)->position[2] + ship->matrix[3][2];
            SPAWN(spawnMsg)->kind = MESSAGE_BEGIN;
            SPAWN(spawnMsg)->type = spawnTypes;
            SPAWN(spawnMsg)->count = spawnCount;
            actorSend(spawnTarget, spawnMsg);
        } else {
            if (gTieFighterSpawnDelay <= 0.0f) {
                if (gLevel == LEVEL_SKYHOOK_FLIGHT) {
                    if (emptyTime > 0.2
                        || spawnTime > (gLevelState.difficulty == EASY ? 6.0
                                        : (gLevelState.difficulty == HARD ? 1.0 : 2.0))) {
                        spawnReady = 1;
                    }
                } else {
                    if (emptyTime > 1.0 || spawnTime > 10.0) {
                        spawnReady = 1;
                    }
                }
            }
            if (spawnReady != 0) {
                Actor *spaceTarget;
                int spaceSpawnMsg[8];
                const float spread = 500.0f;
                const float rise = 100.0f;
                int spawnTypes;
                int spawnCount;
                int availA;
                int availB;

                emptyTime = 0;
                spawnTime = 0;
                /* All destroyed: the level ends */
                if (gTieFightersLeft <= 0 && gTieBombersLeft <= 0
                    && gTieFightersOnRadar <= 0 && gTieBombersOnRadar <= 0) {
                    msgBuf[0] = MESSAGE_BLAST;
                    actorSendAll(KIND_TIE_FIGHTER, msgBuf);
                    msgBuf[0] = MESSAGE_FLIGHT_END;
                    actorSendAll(KIND_SHIP, msgBuf);
                }
                /* The next wave appears 700 from the ship, as long as some are left: one time in four bombers,
                 * else fighters. On the flight to the Skyhook fighters come one at a time. */
                availA = gTieFightersLeft - gTieFightersOnRadar;
                availB = gTieBombersLeft - gTieBombersOnRadar;
                spawnCount = 0;
                if (availA > 0 || availB > 0) {
                    if (RANDOM() > 0.75 || gTieFightersLeft <= 0) {
                        spawnCount = (randomNumber() & 1) + 2;
                        if (spawnCount >= availB) {
                            spawnCount = availB;
                        }
                        spawnTypes = TIE_TYPE_BOMBER;
                    } else {
                        if (gLevel == LEVEL_SKYHOOK_FLIGHT) {
                            spawnCount = 1;
                            spawnTypes = TIE_TYPE_FIGHTER | TIE_TYPE_STAR_VIPER;
                        } else {
                            spawnCount = (randomNumber() & 1) + 3;
                            if (spawnCount >= availA) {
                                spawnCount = availA;
                            }
                            spawnTypes = TIE_TYPE_FIGHTER | TIE_TYPE_STAR_VIPER;
                        }
                    }
                }
                if (spawnCount > 0) {
                    spaceTarget = actorFind(KIND_TIE_FIGHTER, 0);
                    SPAWN(spaceSpawnMsg)->position[0] = ((float)randomNumber() / 1073741824.0f - 1.0f) * spread;
                    SPAWN(spaceSpawnMsg)->position[1] = ((float)randomNumber() / 1073741824.0f - 1.0f) * spread;
                    SPAWN(spaceSpawnMsg)->position[2] = ((float)randomNumber() / 1073741824.0f - 1.0f) * rise;
                    vec3Normalize(SPAWN(spaceSpawnMsg)->position);
                    SPAWN(spaceSpawnMsg)->position[0] *= 700.0;
                    SPAWN(spaceSpawnMsg)->position[1] *= 700.0;
                    SPAWN(spaceSpawnMsg)->position[2] *= 700.0;
                    SPAWN(spaceSpawnMsg)->position[0] = SPAWN(spaceSpawnMsg)->position[0] + ship->matrix[3][0];
                    SPAWN(spaceSpawnMsg)->position[1] = SPAWN(spaceSpawnMsg)->position[1] + ship->matrix[3][1];
                    SPAWN(spaceSpawnMsg)->position[2] = SPAWN(spaceSpawnMsg)->position[2] + ship->matrix[3][2];
                    SPAWN(spaceSpawnMsg)->kind = MESSAGE_BEGIN;
                    SPAWN(spaceSpawnMsg)->type = spawnTypes;
                    SPAWN(spaceSpawnMsg)->count = spawnCount;
                    actorSend(spaceTarget, spaceSpawnMsg);
                }
            }
        }

        if (ship->state == SHIP_FLIES || ship->state == SHIP_UNARMED) {
            delta[0] = ship->boundsCenter[0] - ship->matrix[3][0];
            delta[1] = ship->boundsCenter[1] - ship->matrix[3][1];
            delta[2] = ship->boundsCenter[2] - ship->matrix[3][2];
            dist = vec3Length(delta);
            vec3Normalize(delta);
            if (dist > ship->boundsRadius) {
                shipSetState(ship, SHIP_TOO_FAR);
            }
        }

        /* The cover: black after a new start, orange after a hit */
        if (gShipRespawnFade > -0.5) {
            if (gChosenCamera > 0) {
                cameraSwitch(gChosenCamera);
            }
            gShipRespawnFade -= gFrameSeconds;
            fadeAlpha = (int)(((double)gShipRespawnFade * 1) * 255.0);
            if (fadeAlpha < 0) {
                fadeAlpha = 0;
            }
            if (fadeAlpha > 255) {
                fadeAlpha = 255;
            }
            if (gGameState == GAME_RUNS && gSkyhookExplosionTime < 0.0) {
                overlaySetPosition(COVER_RED_GREEN, 0, 0);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, (short)fadeAlpha);
            }
        } else if (gShipHitFlash > -0.5) {
            gShipHitFlash -= gFrameSeconds;
            fadeAlpha = (int)(((double)gShipHitFlash * 1) * 255.0);
            if (fadeAlpha < 0) {
                fadeAlpha = 0;
            }
            if (fadeAlpha > 255) {
                fadeAlpha = 255;
            }
            if (gGameState == GAME_RUNS && gSkyhookExplosionTime < 0.0) {
                overlaySetPosition(COVER_RED_GREEN, 255, 128);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, (short)fadeAlpha);
            }
        }

        /* The weapons get ready again, the blaster sooner when its button is let go.
         * The camera of the turret slides up or down. */
        if (gDisplayTargetTime >= 0.0) {
            gDisplayTargetTime -= gFrameSeconds;
        }
        inputReadFlags(&flags);
        if (!BUTTON(fighter.fire) && ship->blasterCooldown > 0.1) {
            ship->blasterCooldown = 0.1f;
        }
        if (ship->blasterCooldown > 0.0) {
            ship->blasterCooldown -= gFrameSeconds;
        }
        if (gShipMuzzleFlash > 0.0) {
            gShipMuzzleFlash -= gFrameSeconds;
        }
        if (ship->missileCooldown > 0.0) {
            ship->missileCooldown -= gFrameSeconds;
        }
        if (gShipCameraSlideDirection < 0) {
            if (gShipCameraSlide > 0.0) {
                gShipCameraSlide += gShipCameraSlideDirection * 2.0 * gFrameSeconds;
            } else {
                gShipCameraSlideDirection = 0;
            }
        } else if (gShipCameraSlideDirection > 0) {
            if (gShipCameraSlide < 1.0) {
                gShipCameraSlide += gShipCameraSlideDirection * 2.0 * gFrameSeconds;
            } else {
                gShipCameraSlideDirection = 0;
            }
        }

        switch (ship->state) {
        case SHIP_FLIES:
            ship->stateTime += gFrameSeconds;
            break;
        case SHIP_FALLS:
            MAKE_UNTOUCHABLE(ship);
            ship->stateTime += gFrameSeconds;
            if (randomNumber() & 1) {
                particleAdd(ship->pose.position, 0, PARTICLE_KIND_FLAME, RANDOM() * 0.2 + 2.0);
            }
            if ((randomNumber() & 3) == 0) {
                COPY3(sparkPos, ship->pose.position);
                sparkPos[0] += (RANDOM() - 0.5) * 2;
                sparkPos[1] += (RANDOM() - 0.5) * 2;
                sparkPos[2] += (RANDOM() - 0.5) * 2;
                particleAdd(sparkPos, 0, PARTICLE_KIND_EXPLOSION, RANDOM() * 1 + 1.0);
                soundPlay(SOUND_SHIP_HIT, 6, (RANDOM() * (1.0 - 0.7) + 0.7) * 0.25, 32000, 0);
            }
            if (IS_FREE_FLIGHT) {
                COPY3(sparkPos, ship->pose.position);
                particleAdd(sparkPos, 0, PARTICLE_KIND_PUFF, 50.0f);
                shipSetState(ship, SHIP_EXPLODES);
                soundPlay(SOUND_EXPLOSION, 6, (RANDOM() * (1.0 - 0.7) + 0.7) * 0.25, 32000, 0);
            }
            if (ship->stateTime > (float)ship->fallDuration) {
                shipSetState(ship, SHIP_EXPLODES);
                soundPlay(SOUND_EXPLOSION, 6, (RANDOM() * (1.0 - 0.7) + 0.7) * 0.25, 32000, 0);
            }
            gShipFallAngles[0] = gShipFallAngles[0] + gShipFallSpin[0] * gFrameSeconds;
            gShipFallAngles[1] = gShipFallAngles[1] + gShipFallSpin[1] * gFrameSeconds;
            gShipFallAngles[2] = gShipFallAngles[2] + gShipFallSpin[2] * gFrameSeconds;
            break;
        case SHIP_EXPLODES:
            ship->stateTime += gFrameSeconds;
            if (ship->isPlayer != 0) {
                if (ship->stateTime < 3.0 * 1.1) {
                    cameraMoveTo(CAMERA_SCENE, 0.5f);
                    if (ship->stateTime < 3.0) {
                        fadeAlpha = (int)((ship->stateTime / 3.0) * 255.0);
                        if (fadeAlpha < 0) {
                            fadeAlpha = 0;
                        }
                        if (fadeAlpha > 255) {
                            fadeAlpha = 255;
                        }
                        if (gGameState == GAME_RUNS && gSkyhookExplosionTime < 0.0) {
                            overlaySetPosition(COVER_RED_GREEN, 0, 0);
                            overlaySetPosition(COVER_BLUE_ALPHA, 0, (short)fadeAlpha);
                        }
                    }
                } else {
                    if (gGameState == GAME_RUNS && gSkyhookExplosionTime < 0.0) {
                        overlaySetPosition(COVER_RED_GREEN, 0, 0);
                        overlaySetPosition(COVER_BLUE_ALPHA, 0, 255);
                    }
                    shipSetState(ship, SHIP_FLIES);
                    ship->health = 500;
                    gMissilesLeft = 5;
                    gShipRespawnFade = 1.5f;
                    gDisplayTargetTime = 0;
                    SET3(ship->pose.position, -880.0f, 7074.0f, -737.0f);
                    SET3(ship->pose.angles, 195.0f, 0, 0);
                    mat4FromPose(ship->matrix, &ship->pose);
                    SHOW_NODE(ship->bodyNode);
                    if (ship->shadow != 0) {
                        SHOW_NODE(ship->shadow);
                    }
                }
            }
            break;
        }
    } else {
        /*
         * guess: the part for ships that the player does not fly, as speederUpdate in speeder.c has one at
         * the same place, before the test of the id. Here it is empty: PAL only jumps over one instruction (8009A2B8).
         */
    }

    if (ship->id == 0) {
        int i;

        /* Count the fighters and bombers on the radar and how long it has been empty.
         * It is filled anew in every frame. */
        gTieFightersOnRadar = 0;
        gTieBombersOnRadar = 0;
        for (i = 0; i < gShipRadarCount; i++) {
            int f = RADAR_TYPE(gShipRadarTargets[i].flags);
            if (f & TIE_TYPE_FIGHTER) {
                gTieFightersOnRadar++;
            } else if (f & TIE_TYPE_BOMBER) {
                gTieBombersOnRadar++;
            }
        }
        spawnTime += gFrameSeconds;
        if (gShipRadarCount == 0) {
            emptyTime += gFrameSeconds;
        } else {
            emptyTime = 0;
        }
        gShipWarningDistanceSquared = 100000000.0f;
        gShipWarningSource = 0;
        gShipRadarCount = 0;

        /* In turret levels the first stick move or button press gives the player control */
        if (IS_TURRET_LEVEL && gShipControlLocked != 0 && IS_SOLID(ship)
            && ship->state != SHIP_FALLS && ship->state != SHIP_EXPLODES) {
            if (STICK_X > 0.1 || -STICK_X > 0.1 || STICK_Y > 0.1 || -STICK_Y > 0.1
                || KEY(PAD_UP) != 0 || KEY(PAD_DOWN) != 0
                || KEY(PAD_LEFT) != 0 || KEY(PAD_RIGHT) != 0
                || KEY(PAD_C_UP) != 0 || KEY(PAD_C_DOWN) != 0
                || KEY(PAD_C_RIGHT) != 0 || KEY(PAD_C_LEFT) != 0
                || KEY(PAD_A) != 0 || KEY(PAD_B) != 0
                || KEY(PAD_L) != 0 || KEY(PAD_R) != 0
                || KEY(PAD_Z) != 0) {
                if (gChosenCamera > 0) {
                    cameraMoveTo(gChosenCamera, 0.5f);
                } else {
                    cameraMoveTo(CAMERA_AROUND, 0.5f);
                }
                gShipControlLocked = 0;
            }
        }

        /* The camera buttons, and over the Skyhook the cheat that changes the craft */
        if (ship->state != SHIP_FALLS && ship->state != SHIP_EXPLODES && gShipRespawnFade <= -0.5) {
            if (IS_TURRET_LEVEL) {
                if (IS_SOLID(ship)) {
                    if (BUTTON(turret.view)) {
                        if (gCameraButtonDelay == 0) {
                            gShipControlLocked = 0;
                            if (gCameraIndex == CAMERA_AROUND) {
                                cameraMoveTo(CAMERA_EYES, 0.5f);
                                gChosenCamera = CAMERA_EYES;
                                D_8018FF60 = 0;
                            } else if (gCameraIndex == CAMERA_EYES || gCameraIndex == CAMERA_FREE) {
                                cameraMoveTo(CAMERA_AROUND, 0.5f);
                                gChosenCamera = CAMERA_AROUND;
                            }
                        }
                        gCameraButtonDelay = 2;
                    } else {
                        if (gCameraButtonDelay > 0) {
                            gCameraButtonDelay--;
                        }
                        if (BUTTON(camera[0])) {
                            gShipControlLocked = 0;
                            cameraMoveTo(CAMERA_EYES, 0.5f);
                            gChosenCamera = CAMERA_EYES;
                            D_8018FF60 = 0;
                        } else if (BUTTON(camera[1])) {
                            gShipControlLocked = 0;
                            cameraMoveTo(CAMERA_AROUND, 0.5f);
                            gChosenCamera = CAMERA_AROUND;
                            D_8018FF60 = 0;
                        }
                    }
                }
            } else {
                /* The view button goes in and out of the cockpit, which only the Outrider has.
                 * Held for five seconds it changes the craft, once that secret is unlocked. */
                if (secretIsUnlocked(SECRET_CRAFT) && BUTTON(fighter.view)) {
                    gCheatHoldTime += gFrameSeconds;
                    if (gCheatHoldTime > 5.0) {
                        soundPlay(SOUND_POWER_UP, 4, 0.2f, 30000, 0);
                        gShipCraft++;
                        gShipCraft %= CRAFT_COUNT;
                        cameraMoveTo(CAMERA_AROUND, 0.5f);
                        gCheatHoldTime = 0;
                    }
                } else {
                    gCheatHoldTime = 0;
                }
                if (BUTTON(fighter.view)) {
                    gShipCameraFixed = 0;
                    if (gCameraButtonDelay == 0) {
                        if (gCameraIndex == CAMERA_AROUND || gCameraIndex == CAMERA_SCENE
                            || gCameraIndex == CAMERA_NEAR || gCameraIndex == CAMERA_BEHIND) {
                            if ((IS_TURRET_LEVEL || gShipCraft != CRAFT_XWING)
                                && (IS_TURRET_LEVEL || gShipCraft != CRAFT_TIE)) {
                                cameraMoveTo(CAMERA_EYES, 0.5f);
                                gChosenCamera = CAMERA_EYES;
                                D_8018FF60 = 0;
                            }
                        } else if (gCameraIndex == CAMERA_EYES || gCameraIndex == CAMERA_FREE) {
                            cameraMoveTo(CAMERA_AROUND, 0.5f);
                            gChosenCamera = CAMERA_AROUND;
                        }
                    }
                    gCameraButtonDelay = 2;
                } else {
                    if (gCameraButtonDelay > 0) {
                        gCameraButtonDelay--;
                    }
                    if (BUTTON(camera[2])) {
                        gShipCameraFixed = 0;
                        cameraSwitch(CAMERA_FREE);
                    } else if (BUTTON(camera[3])) {
                        gShipCameraFixed = 1;
                        cameraSwitch(CAMERA_FREE);
                    } else if (BUTTON(camera[0])) {
                        gShipCameraDistance -= gFrameSeconds * 100.0;
                        if (gShipCameraDistance < 50.0) {
                            gShipCameraDistance = 50.0f;
                        }
                        gShipCameraFixed = 0;
                        cameraSwitch(CAMERA_FREE);
                    } else if (BUTTON(camera[1])) {
                        gShipCameraDistance += gFrameSeconds * 100.0;
                        if (gShipCameraDistance > 150.0) {
                            gShipCameraDistance = 150.0f;
                        }
                        gShipCameraFixed = 0;
                        cameraSwitch(CAMERA_FREE);
                    }
                }
            }
        }

        /* The camera of the turret slides up and down.
         * Over the Skyhook the camera is farther behind the ship the faster it flies. */
        if (IS_TURRET_LEVEL) {
            float offsetZ;

            offsetZ = (gShipCameraSlide - 0.5) * -40.0;
            cameraSetOffset(CAMERA_AROUND, 0, -45.0f, offsetZ, 0, 0, 0);
        } else {
            DistanceMessage distMsg;
            float distance;
            float minSpeed;

            distance = 50.0f;
            if (BUTTON(fighter.decelerate)) {
                distance -= 6.0f;
            }
            if (BUTTON(fighter.decelerate)) {
                distance -= 6.0f;
            }
            /*
             * The speed formula below supersedes the button-based camera distance. PAL keeps both brake
             * subtractions and the boost test at 8009ABD0. guess: the boost increment follows the speeder,
             * the unit scale follows the 'dist' messages in human.c and rail_player.c.
             * Neither constant survives in the instructions.
             */
            if (BUTTON(fighter.accelerate)) {
                distance += 20.0f;
            }
            distance *= 1;
            minSpeed = 200.0f;
            minSpeed += 75.0f * (gLevelState.difficulty - 1);
            distance = ((ship->speed - minSpeed) / (500.0 - minSpeed)) * 70.0 + 60.0;
            distMsg.kind = MESSAGE_SET_DISTANCE;
            distMsg.distances[0] = distance;
            actorSend(actorFind(KIND_CHASER, 0), &distMsg);
        }
    }

    /* Over the Skyhook the Star Destroyer at (6000, -6000) fires, harder the nearer the ship is. */
    if (IS_FREE_FLIGHT && gSkyhookExplosionTime < 0.0 && gShipInSkyhook == 0) {
        float distSq;
        Mat4 hazardPlace;

        mat4Translation(hazardPlace, 6000.0f, -6000.0f, 0);
        distSq = (hazardPlace[3][0] - ship->matrix[3][0]) * (hazardPlace[3][0] - ship->matrix[3][0])
               + (hazardPlace[3][1] - ship->matrix[3][1]) * (hazardPlace[3][1] - ship->matrix[3][1])
               + (hazardPlace[3][2] - ship->matrix[3][2]) * (hazardPlace[3][2] - ship->matrix[3][2]);
        if (distSq < 9000000.0f) {
            enemyShipFire(ship->matrix, hazardPlace, 5.0f, 2.0f, 20.0f);
        } else if (distSq < 25000000.0f) {
            enemyShipFire(ship->matrix, hazardPlace, 5.0f, 8.0f, 10.0f);
        } else {
            Mat4 hazardPos;

            mat4Translation(hazardPos, RANDOM() * 2000.0 + (-1000.0), RANDOM() * 2000.0 + (-1000.0), -1500.0f);
            enemyShipFire(hazardPos, hazardPlace, 5.0f, 8.0f, 10.0f);
        }
    }
}

/*
 * guess: these three values belonged to the fighter update. IDO puts them behind the
 * statics of shipDrawDisplay only if they are defined after that function.
 */
float gShipRollRate;            /* smoothed ship roll rate in degrees per second */
float gShipPitchRate;           /* smoothed ship pitch rate in degrees per second */
float gShipYawRate;             /* smoothed ship yaw rate in degrees per second */

#define FABS(x) ((x) < 0.0 ? -(x) : (x))

/* Applies steering input, hit knockback, and auto-leveling to ship orientation. */
void shipSteer(Ship *ship)
{
    float roll;
    float pitch;
    float yaw;
    float speedScale;
    float turn;
    float pitchDelta;
    Mat4 rotMat;
    Vec3 savedPos;
    int dampRoll = 0;
    int dampPitch = 0;
    float dir;

    if (ship->state == SHIP_FALLS) {
        return;
    }

    /* 0 and not 0.0f as below: IDO keeps them as two constants, and only this way each gets the register of PAL. */
    yaw = 0;
    roll = 0;
    pitch = 0;
    speedScale = 1.0f;
    if (IS_FREE_FLIGHT && gShipCraft == CRAFT_XWING) {
        speedScale = 1.5f;
    } else if (IS_FREE_FLIGHT && gShipCraft == CRAFT_TIE) {
        speedScale = 2.0f;
    }

    /* The stick turns the ship, which leans into the turn. With the roll button held it rolls instead.
     * With the advanced controls it leans only while the autolevel button is held. */
    if (gNameIsWolfy == 0) {
        if (BUTTON(left) || BUTTON(right) || FABS(STICK_X) > 0.2) {
            turn = STICK_X * 1.2;
            if (BUTTON(left)) {
                turn = -1.0f;
            }
            if (BUTTON(right)) {
                turn = 1.0f;
            }
            if (CONTROLS.advancedFlight != 0) {
                if (BUTTON(fighter.autolevel)) {
                    if (!BUTTON(fighter.roll)) {
                        yaw += -turn * 80.0f * speedScale;
                        roll -= (-turn * 80.0f * speedScale) * 1.0;
                        pitch += (ABS(turn) * 80.0f * speedScale) * 0.1;
                    } else {
                        roll = turn * 120.0f * speedScale;
                    }
                } else {
                    if (!BUTTON(fighter.roll)) {
                        yaw += -turn * 80.0f * speedScale;
                    } else {
                        roll = turn * 120.0f * speedScale;
                    }
                }
            } else {
                if (!BUTTON(fighter.roll)) {
                    yaw += -turn * 80.0f * speedScale;
                    roll -= (-turn * 80.0f * speedScale) * 1.0;
                    pitch += (ABS(turn) * 80.0f * speedScale) * 0.1;
                } else {
                    roll = turn * 120.0f * speedScale;
                }
            }
        }

        /* The stick pitches the ship. With the standard controls an option turns that round. Unless the player pitches
         * or rolls it, the ship levels out, with the advanced controls only while the autolevel button is held. */
        pitchDelta = 0.0f;
        if (FABS(STICK_Y) > 0.2) {
            pitchDelta += (100.0f * speedScale) * -(STICK_Y * 1.2);
        }
        if (BUTTON(back)) {
            pitchDelta += 100.0f * speedScale;
        }
        if (BUTTON(forward)) {
            pitchDelta += -100.0f * speedScale;
        }
        if (CONTROLS.invertedFlight != 0 && CONTROLS.advancedFlight == 0) {
            pitchDelta = -pitchDelta;
        }
        pitch += pitchDelta;
        if (CONTROLS.advancedFlight != 0) {
            if (BUTTON(fighter.autolevel) && STICK_Y < 0.2 && -STICK_Y < 0.2) {
                dampRoll = 1;
            }
        } else {
            if (!BUTTON(fighter.roll) && STICK_Y < 0.2 && -STICK_Y < 0.2) {
                dampRoll = 1;
            }
        }
    } else {
        /* With the secret slot name the stick rolls the ship, left and right turn it, and C up levels it out. */
        if (FABS(STICK_X) > 0.2) {
            turn = STICK_X * 1.2;
            roll = turn * 120.0f * speedScale;
        }
        if (BUTTON(right)) {
            dir = -1.0f;
            yaw += dir * 80.0f * speedScale;
            roll -= (dir * 80.0f * speedScale) / 3.0f;
        }
        if (BUTTON(left)) {
            dir = 1.0f;
            yaw += dir * 80.0f * speedScale;
            roll -= (dir * 80.0f * speedScale) / 3.0f;
        }
        if (FABS(STICK_Y) > 0.2) {
            pitch = -(STICK_Y * 1.2) * (100.0f * speedScale);
        }
        if (BUTTON(back)) {
            pitch = 100.0f * speedScale;
        }
        if (BUTTON(forward)) {
            pitch = -100.0f * speedScale;
        }
        if (KEY(PAD_C_UP) != 0) {
            dampRoll = 1;
            dampPitch = 1;
        }
    }

    /* The ship follows the controls with a delay. A hit throws it around for a moment.
     * Leveling out takes away a tenth of the angle in each frame. */
    gShipYawRate = (4.0f * gShipYawRate + yaw) / 5.0f;
    gShipRollRate = (4.0f * gShipRollRate + roll) / 5.0f;
    gShipPitchRate = (4.0f * gShipPitchRate + pitch) / 5.0f;
    gShipRollRate += ship->rollKick;
    if (ship->rollKick > 0.0f) {
        ship->rollKick -= 80.0f;
        if (ship->rollKick < 0.0f) {
            ship->rollKick = 0;
        }
    } else {
        ship->rollKick += 80.0f;
        if (ship->rollKick > 0.0f) {
            ship->rollKick = 0;
        }
    }
    gShipPitchRate += ship->pitchKick;
    if (ship->pitchKick > 0.0f) {
        ship->pitchKick -= 20.0f;
        if (ship->pitchKick < 0.0f) {
            ship->pitchKick = 0;
        }
    } else {
        if (ship->state != SHIP_FALLS) {
            ship->pitchKick += 20.0f;
        }
        if (ship->pitchKick > 0.0f) {
            ship->pitchKick = 0;
        }
    }

    mat4FromAngles(rotMat, (float)(gShipYawRate * gFrameSeconds), (float)(gShipPitchRate * gFrameSeconds),
                   (float)(gShipRollRate * gFrameSeconds));
    COPY3(savedPos, ship->pose.position);
    mat4PreMultiply(ship->matrix, rotMat);
    COPY3(ship->matrix[3], savedPos);
    mat4ToPose(ship->matrix, &ship->pose);
    if (dampRoll) {
        ship->pose.angles[2] *= 0.9;
    }
    if (dampPitch) {
        ship->pose.angles[1] *= 0.9;
    }
    mat4FromPose(ship->matrix, &ship->pose);
}

/* Tracks Skyhook tunnel entry, culls tunnel parts, and breaks them during explosion. */
void shipUpdateTunnels(Ship *ship)
{
    Vec3 pos;
    unsigned char visible[12];
    int region;
    int i;
    float distSq;

    if (IS_TURRET_LEVEL) {
        return;
    }

    /* The ship is inside the Skyhook once it is deep in an arm or the middle,
     * and outside again only when it is well away from them. */
    pos[0] = ship->matrix[3][0];
    pos[1] = ship->matrix[3][1];
    pos[2] = 0.0f;
    distSq = pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2];
    if (distSq > 23040000.0) {
        gShipInSkyhook = 0;
    } else {
        COPY3(pos, ship->matrix[3]);
        {
            int inside = skyhookPushOut(pos, 1.2f, &region);
            if (inside == 0) {
                gShipInSkyhook = 0;
            } else {
                COPY3(pos, ship->matrix[3]);
                inside = skyhookPushOut(pos, 0.6f, &region);
                if (inside != 0) {
                    gShipInSkyhook = 1;
                }
            }
        }
    }

    /* The TIE fighters stop while the ship is inside and once the cores are gone.
     * While there are cores, parts of the arms that the ship is not near are hidden. */
    for (i = 0; i < 12; i++) {
        visible[i] = 1;
    }
    gTieFightersStopped = 0;
    if (gSkyhookCoresLeft <= 0) {
        gTieFightersStopped = 1;
    } else if (gShipInSkyhook != 0) {
        visible[2] = 0;
        visible[3] = 0;
        gTieFightersStopped = 1;
        overlaySetPosition(ENTRY_TARGET_TURRET, OFF_SCREEN, OFF_SCREEN);
        if (region & SKYHOOK_NORTH_WEST) {
            visible[6] = 0;
            visible[7] = 0;
            visible[8] = 0;
            visible[9] = 0;
            visible[10] = 0;
            visible[11] = 0;
        }
        if (region & SKYHOOK_NORTH_EAST) {
            visible[4] = 0;
            visible[5] = 0;
            visible[8] = 0;
            visible[9] = 0;
            visible[10] = 0;
            visible[11] = 0;
        }
        if (region & SKYHOOK_SOUTH_EAST) {
            visible[6] = 0;
            visible[7] = 0;
            visible[4] = 0;
            visible[5] = 0;
            visible[10] = 0;
            visible[11] = 0;
        }
        if (region & SKYHOOK_SOUTH_WEST) {
            visible[6] = 0;
            visible[7] = 0;
            visible[8] = 0;
            visible[9] = 0;
            visible[4] = 0;
            visible[5] = 0;
        }
    } else {
        overlaySetPosition(ENTRY_TARGET_CORE_OR_BOMBER, OFF_SCREEN, OFF_SCREEN);
        if (region & SKYHOOK_NORTH_WEST) {
            visible[6] = 0;
            visible[8] = 0;
            visible[10] = 0;
        }
        if (region & SKYHOOK_NORTH_EAST) {
            visible[4] = 0;
            visible[8] = 0;
            visible[10] = 0;
        }
        if (region & SKYHOOK_SOUTH_EAST) {
            visible[6] = 0;
            visible[4] = 0;
            visible[10] = 0;
        }
        if (region & SKYHOOK_SOUTH_WEST) {
            visible[6] = 0;
            visible[8] = 0;
            visible[4] = 0;
        }
    }

    /* Once the cores are gone the tunnels flicker.
     * About ten seconds into the explosion the parts shake for a second each and disappear, one after the other. */
    for (i = 0; i < 12; i++) {
        if (ship->tunnelParts[i] != 0) {
            if (visible[i]) {
                SHOW_NODE(ship->tunnelParts[i]);
            } else {
                HIDE_NODE(ship->tunnelParts[i]);
            }
            if (gSkyhookCoresLeft <= 0) {
                if (gSkyhookExplosionTime < 0.0) {
                    nodeDisturbVertices((DrawNode *)ship->tunnelParts[i], 0);
                } else {
                    float t = 10.0 - i * 0.1;
                    float tEnd = t + 1.0;
                    if (gSkyhookExplosionTime > tEnd) {
                        HIDE_NODE(ship->tunnelParts[i]);
                    } else if (gSkyhookExplosionTime > t) {
                        SHOW_NODE(ship->tunnelParts[i]);
                        nodeDisturbVertices((DrawNode *)ship->tunnelParts[i], SHAKE_VERTICES);
                    } else {
                        nodeDisturbVertices((DrawNode *)ship->tunnelParts[i], 0);
                    }
                }
            }
        }
    }
}

/* The ship: late update (motion, collisions, weapons), drawing and messages. */

/* Cruise and the upper limit use doubles, the speed assignments use floats. */
#define MAX_SPEED 500.0f

/*
 * Flies the ship on: speed, one step ahead, steering, walls, and what it rams. Then its moving parts, the weapons, the
 * escape from the Skyhook, and the camera that looks at the ship.
 */
void shipUpdateLate(Ship *ship)
{
    /* guess: which of the flight, collision and sound settings had local names. */
    Pose prevPose;
    float targetSpeed, distance, boundaryScale;
    const float pathSpeed = 330.0f;
    const double speedLimit = MAX_SPEED;
    const double speedEase = 0.2;
    const float wreckSpeed = 5.0f, idleSpeed = 0.01f;
    float impact;
    Vec3 forward;
    const float noseOffset = 1.5f, tailOffset = -1.5f;
    const float referenceRadius = 15.0f;
    Vec3 areaPos;

    int i;
    const double crashOverrun = 1.0;   /* advance past the end of the fall */
    const double glowGain = 0.8, glowSpeed = 250.0;
    const float glowScale = 1.4f;
    const double flicker = 0.15;
    double flickerAmount;
    const float glowUnits = 1000.0f;  /* shipDraw divides partAngles[0] by this */
    float glowValue;
    const int fullTurn = 360;
    Mat4 spinMatrix;
    Vec3 normal;
    Vec3 slope;
    const int viewId = CAMERA_FREE;
    const int spaceTarget = 0, areaTarget = 0x10;
    Vec3 aimDir;
    Vec3 oldDir;
    const double midpointWeight = 0.5;
    const double minAlignment = 0.707;
    const double pitchScale = 0.25;
    float testRad;

    int flags;
    const int FOLLOW_PATH = SHIP_RIDES_TURRET;
    /* The states once more: the frame of PAL has room for these constants. */
    const int FLIES = SHIP_FLIES, TOO_FAR = SHIP_TOO_FAR, FALLS = SHIP_FALLS, EXPLODES = SHIP_EXPLODES,
              GONE = SHIP_GONE;
    const float flightRadius = 12000.0f;
    const double outerLimit = 4000.0, innerLimit = 2000.0;
    const double escapeTime = 1.0;
    const double scrapeDamage = 10.0, scrapeSpread = 20.0 - 10.0;

    const int contactSound = SOUND_CRASH;
    const double contactPitchLow = 0.25, contactPitchSpread = 0.5 - 0.25;
    const int contactVolume = 32700;
    double contactPitch;
    const int hitSound = SOUND_SHIP_HIT;
    const double hitPitchLow = 0.7, hitPitchSpread = 1.0 - 0.7;
    const int hitVolume = 32000;
    double hitPitch;
    const int contactPriority = 6, hitPriority = 7;
    const float sparkScale = 1.0f;

    Actor *traceActor;
    Area *hitArea;
    float traceDistance;
    const double radiusScale = 1.1, noseScale = 1.01;
    float noseRad;
    const float fighterDamage = 20.0f, heavyDamage = 300.0f, scoutDamage = 150.0f;
    const float tieDamage = 5.0f, impactDamage = 100.0f, probeDamage = 50000.0f;
    Vec3 newDir;
    Vec3 after[3];
    Vec3 before[3];
    float yaw;
    float pitch;
    float damage;
    ImpactMessage message;
    float depth;
    Vec3 push;
    const int lockoutSound = SOUND_NOT_READY;
    const float lockoutPitch = 0.375f;
    const int lockoutVolume = 30000;
    Actor *hitActor;

    if (IS_FREE_FLIGHT && gSkyhookExplosionTime > 0.0) {
        shipUpdateTunnels(ship);
        return;
    }
    if (ship->state == GONE) {
        return;
    }

    /* On its path the ship goes along with the turret.
     * Over the Skyhook the player speeds it up or brakes it, else it flies at a middle speed. */
    if (ship->flags & FOLLOW_PATH) {
        if (ship->turret != 0) {
            COPY_MATRIX(ship->matrix, ship->turret->matrix);
            mat4ToPose(ship->matrix, &ship->pose);
            ship->speed = pathSpeed;
        }
    } else if (ship->isPlayer == 0) {
    } else {
        inputReadFlags(&flags);
        COPY3(prevPose.position, ship->pose.position);
        COPY3(prevPose.angles, ship->pose.angles);
        targetSpeed = (MIN_SPEED + speedLimit) / 2;
        /* The brake test repeats on each path (0x8009BE08 and 0x8009BE34). */
        if (BUTTON(fighter.accelerate) && (BUTTON(fighter.decelerate) || BUTTON(fighter.decelerate))) {
        } else if (BUTTON(fighter.accelerate)) {
            targetSpeed = MAX_SPEED;
        } else if (BUTTON(fighter.decelerate) || BUTTON(fighter.decelerate)) {
            targetSpeed = MIN_SPEED;
        }
        targetSpeed = ship->speed + (targetSpeed - ship->speed) * speedEase;
        if (targetSpeed < MIN_SPEED) {
            targetSpeed = MIN_SPEED;
        }
        if (targetSpeed > speedLimit) {
            targetSpeed = MAX_SPEED;
        }
        if (targetSpeed - ship->speed > ship->accel) {
            ship->speed += ship->accel;
        } else {
            ship->speed = targetSpeed;
        }
        if (targetSpeed - ship->speed < -ship->decel) {
            ship->speed -= ship->decel;
        } else {
            ship->speed = targetSpeed;
        }
        if (ship->state == EXPLODES) {
            ship->speed = wreckSpeed;
        }
        if (IS_FREE_FLIGHT && (!(ship != 0 && ship->radius > 0.0f)
            || ship->state == EXPLODES || ship->state == FALLS)) {
            ship->speed = idleSpeed;
        }
        /* The ship flies ahead. Flying straight into a wall destroys it.
         * It cannot get farther than 12000 from the middle. */
        mat4GetRowVec3(ship->matrix, 1, forward);
        vec3AddScaled(ship->pose.position, prevPose.position, (float)(ship->speed * gFrameSeconds), forward);
        gRaysHitBacks = 1;
        traceDistance = lineTrace(prevPose.position, ship->pose.position, gAreas, &traceActor, &hitArea, 0.0f, 0);
        if (traceDistance > 0.0) {
            COPY3(ship->pose.position, prevPose.position);
            if (gShipInvincible == 0) {
                ship->health = 0;
            }
        }
        gRaysHitBacks = 0;
        distance = vec3Length(ship->pose.position);
        if (distance > flightRadius) {
            boundaryScale = flightRadius / distance;
            ship->pose.position[0] *= boundaryScale;
            ship->pose.position[1] *= boundaryScale;
            ship->pose.position[2] *= boundaryScale;
        }
        shipSteer(ship);
    }

    /* Walls push nose and tail out. The ship scrapes along, or breaks if that turns it by more than 45 degrees. */
    COPY3(areaPos, ship->pose.position);
    SET3(normal, 0.0f, 0.0f, 1);        /* what terrainGetTopHeight finds out for the speeder. Not read here */
    SET3(slope, 0.0f, 1, 0.0f);
    ship->area = areaPutOnFloorQuietly(ship->area, areaPos);
    COPY3(forward, ship->matrix[1]);
    COPY3(after[1], ship->pose.position);
    vec3AddScaled(after[0], after[1], noseOffset, forward);
    vec3AddScaled(after[2], after[1], tailOffset, forward);
    testRad = (ship->radius / referenceRadius) * radiusScale;
    COPY3(before[0], after[0]);
    COPY3(before[2], after[2]);
    noseRad = testRad * noseScale;
    areaPushOut(ship->area, after[0], noseRad, 0.0f, 0, ship);
    areaPushOut(ship->area, after[2], testRad, 0.0f, 0, ship);
    if (after[0][0] != before[0][0] || after[0][1] != before[0][1] || after[0][2] != before[0][2]
        || after[2][0] != before[2][0] || after[2][1] != before[2][1] || after[2][2] != before[2][2]) {
        after[1][0] = after[0][0] + after[2][0];
        after[1][1] = after[0][1] + after[2][1];
        after[1][2] = after[0][2] + after[2][2];
        after[1][0] *= midpointWeight;
        after[1][1] *= midpointWeight;
        after[1][2] *= midpointWeight;
        newDir[0] = after[0][0] - after[2][0];
        newDir[1] = after[0][1] - after[2][1];
        newDir[2] = after[0][2] - after[2][2];
        vec3Normalize(newDir);
        oldDir[0] = before[0][0] - before[2][0];
        oldDir[1] = before[0][1] - before[2][1];
        oldDir[2] = before[0][2] - before[2][2];
        vec3Normalize(oldDir);
        if (ship != 0 && ship->radius > 0.0f && ship->health > 0) {
            if (newDir[0] * oldDir[0] + newDir[1] * oldDir[1] + newDir[2] * oldDir[2] < minAlignment) {
                if (gShipInvincible == 0) {
                    ship->health = 0;
                }
            } else {
                contactPitch = RANDOM() * contactPitchSpread + contactPitchLow;
                soundPlay(contactSound, contactPriority, contactPitch * pitchScale, contactVolume, 0);
                ship->health -= scrapeDamage + scrapeSpread * RANDOM();
            }
        }
        yaw = atan2Degrees(-newDir[0], newDir[1]);
        pitch = asinDegrees(newDir[2]);
        COPY3(ship->pose.position, after[1]);
        ship->pose.angles[0] = yaw;
        ship->pose.angles[1] = pitch;
        mat4FromPose(ship->matrix, &ship->pose);
    }

    /* What the ship rams damages it, and a probe destroys it.
     * A ship that already falls explodes when it hits something. */
    if ((ship->state == FLIES || ship->state == SHIP_UNARMED || ship->state == FALLS || ship->state == TOO_FAR)
        && ship->isPlayer != 0) {
        damage = 0.0f;
        depth = actorOverlap((Actor *)ship, push, &hitActor, 0);
        if (depth > 0.0f) {
            impact = vec3Dot(ship->matrix[1], push);
            if (impact < 0.0f) {
                impact = -impact;
            }
            if (ship->state == FALLS) {
                ship->stateTime = ship->fallDuration + crashOverrun;
            } else {
                int applyHit = 1;
                switch (hitActor->kind) {
                case KIND_SHIP:
                    damage = fighterDamage * impact;
                    break;
                case KIND_ATAT:
                    damage = heavyDamage * impact;
                    break;
                case KIND_SHIELD:
                    damage = heavyDamage * impact;
                    break;
                case KIND_ATST:
                    damage = scoutDamage * impact;
                    break;
                case KIND_PROBE:
                    damage = probeDamage;
                    break;
                case KIND_GUN:
                    damage = impactDamage * impact;
                    break;
                case KIND_TIE_FIGHTER:
                    damage = tieDamage * impact;
                    break;
                case KIND_ASTEROID:
                    damage = impactDamage * impact;
                    break;
                case KIND_MISSILE:
                    applyHit = 0;
                    break;
                }
                if (applyHit) {
                    contactPitch = RANDOM() * contactPitchSpread + contactPitchLow;
                    soundPlay(contactSound, contactPriority, contactPitch * pitchScale, contactVolume, 0);
                    if (gShipInvincible == 0) {
                        ship->health = (int)(ship->health - damage);
                    }
                    particleAdd(ship->pose.position, push, PARTICLE_KIND_PUFF, sparkScale);
                    hitPitch = RANDOM() * hitPitchSpread + hitPitchLow;
                    soundPlay(hitSound, hitPriority, hitPitch * pitchScale, hitVolume, 0);
                    if (ship->health < 0) {
                        shipSetState(ship, FALLS);
                    }
                }
            }
            message.plow.kind = MESSAGE_RAM;
            message.plow.senderKind = KIND_SHIP;
            message.plow.sender = (Actor *)ship;
            message.plow.strength = impact;
            actorSend(hitActor, &message);
        }
    }

    if (ship->state == FALLS) {
        mat4FromAngles(spinMatrix, gShipFallAngles[0], gShipFallAngles[1], gShipFallAngles[2]);
        mat4PreMultiply(ship->matrix, spinMatrix);
    }

    /* The glow of the engine grows with the speed and flickers. The angles of the two guns go back to zero. */
    for (i = 0; i < 4; i++) {
        if (ship->parts[i] != 0) {
            switch (i) {
            case 0:
                {
                    float glow;

                    glow = glowScale * (glowGain * ship->speed / glowSpeed);
                    if (glow > 2.0) {
                        glow = 2;
                    }
                    if (glow < 1.0) {
                        glow = 1;
                    }
                    flickerAmount = RANDOM() * flicker;
                    glow += flickerAmount;
                    glowValue = glow * glowUnits;
                    ship->partAngles[i] = (short)(int)glowValue;
                }
                break;
            case 1:
            case 2:
                ship->partAngles[i] = (short)(int)((float)ship->partAngles[i] / 2);
                while (ship->partAngles[i] < -180) {
                    ship->partAngles[i] += fullTurn;
                }
                while (ship->partAngles[i] > 180) {
                    ship->partAngles[i] -= fullTurn;
                }
                break;
            case 3:
                break;
            }
        }
    }

    if ((ship->state == FLIES || ship->state == TOO_FAR) && ship->isPlayer != 0 && IS_FREE_FLIGHT) {
        if (BUTTON(fighter.fire) && ship->blasterCooldown <= 0.0f) {
            shipFireWeapon(ship, SHIP_BLASTER);
        } else if (BUTTON(fighter.missile) && ship->missileCooldown <= 0.0f) {
            if (gMissileReloadTime <= 0.0) {
                shipFireWeapon(ship, SHIP_MISSILE);
            } else {
                soundPlay(lockoutSound, 6, lockoutPitch, lockoutVolume, 0);
            }
        }
    }

    /* The ending begins when the time is up, or 4000 from the middle. Within 2000 the epilogue is skipped. */
    if (gSkyhookEscapeTime > 0.0) {
        gSkyhookEscapeTime -= gFrameSeconds;
        if (gSkyhookEscapeTime < escapeTime) {
            shipUpdateEnding(ship, 1);
        }
        if (ship->matrix[3][0] > outerLimit || -ship->matrix[3][0] > outerLimit
            || ship->matrix[3][1] > outerLimit || -ship->matrix[3][1] > outerLimit) {
            shipUpdateEnding(ship, 1);
        }
        gSkipEpilogue = 1;
        if (ship->matrix[3][0] > innerLimit || -ship->matrix[3][0] > innerLimit
            || ship->matrix[3][1] > innerLimit || -ship->matrix[3][1] > innerLimit) {
            gSkipEpilogue = 0;
        }
    }

    shipUpdateTunnels(ship);
    /* The camera sees the ship from the side away from one of the TIE fighters. */
    if (gShipCameraFixed == 0) {
        mat4Identity(gFreeCameraMatrix);
        SET3(aimDir, 0.0f, 0.0f, -1500.0f);
        if (IS_TURRET_LEVEL) {
            aimDir[0] = actorFind(KIND_TIE_FIGHTER, spaceTarget)->matrix[3][0];
            aimDir[1] = actorFind(KIND_TIE_FIGHTER, spaceTarget)->matrix[3][1];
            aimDir[2] = actorFind(KIND_TIE_FIGHTER, spaceTarget)->matrix[3][2];
        } else {
            aimDir[0] = actorFind(KIND_TIE_FIGHTER, areaTarget)->matrix[3][0];
            aimDir[1] = actorFind(KIND_TIE_FIGHTER, areaTarget)->matrix[3][1];
            aimDir[2] = actorFind(KIND_TIE_FIGHTER, areaTarget)->matrix[3][2];
        }
        aimDir[0] = ship->matrix[3][0] - aimDir[0];
        aimDir[1] = ship->matrix[3][1] - aimDir[1];
        aimDir[2] = ship->matrix[3][2] - aimDir[2];
        aimDir[2] = -aimDir[2];
        vec3Normalize(aimDir);
        vec3AddScaled(gFreeCameraMatrix[3], ship->matrix[3], gShipCameraDistance, aimDir);
    }
    cameraSetSubject(viewId, VIEW_LOOK_3, gFreeCameraMatrix, PLACE_MATRIX);
    cameraSetTarget(viewId, ship->matrix, PLACE_MATRIX);
    gFreeCameraArea = gAreas;
    cameraSetArea(viewId, &gFreeCameraArea);
}

/*
 * guess: unused distance thresholds like gSpeederDetailDistances in the speeder draw code. They follow
 * the statics of shipUpdate. The fighter draw routine has no call to nodeShowDetail.
 */
float D_800E3024[] = { 120.0f, 200.0f, -1.0f };

/* Places the model of the ship, its glow and guns, and hides it through the eyes or when it is gone. */
void shipDraw(Ship *ship)
{
    float scale;
    float scaleY;
    float scaleZ;
    float dp;
    float dy;
    float dot;
    int hidden;
    ShipTurret *turret;
    int clipped;
    int i;
    Node *child;
    Mat4 partMatrix;
    Mat4 camMatrix;

    clipped = 0;
    turret = ship->turret;
    /* From the cockpit the ship is not shown, nor once it has exploded or is gone.
     * Over the Skyhook its model is the craft that was chosen. */
    if (gCameraIndex == CAMERA_EYES) {
        HIDE_NODE(ship->bodyNode);
        hidden = 1;
    } else {
        SHOW_NODE(ship->bodyNode);
        hidden = 0;
    }
    if (hidden) {
        return;
    }
    if (ship->state == SHIP_GONE) {
        HIDE_NODE(ship->bodyNode);
        if (ship->shadow != 0) {
            HIDE_NODE(ship->shadow);
        }
        return;
    }
    if (ship->bodyNode == 0) {
        return;
    }
    nodeSetMatrix(ship->bodyNode, ship->matrix);
    if (IS_FREE_FLIGHT) {
        child = nodeGetChild(ship->bodyNode, 0);
        if (child != 0) {
            int nodeKind = nodeGetType(child);
            if (nodeKind == NODE_CHOICE) {
                nodeSelect(child, gShipCraft);
            }
        }
    }
    if (ship->id != 0) {
        clipped = nodeCullSphere(ship->matrix[3], ship->radius, ship->bodyNode);
    } else if (ship->state == SHIP_EXPLODES || ship->state == SHIP_GONE) {
        clipped = 1;
        HIDE_NODE(ship->bodyNode);
        if (ship->shadow != 0) {
            HIDE_NODE(ship->shadow);
        }
    }
    if (clipped) {
        if (ship->shadow != 0) {
            HIDE_NODE(ship->shadow);
        }
    } else {
        if (ship->shadow != 0) {
            SHOW_NODE(ship->shadow);
        }
    }
    if (!clipped) {
        for (i = 0; i < 4; i++) {
            if (ship->parts[i] != 0) {
                switch (i) {
                case 0:
                    /* The glow of the engine shows only from behind the ship. */
                    scale = (float)ship->partAngles[i] / 1000.0f;
                    scaleY = 1.05f;
                    cameraGetMatrix(camMatrix);
                    scaleZ = scale;
                    dot = ship->matrix[1][0] * camMatrix[1][0] + ship->matrix[1][1] * camMatrix[1][1]
                          + ship->matrix[1][2] * camMatrix[1][2];
                    if (dot < 0.6) {
                        dot = 0.01f;
                        scaleY = 0.01f;
                    }
                    dot *= dot;
                    mat4Scaling(partMatrix, scale * dot, scaleY, scaleZ * dot);
                    nodeSetMatrix(ship->parts[i], partMatrix);
                    break;
                case 1:
                case 2:
                    /* The upper gun follows the aim of the turret upward.
                     * The lower one hangs upside down and follows it downward. */
                    if (i == 1) {
                        mat4FromAngles(partMatrix, ship->partAngles[i], 0.0f, 0.0f);
                        if (turret == 0) {
                            dp = 0.0f;
                            dy = 0.0f;
                        } else {
                            dp = turret->aim.angles[1] - ship->pose.angles[1];
                            dy = turret->aim.angles[0] - ship->pose.angles[0];
                        }
                        if (dp < 0.0f) {
                            dp = 0.0f;
                        }
                        mat4RotateAfter(partMatrix, partMatrix, dp, 1.0f, 0.0f, 0.0f);
                        mat4RotateAfter(partMatrix, partMatrix, dy, 0.0f, 0.0f, 1.0f);
                        partMatrix[3][2] += 5.2;
                    } else {
                        mat4FromAngles(partMatrix, ship->partAngles[i], 0.0f, 180.0f);
                        if (turret == 0) {
                            dp = 0.0f;
                            dy = 0.0f;
                        } else {
                            dp = turret->aim.angles[1] - ship->pose.angles[1];
                            dy = turret->aim.angles[0] - ship->pose.angles[0];
                        }
                        if (dp > 0.0f) {
                            dp = 0.0f;
                        }
                        mat4RotateAfter(partMatrix, partMatrix, dp, 1.0f, 0.0f, 0.0f);
                        mat4RotateAfter(partMatrix, partMatrix, dy, 0.0f, 0.0f, 1.0f);
                        partMatrix[3][2] -= 5.0;
                    }
                    nodeSetMatrix(ship->parts[i], partMatrix);
                    break;
                }
            }
        }
    }
    if (ship == 0 || !(ship->radius > 0.0f)) {
        if (ship->shadow != 0) {
            HIDE_NODE(ship->shadow);
        }
    }
}

/* The end of the flight, radar pings, hits, the losses of the Skyhook and of the TIE fighters, and warnings. */
void shipReceive(Ship *ship, void *message, void *sameMessage)
{
    Vec3 srcPos;
    Vec3 shotDelta;
    Vec3 pingDelta;
    RadarEntry *target;
    float maxDist;
    int maxIdx;
    int i;
    int reply;
    float side;

    switch (((ValueMessage *)message)->kind) {
    case MESSAGE_FLIGHT_END:
        if (gShipFlightEndTime < 0.0f) {
            gShipFlightEndTime = 5.0f;
            gShipCameraFixed = 1;
            mat4Identity(gFreeCameraMatrix);
            vec3AddScaled(gFreeCameraMatrix[3], ship->matrix[3], 90.0f, ship->matrix[1]);
            vec3AddScaled(gFreeCameraMatrix[3], gFreeCameraMatrix[3], -20.0f, ship->matrix[0]);
            vec3AddScaled(gFreeCameraMatrix[3], gFreeCameraMatrix[3], -20.0f, ship->matrix[2]);
            cameraSwitch(CAMERA_FREE);
        }
        gShipControlLocked = 0;
        MAKE_UNTOUCHABLE(ship);
        break;
    case MESSAGE_RADAR:
        /* The radar keeps the 32 nearest targets, over the Skyhook only those within 3000. Height does not count. */
        if (ship->id == 0) {
            target = &((PingMessage *)message)->entry;
            pingDelta[0] = ship->matrix[3][0] - target->position[0];
            pingDelta[1] = ship->matrix[3][1] - target->position[1];
            pingDelta[2] = ship->matrix[3][2] - target->position[2];
            target->distSq = pingDelta[0] * pingDelta[0] + pingDelta[1] * pingDelta[1];
            if (IS_FREE_FLIGHT && target->distSq > RADAR_PING_RANGE_SQUARED) {
                break;
            }
            if (gShipRadarCount < SHIP_RADAR_LIMIT) {
                gShipRadarTargets[gShipRadarCount] = *target;
                gShipRadarCount++;
            } else {
                maxDist = -1.0f;
                maxIdx = -1;
                for (i = 0; i < SHIP_RADAR_LIMIT; i++) {
                    if (gShipRadarTargets[i].distSq > maxDist) {
                        maxDist = gShipRadarTargets[i].distSq;
                        maxIdx = i;
                    }
                }
                if (target->distSq < maxDist) {
                    gShipRadarTargets[maxIdx] = *target;
                }
            }
        }
        break;
    case MESSAGE_TARGET_HEALTH:
        gDisplayTargetTime = 10.0f;
        gShipTargetKind = ((TargetHealthMessage *)message)->targetKind;
        gShipTargetMaxHealth = (float)((TargetHealthMessage *)message)->maxHealth;
        gShipTargetHealth = ((TargetHealthMessage *)message)->health;
        break;
    case MESSAGE_STAR_DESTROYER_HIT:
        gDisplayTargetTime = 10.0f;
        gShipTargetKind = HIT_STAR_DESTROYER;
        gShipTargetMaxHealth = 100;
        gShipTargetHealth = 0;
        break;
    case MESSAGE_BLAST:
        if (gShipInvincible == 0) {
            ship->health = (int)(ship->health - 20.0f);
        }
        if (ship->health < 0) {
            ship->health = 0;
        }
        ship->pitchKick = -100.0f;
        break;
    case MESSAGE_SHOT:
        /* Some shots destroy the ship at once. Any other damages it and makes it roll and pitch. */
        if (((ShotMessage *)message)->flags & SHOT_KILLS_SHIP) {
            if (gShipInvincible == 0) {
                ship->health -= 50000;
            }
            if (ship->health < 0) {
                ship->health = 0;
            }
        } else {
            soundPlay(SOUND_EXPLOSION_2, 6, RANDOM_RANGE(1.0, 1.5) * 0.25, 32000, 0);
            if (gShipInvincible == 0) {
                ship->health = (int)(ship->health - ((ShotMessage *)sameMessage)->strength);
            }
            if (ship->health < 0) {
                ship->health = 0;
            }
            vec3Copy(srcPos, ((ShotMessage *)message)->position);
            shotDelta[0] = ship->matrix[3][0] - srcPos[0];
            shotDelta[1] = ship->matrix[3][1] - srcPos[1];
            shotDelta[2] = ship->matrix[3][2] - srcPos[2];
            side = ship->matrix[1][0] * shotDelta[1] - ship->matrix[1][1] * shotDelta[0];
            if (side > 0.0f) {
                ship->rollKick += 50.0f;
            } else {
                ship->rollKick -= 50.0f;
            }
            if (ship->rollKick > 100.0f) {
                ship->rollKick = 100.0f;
            }
            if (ship->rollKick < -100.0f) {
                ship->rollKick = -100.0f;
            }
            if (shotDelta[2] < 0.0f) {
                ship->pitchKick += 10.0f;
            } else {
                ship->pitchKick -= 10.0f;
            }
            if (ship->pitchKick > 30.0f) {
                ship->pitchKick = 30.0f;
            }
            if (ship->pitchKick < -30.0f) {
                ship->pitchKick = -30.0f;
            }
        }
        break;
    case MESSAGE_CORE_LOST:
        gSkyhookCoresLeft--;
        if (gSkyhookCoresLeft <= 0) {
            if (gShipMessageStep < BRIEF_CORES_GONE) {
                gShipMessageStep = BRIEF_CORES_GONE;
            }
            soundPlay(SOUND_GREAT_BLAST, 7, 0.125f, 32700, 0);
            gSkyhookEscapeTime = 30;
        }
        break;
    case MESSAGE_TURRET_LOST:
        gSkyhookTurretsLeft--;
        if (gSkyhookTurretsLeft <= 0 && gShipMessageStep < BRIEF_TURRETS_GONE) {
            gShipMessageStep = BRIEF_TURRETS_GONE;
        }
        break;
    case MESSAGE_SHOW_TITLE:
        D_8018FB18 = 0;
        gShipTitleTime = 4.0f;
        break;
    case MESSAGE_ASTEROID_NEAR:
        if (((WarningMessage *)sameMessage)->distSq < gShipWarningDistanceSquared) {
            gShipWarningDistanceSquared = ((WarningMessage *)sameMessage)->distSq;
            gShipWarningKind = WARNING_ASTEROID;
            gShipWarningSource = ((ValueMessage *)message)->value;
        }
        break;
    case MESSAGE_TURRET_NEAR:
        gShipWarningDistanceSquared = 0.0f;
        gShipWarningKind = WARNING_TURRET;
        break;
    case MESSAGE_BOMB_NEAR:
        gBombWarningTime = 2.2f;
        break;
    case MESSAGE_CHALLENGE:
        soundPlay(SOUND_REWARD, 7, 0.25f, 32000, 0);
        soundPlay(SOUND_REWARD, 7, 0.25f, 32000, 0);
        gChallengePoints++;
        gShipChallengeTextTime = 6.0f;
        break;
    case MESSAGE_ASK_PATH_POINT:
        if (ship->turret->path.points[0] == ((AsteroidCheckMessage *)message)->pathPoint) {
            reply = MESSAGE_PATH_PASSED;
            actorSend(((AsteroidCheckMessage *)message)->sender, &reply);
        }
        break;
    case MESSAGE_SET_SHIELD:
        if (((ValueMessage *)message)->value != 0) {
            MAKE_SOLID(ship);
        } else {
            MAKE_UNTOUCHABLE(ship);
        }
        break;
    case MESSAGE_TIE_LOST:
        /* In the asteroids each fighter or bomber destroyed is one less to come.
         * On the flight to the Skyhook every 15, 20 or 25 of them, by difficulty, give a life. */
        if (gLevel == LEVEL_ASTEROIDS) {
            if (gTieFighterSpawnDelay < 0.0) {
                gTieFighterSpawnDelay = 0.0f;
            }
            gTieFighterSpawnDelay += 0.2;
            if (((ValueMessage *)message)->value == TIE_TYPE_FIGHTER) {
                gTieFightersLeft--;
                gTieFightersShownTime = 3.0f;
                if (gTieFightersLeft < 0) {
                    gTieFightersLeft = 0;
                }
            }
            if (((ValueMessage *)message)->value == TIE_TYPE_BOMBER) {
                gTieBombersLeft--;
                gTieBombersShownTime = 3.0f;
                if (gTieBombersLeft < 0) {
                    gTieBombersLeft = 0;
                }
            }
        } else if (gLevel == LEVEL_SKYHOOK_FLIGHT
                   && (((ValueMessage *)message)->value == TIE_TYPE_STAR_VIPER
                       || ((ValueMessage *)message)->value == TIE_TYPE_FIGHTER
                       || ((ValueMessage *)message)->value == TIE_TYPE_BOMBER)) {
            gFightersDestroyed++;
            gTieFightersShownTime = 3.0f;
            if (gFightersDestroyed % BY_DIFFICULTY(15, 20, 25) == 0) {
                soundPlay(SOUND_REWARD, 7, 0.25f, 32700, 0);
                gLives++;
                gShipBonusLifeTime = 5.0f;
            }
        }
        break;
    }
}
