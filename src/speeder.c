#include "actor_kinds.h"
#include "actor_lists.h"
#include "angles.h"
#include "atst.h"
#include "camera.h"
#include "chaser.h"
#include "control_layout.h"
#include "debug_display.h"
#include "display_work.h"
#include "frame_time.h"
#include "impact.h"
#include "level.h"
#include "level_state.h"
#include "menu.h"
#include "message_kinds.h"
#include "numbers.h"
#include "options.h"
#include "overlay.h"
#include "particle_spawn.h"
#include "particles.h"
#include "render.h"
#include "scene.h"
#include "shot.h"
#include "speeder.h"
#include "terrain.h"
#include "texts.h"
#include "texture_scroll.h"
#include "trace.h"
#include "transform.h"
#include "view_setup.h"
#include "libc/print.h"

/* The snowspeeder, its tow cable, the Hoth battle stages, watch camera and HUD. */

#define CAMERA_WATCH CAMERA_BEHIND  /* orbits or watches a crash, intro enemy, falling walker or goal */

#define MIDPOINT(out, a, b) ADD3(out, a, b); (out)[0] /= 2.0; (out)[1] /= 2.0; (out)[2] /= 2.0

/* A longer cable breaks. */
#define CABLE_LENGTH BY_DIFFICULTY(250.0f, 170.0f, 170.0f)

/* Hoth overlay entries (gLevelSprites / gLevelTexts indices, see overlay.c). */
#define ENTRY_COCKPIT 0             /* 0 to 6: cockpit frame panels */
#define ENTRY_FRIEND_1 7            /* "Hey, I'm on your side!" */
#define ENTRY_STAGE_COMPLETE 8      /* "Stage Complete!" */
#define ENTRY_STAGE_TITLE 9         /* 9 to 12: Stage One..Four intro briefings */
#define ENTRY_CHALLENGE 9           /* reused for gTextChallengePointAwarded when an AT-AT trips */
#define ENTRY_CABLE_ATTACHED 13     /* "Good Shot! Tow cable attached." */
#define ENTRY_CABLE_LOST 14         /* "You lost the tow cable." */
#define ENTRY_CABLE_READY 15        /* "Fire tow cable!" */
#define ENTRY_LEVEL_COMPLETE 16     /* "Level Complete!" */
#define ENTRY_SHIELD_LOST 17        /* "The Imperial forces have destroyed the Shield Generator!" */
#define ENTRY_RETURN_BATTLE 18      /* "Return to Battle!" */
#define ENTRY_LIVES 19              /* lives counter text */
#define ENTRY_PILOT 20              /* 20 to 27: the face of a rebel pilot, eight pictures with static */
#define ENTRY_RADAR 28              /* radar scope background */
#define ENTRY_AIM 29                /* cockpit crosshair */
#define ENTRY_SECTOR 30             /* 30 to 37: eight radar direction wedges */
#define ENTRY_FRIEND_2 38           /* "Don't shoot Rebel forces!" */
#define ENTRY_FRIEND_3 39           /* "We're on the same side!" */
#define ENTRY_DOT 40                /* 40 to 47: eight nearby radar blips */
#define ENTRY_TIP_BRAKES 48         /* "Use your brakes for sharper turns." */
#define ENTRY_TIP_RADAR_RED 49      /* "Your radar flashes red when enemies are firing at you." */
#define ENTRY_LOW_SHIELD 50         /* blinking cockpit low-shield indicator (health <= 25%) */
#define ENTRY_TARGET_ATAT 51        /* AT-AT target silhouette */
#define ENTRY_TARGET_ATST 52        /* AT-ST target silhouette */
#define ENTRY_TARGET_PROBE 53       /* Probe Droid target silhouette */
#define ENTRY_SHIELD 54             /* speeder shield silhouette */
#define ENTRY_TIP_SPEED 55          /* "Vary your speed to avoid enemy fire." */
#define ENTRY_TARGET_NAME 56        /* target name readout */
#define ENTRY_TARGET_HEALTH 57      /* target health percentage readout */
#define ENTRY_TIP_RADAR 58          /* "Your radar shows enemy positions." */

/* Bits of gSpeederHeldButtons. */
#define HELD_VIEW 0x02              /* speeder.view */
#define HELD_HARPOON 0x04           /* speeder.harpoon */
#define HELD_CAMERA_COCKPIT 0x08    /* camera[0]: cockpit view */
#define HELD_CAMERA_CHASE 0x10      /* camera[1]: chase view */
#define HELD_CAMERA_TARGET 0x20     /* camera[2]: target-tracking orbit view */
#define HELD_CAMERA_FLYBY 0x40      /* camera[3]: stationary flyby camera */

#define SHIELD_GENERATOR_INDEX 3    /* actorGet(KIND_GUN, 3): GUN_BUILDING in gun_actor.c */

#define CABLE_LOST() \
    cableRelease(); \
    gCableTextTime = 2.0f; \
    gCableTextSprite = ENTRY_CABLE_LOST

/* One kind of actor spawned in a Hoth stage. Kind 0 ends the list. */
typedef struct SpawnGroup {
    int kind;                   /* 0x00 */
    int count;                  /* 0x04 */
    void *data;                 /* 0x08, places of the enemies. For 'Spdr' pairs of short: path point, AT-AT */
} SpawnGroup;

/*
 * Initialized HUD, stage, camera and target globals (0x800E2C70..0x800E2D37).
 * The functions from cableRelease to speederReceive share one object with them.
 * guess: they also share one file.
 */
short gSpeederHeldButtons = 0;          /* bitmask of held speeder/camera buttons (HELD_*) */
int gSpeederRadarCount = 0;             /* number of entries in gSpeederRadarEntries */
short gSpeederBlinkStep = 0;            /* increments every 0.05 s; its bits blink warnings and radar sectors */
float gSpeederBlinkPhase = 0.0f;        /* sawtooth 1.0 to 0.0 twice per second for low-shield pulsing */
float gDisplayBlinkTime = 0.0f;         /* countdown (0.05 s step) advancing gSpeederBlinkStep */
float gLowShieldBeepTime = 0.0f;        /* only ship.c uses it: seconds until its next low-shield beep */
float gDisplayTargetTime = 0.0f;        /* seconds left to show the last hit target's name and health */
/* After a respawn: until it reaches -0.5 the chosen camera is set again. speederUpdate starts it at 1.5 for a fade
 * from white, but speederResetState sets it to 0 right after that, so the white is gone at once. */
float gSpeederRespawnTime = 0.0f;
float gSpeederHitFlashTime = 0.0f;      /* orange hit-flash overlay countdown (rests at -0.5) */
int gSpeedersLeft = 4;                  /* remaining friendly speeders (player plus 3 wingmen) */
int gEnemiesLeft = 0;                   /* enemies left in the current Hoth stage */
float gSpeederCameraAngle = 180.0f;     /* orbit camera azimuth in degrees */
float gSpeederCameraDistance = 50.0f;   /* orbit camera radius, or < 0 for fixed position */
float gSpeederCameraHeight = 10.0f;     /* orbit/fixed camera vertical offset */
float gSpeederCameraSpin = 0.0f;        /* orbit camera angular velocity in degrees per second */
float gSpeederCameraDelay = 0.0f;       /* seconds before the orbit camera begins moving */
int gSpeederCameraActive = 0;           /* nonzero while speederUpdateCamera drives CAMERA_WATCH */
int gSpeederCameraMode = SPEEDER_CAM_CHASE; /* active camera mode (SPEEDER_CAM_*) */
int gSpeederTurnSide = 0;               /* autopilot turn direction: 1 right, -1 left */
int gSpeederStage = HOTH_STAGE_PROBES;  /* current Hoth battle stage (HOTH_STAGE_*) */
float gSpeederClearTime = 0.0f;         /* seconds elapsed since gEnemiesLeft reached 0 */
/* seconds left in the stage intro camera and title; skippable after 2 seconds */
float gSpeederIntroTime = 0.0f;
int gSpeederTitleY = 0;                 /* screen Y of the stage title. The pilot is 16 pixels below it */
short gSpeederPilotFrame = 0;           /* counts frames; the picture of the pilot changes every second one */
float gSpeederOutroTime = 0.0f;         /* elapsed stage-clear outro time in seconds (counts up to 6 or 12) */
/* nonzero during the first intro of the level; before the later ones speederStartStage clears it right away */
int gSpeederIntroActive = 0;
float gSpeederFriendTextTime = 0.0f;    /* seconds left for the friendly-fire warning text */
int gSpeederFriendText = ENTRY_FRIEND_1; /* active friendly-fire warning overlay entry */
int gSpeederFriendTexts[3] = { ENTRY_FRIEND_1, ENTRY_FRIEND_2, ENTRY_FRIEND_3 }; /* cycled by speederReceive */
int gSpeederFriendTextIndex = 0;        /* next index (0 to 2) into gSpeederFriendTexts */
float gSpeederFlybyTime = 0.0f;         /* seconds left in Stage One's 3.5 s opening flyby (locks controls) */
float gSpeederLivesTime = 0.0f;         /* seconds left for the fading cockpit lives counter */
/* gameplay tip overlay entries cycled when the player respawns */
int gSpeederRespawnTips[4] = { ENTRY_TIP_BRAKES, ENTRY_TIP_SPEED, ENTRY_TIP_RADAR_RED, ENTRY_TIP_RADAR };
float gSpeederRespawnTipTime = 0.0f;    /* seconds left for gSpeederRespawnTips[gSpeederRespawnTipIndex] */
int gSpeederRespawnTipIndex = 0;        /* index (0 to 3) of the tip shown last; a respawn first counts up */
float gCableTextTime = 0.0f;            /* seconds left for the tow-cable status message */
int gCableTextSprite = ENTRY_CABLE_ATTACHED; /* overlay entry for the active tow-cable status message */
int gCablesLeft = 0;                    /* tow cables remaining (-1 unlimited on Easy) */
int gSpeederTargetKinds[4] = { KIND_PROBE, KIND_ATST, KIND_ATAT, 0 }; /* kinds that AI wingmen fire at */
int gSpeederInvincible = 0;             /* bit 0 toggles the invincibility cheat via speederToggleInvincible */
Actor *gSpeederLastHitTarget = 0;       /* enemy actor shown on the target name/health readout */
Actor *gSpeederHitTarget = 0;           /* enemy actor reported hit this frame by MESSAGE_HURT */

/* Starting poses of the four speeders for each stage (0x800E2D38..0x800E2EB7). */
Pose gSpeederStartPoses[HOTH_STAGE_COUNT][4] = {
    {
        { { 1250.0f, 1750.0f,  84.0f }, {  137.0f,   0.0f, 0.0f } },
        { { 1170.0f, 1790.0f, 114.0f }, {  137.0f,   0.0f, 0.0f } },
        { { 1330.0f, 1790.0f, 114.0f }, {  137.0f,   0.0f, 0.0f } },
        { { 1230.0f, 1790.0f, 134.0f }, {  137.0f,   0.0f, 0.0f } }
    },
    {
        { { -750.0f, 1150.0f, 114.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -830.0f, 1190.0f,  94.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -670.0f, 1190.0f,  94.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -770.0f, 1190.0f, 134.0f }, { -190.0f,   0.0f, 0.0f } }
    },
    {
        { { 1000.0f,    0.0f, 100.0f }, {  120.0f, -20.0f, 0.0f } },
        { {  920.0f,   40.0f,  54.0f }, {  120.0f,   0.0f, 0.0f } },
        { { 1080.0f,   40.0f,  54.0f }, {  120.0f,   0.0f, 0.0f } },
        { {  980.0f,   40.0f,  94.0f }, {  120.0f,   0.0f, 0.0f } }
    },
    {
        { { -750.0f,  500.0f, 180.0f }, { -190.0f, -20.0f, 0.0f } },
        { { -830.0f,  540.0f,  94.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -670.0f,  540.0f,  94.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -770.0f,  540.0f, 134.0f }, { -190.0f,   0.0f, 0.0f } }
    }
};

/* Battle-area centers for each Hoth stage, used by speederSetStageCenter (0x800E2EB8..0x800E2EE7). */
Vec3 gSpeederStageCenters[HOTH_STAGE_COUNT] = {
    {   500.0f,   500.0f, 0.0f },
    { -1000.0f,  -250.0f, 0.0f },
    {     0.0f,  -750.0f, 0.0f },
    { -1250.0f, -1000.0f, 0.0f }
};

/* Fixed camera position for Stage One's opening flyby (0x800E2EE8..0x800E2EF3). */
Vec3 gSpeederFlybyPlace = { 1000.0f, 1500.0f, 70.0f };

/* A zero direction and velocity, for the smoke in speederUpdateLate (0x800E2EF4..0x800E2EFF). */
Vec3 gSpeederZeroVelocity = { 0.0f, 0.0f, 0.0f };

/* Initialized tow-cable state and walker leg-corner offsets (0x800E2F00..0x800E2F4B). */
int gCableAttached = 0;
Atat *gCableAtat = 0;           /* the nearest AT-AT on the radar while it stands, also the one on the cable */
short gCablePointCount = 0;     /* number of wrapped AT-AT leg-corner points currently in the cable */
short gCableCorner = 0;         /* index (0 to 3) of the last AT-AT leg corner touched by the cable */
short gCableWrapDirection = 0;  /* wrap direction around the AT-AT legs: 1, -1, or 0 until established */
float gCableDropTime = 0.0f;    /* seconds left while a detached cable falls before disappearing */
float gCableProgress = 0.0f;    /* launch extension of the tow cable from 0 to 1 */
Vec3 gCableCorners[CABLE_CORNERS] = {
    {  34.0f,  14.5f, 0.0f },   /* corner 0: +X, +Y */
    { -34.0f,  14.5f, 0.0f },   /* corner 1: -X, +Y */
    { -34.0f, -14.5f, 0.0f },   /* corner 2: -X, -Y */
    {  34.0f, -14.5f, 0.0f }    /* corner 3: +X, -Y */
};

/* Uninitialized tow-cable, radar, watch-camera, and battle-area goal state. */
float gCableTripTextTime;               /* seconds left showing "Challenge Point Awarded" after tripping an AT-AT */
RadarEntry gSpeederRadarEntries[PINGS]; /* enemy reports collected from MESSAGE_RADAR pings each frame */
Vec3 gSpeederCameraPlace;               /* fixed world position for CAMERA_WATCH when distance < 0 */
Mat4 gSpeederCameraSubject;             /* CAMERA_WATCH subject transform kept static for cameraSetSubject */
Actor *gSpeederCameraTarget;            /* actor the watch camera looks at */
Vec3 gSpeederCameraOffset;              /* look-at offset relative to gSpeederCameraTarget */
Mat4 gSpeederCameraLookAt;              /* CAMERA_WATCH target transform kept static for cameraSetTarget */
Vec3 gSpeederGoalDirection;             /* unit vector from the speeder to speeder->goal */
float gSpeederGoalDistance;             /* distance from the speeder to speeder->goal */
float gSpeederGoalSide;                 /* horizontal cross term toward goal, positive on the right */
float gSpeederGoalFacing;               /* cosine of the angle between heading and goal */
/* The cable. Points 0 through 8 are used. guess: a tenth point, because PAL keeps 12 more bytes in front of
 * fallingEnd, where IDO needs 4 for alignment. Other unused variables that end there would fit as well. */
Vec3 gCablePoints[CABLE_POINTS + 1];

/* Lets the cable go. */
void cableRelease(void)
{
    if (gCableAttached) {
        gCableAttached = 0;
        gCableDropTime = 3.0f;
    }
}

/* The cable is around all legs: the walker falls. */
void cableTripAtat(void)
{
    AppearMessage message;      /* guess: this type. Only the kind is set, but the frame has room for 16 bytes */

    if (gCableAttached && gCableAtat) {
        message.kind = MESSAGE_TRIP;
        actorSend((Actor *)gCableAtat, &message);
        cableRelease();
        gChallengePoints++;
        gCableTripTextTime = 6.0f;
        soundPlay(SOUND_REWARD, 7, 0.25f, 32000, 0);
    }
}

/*
 * guess: both cable routines start with the same three vector copies,
 * 12 bytes apart in the same order. Only the initial search needs
 * a corner and the direction to it.
 */
typedef struct CablePath {
    Vec3 forward;
    Vec3 position;
    Vec3 walker;
    Vec3 corner;
    Vec3 delta;
} CablePath;

/* The cable touches the next corner of the walker. */
void cableWrapCorner(Speeder *speeder, int direction)
{
    CablePath path;

    if (gCableAtat && gCablePointCount > 0 && gCableAttached) {
        COPY3(path.position, speeder->matrix[3]);
        COPY3(path.forward, speeder->matrix[1]);
        COPY3(path.walker, gCableAtat->matrix[3]);
        if (gCableWrapDirection == 0) {
            gCableWrapDirection = direction;
        }
        if (direction != gCableWrapDirection) {
            CABLE_LOST();
        } else if (gCablePointCount >= CABLE_POINTS) {
            cableTripAtat();
        } else {
            gCableCorner += direction;
            if (gCableCorner < 0) {
                gCableCorner += CABLE_CORNERS;
            }
            gCableCorner = gCableCorner % CABLE_CORNERS;
            gCablePoints[gCablePointCount][0] = path.walker[0] + gCableCorners[gCableCorner][0];
            gCablePoints[gCablePointCount][1] = path.walker[1] + gCableCorners[gCableCorner][1];
            gCablePoints[gCablePointCount][2] = (path.position[2] + gCablePoints[gCablePointCount - 1][2]) * 0.5;
            gCablePointCount++;
        }
    }
}

/* Looks for the nearest walker. */
void cableFindAtat(Speeder *speeder)
{
    int i;
    int nearest;
    int found;
    float distanceSquared;
    float nearestDistanceSquared;
    Atat *previous;

    if (gCableTextTime > 0.0f || gCableTripTextTime > 0.0f) {
        return;
    }
    previous = gCableAtat;
    nearest = -1;
    nearestDistanceSquared = -1.0f;
    found = 0;
    gCableAtat = 0;
    for (i = 0; i < gSpeederRadarCount; i++) {
        if (gSpeederRadarEntries[i].kind == KIND_ATAT) {
            found++;
            distanceSquared = vec2DistanceSquared(speeder->matrix[3], gSpeederRadarEntries[i].position);
            if (nearestDistanceSquared < 0.0f || distanceSquared < nearestDistanceSquared) {
                nearestDistanceSquared = distanceSquared;
                nearest = gSpeederRadarEntries[i].id;
            }
        }
    }
    if (found) {
        /* guess: a message for debugging stood here. The original counts and tests the count, without any effect. */
    }
    if (nearestDistanceSquared > 0.0) {
        gCableAtat = (Atat *)actorFind(KIND_ATAT, nearest);
    }
    if (gCableAtat) {
        if ((gCableAtat && (gCableAtat->flags & ACTOR_IGNORED)) || gCableAtat->state == ATAT_STATE_FALL) {
            gCableAtat = 0;
        }
    }
    if (gCableAttached && previous != gCableAtat) {
        cableRelease();
    }
}

/* Fastens the cable to the nearest corner of the walker that the speeder has passed: it has to lie behind. */
void cableAttach(Speeder *speeder)
{
    int i;
    int nearest;
    float length;
    float nearestLength;
    float facing;
    CablePath path;
    Vec3 between;

    if (gCableAtat) {
        COPY3(path.position, speeder->matrix[3]);
        if (path.position[2] > 54.0f) {
            return;
        }
        COPY3(path.forward, speeder->matrix[1]);
        COPY3(path.walker, gCableAtat->matrix[3]);
        nearest = -1;
        nearestLength = -1.0f;
        vec3Subtract(between, path.position, path.walker);
        if ((between[1] < 0 ? -between[1] : between[1]) > 14.5) {
            for (i = 0; i < CABLE_CORNERS; i++) {
                if ((path.walker[1] < path.position[1] && gCableCorners[i][1] > 0)
                    || (path.position[1] < path.walker[1] && gCableCorners[i][1] < 0)) {
                    ADD3(path.corner, path.walker, gCableCorners[i]);
                    SUBTRACT3(path.delta, path.corner, path.position);
                    path.delta[2] = 0;
                    length = vec3Length(path.delta);
                    if (length == 0) {
                        length = 0.001f;
                    }
                    SCALE3(path.delta, path.delta, 1.0 / length);
                    facing = -DOT3(path.delta, path.forward);
                    if (facing > (DIFFICULTY - 1) * (float)0 + 0.1f) {
                        if (length < CABLE_LENGTH) {
                            if (nearest < 0 || length < nearestLength) {
                                nearestLength = length;
                                nearest = i;
                            }
                        }
                    }
                }
            }
        }
        if (nearest < 0) {
            gCablePointCount = 0;
            cableRelease();
        } else {
            gCablePointCount = 1;
            gCableCorner = nearest;
            gCableWrapDirection = 0;
            COPY3(gCablePoints[0], path.walker);
            ADD3(gCablePoints[0], gCablePoints[0], gCableCorners[nearest]);

            gCablePoints[0][2] = path.position[2] / 2;
        }
    }
}

/* Tells whether the cable would reach a walker. */
int cableCanAttach(Speeder *speeder)
{
    if (gCableAttached || gCableDropTime > 0.0) {
        return 0;
    }
    if (!gCablesLeft) {
        return 0;
    }
    gCableAttached = 0;
    gCablePointCount = 0;
    cableFindAtat(speeder);
    if (!gCableAtat) {
        return 0;
    }
    gCableAttached = 1;
    cableAttach(speeder);
    if (!gCableAttached || gCablePointCount <= 0) {
        gCableAttached = 0;
        gCableDropTime = 0.0f;
        return 0;
    }
    gCableAttached = 0;
    gCableDropTime = 0.0f;
    return 1;
}

/* Fires the cable. */
void cableFire(Speeder *speeder)
{
    if (gCablesLeft) {
        if (gCableAttached || gCableDropTime > 0.0) {
            return;
        }
        gCablePointCount = 0;
        cableFindAtat(speeder);
        if (gCableAtat) {
            gCableAttached = 1;
            cableAttach(speeder);
            if (!gCableAttached || gCablePointCount <= 0) {
                gCableDropTime = -1.0f;
                gCableTextTime = -1.0f;
                soundPlay(SOUND_NOT_READY, 7, 0.25f, 24000, 0);
                gCableAttached = 0;
            } else {
                if (gSpeederCameraMode) {
                    gSpeederCameraMode = SPEEDER_CAM_TARGET;
                    gSpeederCameraActive = 1;
                    gSpeederCameraAngle = 0.0f;
                    gSpeederCameraDistance = 50.0f;
                    gSpeederCameraHeight = 150.0f;
                    gSpeederCameraSpin = 0.0f;
                    gSpeederCameraDelay = 0;
                    gSpeederCameraTarget = (Actor *)speeder;
                    vec3Set(gSpeederCameraOffset, 0.0f, 0.0f, -20.0f);
                    cameraSwitch(CAMERA_WATCH);
                }
                gCableProgress = 0.0f;
                gCableTextTime = 4.0f;
                gCableTextSprite = ENTRY_CABLE_ATTACHED;
                soundPlay(SOUND_LAUNCH, 7, 0.25f, 32000, 0);
                if (gCablesLeft > 0) {
                    gCablesLeft--;
                }
            }
        }
    }
}

/* Moves the cable, lets it break and draws it. */
void cableUpdate(Speeder *speeder)
{
    static Vec3 fallingEnd;     /* 0x8018FAF0: end of the cable after it came off */
    int inside;
    float length;
    float facing;
    Vec3 middle;
    Vec3 unusedMiddle;          /* guess: written, never read */
    Vec3 nearHalf;
    Vec3 farHalf;
    Vec3 delta;
    Vec3 walker;
    Vec3 position;
    Vec3 forward;
    Vec3 corner;
    Vec3 bend;
    Vec3 from;
    Vec3 to;
    Vec3 control;
    double scale;
    int i;
    float *direction;           /* guess: cursor for the straight cable direction */

    if (gCableAtat) {
        if (gCableDropTime >= 0.0) {
            gCableDropTime -= gFrameSeconds;
        }

        /* The harpoon needs half a second to reach the AT-AT and hits it with a clang. */
        if (gCableProgress < 1.0) {
            gCableProgress += 2.0 * gFrameSeconds;
            if (gCableProgress > 1.0) {
                gCableProgress = 1.0f;
                soundPlay(SOUND_CLANG, 6, 0.25f, 32000, 0);
            }
        }
        if (gCableProgress > 1.0) {
            gCableProgress = 1.0f;
        }
        if (gCableAttached && gCablePointCount <= 0) {
            CABLE_LOST();
        }
        if (gCableAttached && (speeder->state == SPEEDER_BREAK || speeder->state == SPEEDER_GONE)) {
            cableRelease();
        }
        if (gCablePointCount > 0) {
            /* The cable starts behind the speeder and ends at the last corner of the AT-AT that it has reached. */
            COPY3(position, speeder->matrix[3]);
            COPY3(forward, speeder->matrix[1]);
            position[0] = position[0] + forward[0] * -5.0;
            position[1] = position[1] + forward[1] * -5.0;
            position[2] = position[2] + forward[2] * -5.0;
            COPY3(corner, gCablePoints[gCablePointCount - 1]);
            COPY3(walker, gCableAtat->matrix[3]);
            direction = delta;
            *direction++ = corner[0] - position[0];
            *direction++ = corner[1] - position[1];
            *direction++ = corner[2] - position[2];
            length = vec3Length(delta);
            if (length == 0.0) {
                length = 0.0001f;
            }
            scale = 1.0 / length;
            SCALE3(delta, delta, scale);
            bend[0] = position[0] + forward[0] * -length;
            bend[1] = position[1] + forward[1] * -length;
            bend[2] = (position[2] + corner[2]) * 0.5;
            direction -= 3;
            if (DOT3(direction, forward) > 0.0) {
                /* guess: a diagnostic checked the straight line to the corner.
                 * The release test below uses the direction to the midpoint. */
            }

            /* The cable comes loose if too long, too high or pulled between the legs after several corners. */
            if (gCableAttached) {
                if (length > CABLE_LENGTH) {
                    CABLE_LOST();
                }
                inside = 1;
                if (position[0] > walker[0] + gCableCorners[0][0]) {
                    inside = 0;
                }
                if (position[0] < walker[0] - gCableCorners[0][0]) {
                    inside = 0;
                }
                if (position[1] > walker[1] + gCableCorners[0][1]) {
                    inside = 0;
                }
                if (position[1] < walker[1] - gCableCorners[0][1]) {
                    inside = 0;
                }
                if (inside && gCablePointCount >= 4) {
                    CABLE_LOST();
                }
                if (position[2] > 66.0) {
                    CABLE_LOST();
                }
            }
            if (gCableAttached) {
                /* Release the cable if the middle between corner and bend lies ahead of the speeder. */
                MIDPOINT(nearHalf, position, bend);
                MIDPOINT(farHalf, corner, bend);
                MIDPOINT(middle, position, farHalf);
                MIDPOINT(unusedMiddle, corner, nearHalf);
                SUBTRACT3(delta, middle, position);
                length = vec3Length(delta);
                if (length == 0.0) {
                    length = 0.0001f;
                }
                scale = 1.0 / length;
                SCALE3(delta, delta, scale);
                facing = DOT3(delta, forward);
                if (facing > 0.0) {
                    CABLE_LOST();
                    return;
                }
                SUBTRACT3(delta, corner, position);

                /* Past a corner the cable winds on to the next. Enough corners in one direction trip the AT-AT. */
                switch (gCableCorner) {
                case 0:
                    if (delta[0] > 0.0f && delta[1] > 0.0f) {
                        if (ABS(delta[0]) > ABS(delta[1])) {
                            cableWrapCorner(speeder, 1);
                        } else {
                            cableWrapCorner(speeder, -1);
                        }
                    }
                    break;
                case 1:
                    if (delta[0] < 0.0f && delta[1] > 0.0f) {
                        if (ABS(delta[0]) < ABS(delta[1])) {
                            cableWrapCorner(speeder, 1);
                        } else {
                            cableWrapCorner(speeder, -1);
                        }
                    }
                    break;
                case 2:
                    if (delta[0] < 0.0f && delta[1] < 0.0f) {
                        if (ABS(delta[0]) > ABS(delta[1])) {
                            cableWrapCorner(speeder, 1);
                        } else {
                            cableWrapCorner(speeder, -1);
                        }
                    }
                    break;
                case 3:
                    if (delta[0] > 0.0f && delta[1] < 0.0f) {
                        if (ABS(delta[0]) < ABS(delta[1])) {
                            cableWrapCorner(speeder, 1);
                        } else {
                            cableWrapCorner(speeder, -1);
                        }
                    }
                    break;
                }
                COPY3(fallingEnd, position);
            } else {
                /* A loose cable sinks to the ground and disappears after a few seconds. */
                if (gCableDropTime <= 0.0) {
                    gCablePointCount = 0;
                }
                for (i = 0; i < gCablePointCount - 1; i++) {
                    gCablePoints[i][2] -= gFrameSeconds * (10 + 10.0 * (i / gCablePointCount));
                    if (gCablePoints[i][2] < 0.0f) {
                        gCablePoints[i][2] = 0.0f;
                    }
                }
                fallingEnd[2] -= gFrameSeconds * 20.0;
                if (fallingEnd[2] < 0.0f) {
                    fallingEnd[2] = 0.0f;
                }
            }

            /* Draw the cable around the walker and out to the speeder or the loose end. */
            if (gCableAttached || gCableDropTime > 0.0) {
                for (i = 0; i < gCablePointCount - 1; i++) {
                    COPY3(from, gCablePoints[i]);
                    COPY3(to, gCablePoints[i + 1]);
                    if (from[0] == to[0]) {
                        if (walker[0] < from[0]) {
                            control[0] = from[0] + 30.0;
                        } else {
                            control[0] = from[0] - 30.0;
                        }
                        control[1] = (from[1] + to[1]) / 2;
                        control[2] = (from[2] + to[2]) / 2;
                        shotAddBeamCurve(from, to, control, 4, 1.0f);
                    } else {
                        shotAddBeamCurve(from, to, control, 1, 1.0f);
                    }
                }
                shotAddBeamCurve(fallingEnd, gCablePoints[gCablePointCount - 1], bend, 10, gCableProgress);
            }
        }
    }
}

/* Wakes the wingmen, the guns of the rebels and the enemies of a Hoth stage, and counts the enemies. */
void speederSpawnStage(SpawnGroup **stages, int stage)
{
    int i;
    int j;
    int kind;
    int id;                     /* actor id; speeder 0 is the player, wingmen start at 1 */
    Actor *actor;
    AppearMessage message;
    SpawnGroup *groups;
    Pose *poses;
    short *pairs[1];            /* guess: an array of one. The original keeps this copy in memory. */
    SpawnGroup *group;

    gEnemiesLeft = 0;
    groups = group = stages[stage];
    for (i = 0; (kind = group[i].kind) != 0; i++) {
        poses = groups[i].data;
        pairs[0] = (void *)poses;
        for (j = 0; j < groups[i].count; j++) {
            id = j;
            switch (kind) {
            case KIND_SPEEDER:
                message.kind = MESSAGE_APPEAR;
                message.start.firstPoint = pairs[0][j * 2];
                message.goal = pairs[0][j * 2 + 1];
                id++;
                if (id < gSpeedersLeft) {
                    actor = actorFind(kind, id);
                    actorSend(actor, &message);
                }
                break;
            case KIND_ATAT:
                message.kind = MESSAGE_APPEAR;
                message.start.place = &poses[j];
                actor = actorFind(kind, id);
                actorSend(actor, &message);
                gEnemiesLeft++;
                break;
            case KIND_ATST:
                message.kind = MESSAGE_APPEAR;
                message.start.place = &poses[j];
                if (stage == HOTH_STAGE_ATSTS) {
                    message.goal = -1;
                } else {
                    message.goal = j / 2;
                }
                message.index = j;
                actor = actorFind(kind, id);
                actorSend(actor, &message);
                gEnemiesLeft++;
                break;
            case KIND_PROBE:
                message.kind = MESSAGE_APPEAR;
                message.start.place = &poses[j];
                actor = actorFind(kind, id);
                actorSend(actor, &message);
                gEnemiesLeft++;
                break;
            case KIND_GUN:
                message.kind = MESSAGE_APPEAR;
                message.start.place = &poses[j];
                actor = actorFind(kind, id);
                actorSend(actor, &message);
                break;
            }
        }
    }
}

/* Places all four speeders at their starting poses for the given Hoth stage. */
void speederPlaceForStage(int stage)
{
    int i;
    Speeder *speeder;

    for (i = 0; i < gSpeederList.count; i++) {
        speeder = (Speeder *)actorFind(KIND_SPEEDER, i);
        if (speeder) {
            COPY3(speeder->pose.position, gSpeederStartPoses[stage][i].position);
            COPY3(speeder->pose.angles, gSpeederStartPoses[stage][i].angles);
            mat4FromPose(speeder->matrix, &speeder->pose);
            speeder->speed = 0.0f;
        }
    }
}

/* Toggles the invincibility cheat for a speeder, setting health to 100000 or back to normal. */
void speederToggleInvincible(int id, int on)
{
    Speeder *speeder;

    if (id < gSpeederList.count) {
        speeder = (Speeder *)((char *)gSpeeders + id * sizeof(Speeder));
        if (on == 1) {
            gSpeederInvincible ^= 1;
            if (gSpeederInvincible & 1) {
                speeder->health = 100000.0f;
            } else {
                speeder->health = BY_DIFFICULTY(100.0f, 110, 100);
            }
        }
    }
}

/* Updates the orbit or fixed watch camera (CAMERA_WATCH) around gSpeederCameraTarget. */
void speederUpdateCamera(Speeder *speeder)
{
    float sine;
    float cosine;
    float x;
    float y;
    float z;
    float distance;
    int state;
    Mat4 view;
    Mat4 center;
    float angle;

    if (gSpeederCameraDelay > 0.0f) {
        gSpeederCameraDelay -= gFrameSeconds;
    } else if (gSpeederCameraActive) {
        gSpeederCameraAngle += gSpeederCameraSpin * gFrameSeconds;
        state = speeder->state;
        if (state == SPEEDER_BREAK || state == SPEEDER_FALL) {
            gSpeederCameraHeight += 10.0 * gFrameSeconds;
            gSpeederCameraDistance += 20.0 * gFrameSeconds;
        }
        if (gSpeederCameraAngle > 180.0f) {
            gSpeederCameraAngle -= 360.0f;
        }
        if (gSpeederCameraAngle < -180.0f) {
            gSpeederCameraAngle += 360.0f;
        }
        if (gSpeederCameraTarget && gSpeederIntroTime <= 0.0f) {
            angle = gSpeederCameraTarget->pose.angles[0] + gSpeederCameraAngle;
        } else {
            angle = gSpeederCameraAngle;
        }
        mat4Identity(view);
        if (gSpeederCameraDistance >= 0.0f) {
            sinCosDegrees(angle, &sine, &cosine);
            distance = gSpeederCameraDistance;
            x = -sine * distance;
            y = -cosine * distance;
            z = 0.0f;
            view[3][0] = x;
            view[3][1] = y;
            view[3][2] = z;
            mat4Identity(center);
            if (gSpeederCameraTarget) {
                vec3Copy(center[3], gSpeederCameraTarget->matrix[3]);
            } else {
                vec3Copy(center[3], gSpeederCameraPlace);
            }
            mat4PreMultiply(view, center);
        } else {
            vec3Copy(view[3], gSpeederCameraPlace);
        }
        view[3][2] += gSpeederCameraHeight;
        if (view[3][2] < 1.0f) {
            view[3][2] = 1.0f;
        }
        mat4Copy(gSpeederCameraSubject, view);
        cameraSetSubject(CAMERA_WATCH, VIEW_LOOK_3, gSpeederCameraSubject, PLACE_MATRIX);
        if (gSpeederCameraTarget) {
            mat4Copy(gSpeederCameraLookAt, gSpeederCameraTarget->matrix);
            mat4Identity(view);
            vec3Copy(view[3], gSpeederCameraOffset);
            mat4PreMultiply(gSpeederCameraLookAt, view);
            cameraSetTarget(CAMERA_WATCH, gSpeederCameraLookAt, PLACE_MATRIX);
        }
    }
}

#define TURN_EITHER_WAY(speed) \
    if (RANDOM() > 0.5) { \
        gSpeederCameraSpin = speed; \
    } else { \
        gSpeederCameraSpin = -speed; \
    }

/* Aims the intro orbit camera at the featured enemy for the current Hoth stage. */
void speederAimIntroCamera(Speeder *speeder)
{
    float near;

    switch (gSpeederStage) {
    case HOTH_STAGE_PROBES:
        gSpeederCameraTarget = actorFind(KIND_PROBE, 0);
        gSpeederCameraDistance = 30.0f;
        gSpeederCameraHeight = -15.0f;
        vec3Set(gSpeederCameraOffset, 0, 0, -10.0f);
        TURN_EITHER_WAY(35.0f);
        gSpeederTitleY = 0x70;
        near = 20.0f;
        break;
    case HOTH_STAGE_ATSTS:
        gSpeederCameraTarget = actorFind(KIND_ATST, 1);
        gSpeederCameraDistance = 75.0f;
        gSpeederCameraHeight = 11.0f;
        vec3Set(gSpeederCameraOffset, 0, 0, 20.0f);
        TURN_EITHER_WAY(40.0f);
        gSpeederTitleY = 0x70;
        near = 50.0f;
        break;
    case HOTH_STAGE_ATAT:
        gSpeederCameraTarget = actorFind(KIND_ATAT, 0);
        gSpeederCameraDistance = 100.0f;
        vec3Set(gSpeederCameraOffset, 0, 0, 40.0f);
        gSpeederCameraHeight = 10.0f;
        TURN_EITHER_WAY(30.0f);
        gSpeederTitleY = 0x70;
        near = 50.0f;
        break;
    case HOTH_STAGE_FINAL:
        gSpeederCameraTarget = actorFind(KIND_ATAT, 1);
        gSpeederCameraDistance = 100.0f;
        vec3Set(gSpeederCameraOffset, 0, 0, 20.0f);
        gSpeederCameraHeight = 110.0f;
        TURN_EITHER_WAY(30.0f);
        gSpeederTitleY = 0x68;
        near = 40.0f;
        break;
    }
    gSpeederCameraMode = SPEEDER_CAM_EXTERNAL;
    gSpeederCameraActive = 1;
    gSpeederCameraAngle = 30.0f;
    gSpeederCameraDelay = 0.0f;
    cameraSwitch(CAMERA_WATCH);
    viewSetProjection(-1.0f, -1.0f, near, 9000.0f);
}

/* Places the chase camera follower ('Trak') 100 units behind the speeder. */
void speederResetChaser(Speeder *speeder)
{
    Chaser *track;

    track = (Chaser *)actorFind(KIND_CHASER, 0);
    mat4Copy(track->matrix, speeder->matrix);
    vec3AddScaled(track->matrix[3], track->matrix[3], -100.0f, track->matrix[1]);
    vec3Copy(track->pose.angles, speeder->pose.angles);
    vec3Copy(track->pose.position, track->matrix[3]);
    vec3Copy(track->lastGoal, track->matrix[3]);
}

/* The display of the snowspeeder. */

#define SECTOR_COUNT 8          /* the radar shows eight directions */
#define DOT_COUNT 8             /* and up to eight nearby blips */
#define PILOT_FRAMES 8          /* ENTRY_PILOT .. ENTRY_PILOT + 7 */
#define NONE -1

/* Values in sectors[] (radar direction wedges in speederDrawDisplay). */
#define SECTOR_EMPTY 0
#define SECTOR_ENEMY 1          /* enemy present in this sector (blue) */
#define SECTOR_DANGER 2         /* enemy aiming or firing at the player (blinks orange-red) */

#define PLACE(sprite, x, y) overlaySetPosition(sprite, x, y)
#define COLOR(sprite, r, g, b, a) overlaySetColor(sprite, r, g, b, a)
#define HIDE(sprite) overlaySetPosition(sprite, OFF_SCREEN, 0)
#define HIDE_BOTH(sprite) overlaySetPosition(sprite, OFF_SCREEN, OFF_SCREEN)

/* A text fades out in its last second. One whose time counts up fades in during the first. */
#define FADE(time) (((time) > 1.0f ? 1.0f : (time)) * 255.0f)

#define CLAMP_COLOR(value) \
    if (value < 0) { \
        value = 0; \
    } \
    if (value > 255) { \
        value = 255; \
    }

/* Switches back to chase or cockpit view. */
#define VIEW_BEHIND() \
    speederResetChaser(speeder); \
    gSpeederCameraMode = SPEEDER_CAM_CHASE; \
    cameraSwitch(CAMERA_NEAR)
#define VIEW_COCKPIT() \
    gSpeederCameraMode = SPEEDER_CAM_COCKPIT; \
    cameraSwitch(CAMERA_EYES)

extern char gTextHarpoonsLeft[];    /* "~n~cHarpoons left:" */
extern char gTextNoHarpoonsLeft[];  /* "~n~cNo harpoons left!" */
extern char gTextAtat[];            /* "~o~cATAT" */
extern char gTextCableAttached[];   /* "~o~cGood Shot! Tow cable..." */
extern char gTextProbeDroid[];      /* "~o~cProbe Droid" */

/* guess: the locals and their order, they come from the stack offsets.
 * hidden: the speeder's own model is shown, so there is no cockpit */
void speederDrawDisplay(Speeder *speeder, int hidden)
{
    static int lastTarget = NONE;       /* 0x800E2F4C: entry of the last target on the radar, NONE a second later */
    static short odd = 0;               /* 0x800E2F50: changes with each frame */
    static float freshness;             /* 0x8018FAFC: 1 to 0 after the target was ahead */
    static float targetStrength;        /* 0x8018FB00 */
    static float lastStrength;          /* 0x8018FB04: of the speeder in the last frame */
    static float nearestAngle;          /* 0x8018FB08: of the thing that is closest to straight ahead */
    HudHeader hud;
    int radarX;
    int radarY;
    int sprite;
    int named;
    short id;
    int sector;
    int sectors[SECTOR_COUNT];
    short pilot;
    int nearest;
    int light;
    Actor *actor;
    int radarAlpha;
    float tilt[2];              /* roll and pitch */
    int offset[2];              /* of the cockpit on the screen */
    Vec3 delta;
    float rangeSquared;
    float dot[2];               /* a thing on the radar, seen from the speeder */
    float angle;
    float distanceSquared;
    float sine;
    float cosine;
    float turn;
    float near;
    float strength;
    char text[80];
    int angleX;
    int angleY;
    float lengthSquared;
    int shieldX;
    int shieldY;
    float limit;

    odd = 1 - odd;

    /* The cockpit gets darker the more the speeder banks or pitches, and very close to an enemy. */
    angleX = speeder->pose.angles[2];
    while (angleX < -180) {
        angleX += 360;
    }
    while (angleX > 180) {
        angleX -= 360;
    }
    if (angleX > 0) {
        angleX = -angleX;
    }
    angleX = angleX * 2;
    angleY = speeder->pose.angles[1];
    while (angleY < -180) {
        angleY += 360;
    }
    while (angleY > 180) {
        angleY -= 360;
    }
    if (angleY > 0) {
        angleY = -angleY;
    }
    angleY = angleY * 4;
    light = angleX + angleY + 255;
    near = 255.0f;
    for (hud.i = 0; hud.i < gSpeederRadarCount; hud.i++) {
        SUBTRACT3(delta, gSpeederRadarEntries[hud.i].position, speeder->pose.position);
        lengthSquared = delta[0] * delta[0] + delta[1] * delta[1];
        rangeSquared = (speeder->radius * 2) * (speeder->radius * 2);
        if (rangeSquared < 1.0) {
            rangeSquared = 1.0;
        }
        if (lengthSquared > rangeSquared) {
            near = 255.0f;
        } else {
            near = lengthSquared / rangeSquared * 255.0f;
        }
    }
    if (light > near) {
        light = near;
    }
    if (light > 255) {
        light = 255;
    }
    if (light < 96) {
        light = 96;
    }

    /* The cockpit shifts on the screen as the speeder banks and pitches. */
    tilt[0] = -speeder->pose.angles[2];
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
    tilt[0] *= 1.5;
    if (tilt[0] > 100.0f) {
        tilt[0] = 100.0f;
    }
    if (tilt[0] < -100.0f) {
        tilt[0] = -100.0f;
    }
    tilt[1] = speeder->pose.angles[1];
    while (tilt[1] < -180.0f) {
        tilt[1] += 360.0f;
    }
    while (tilt[1] > 180.0f) {
        tilt[1] -= 360.0f;
    }
    tilt[1] *= 2.0;
    if (tilt[1] > 6.0f) {
        tilt[1] = 6.0f;
    }
    if (tilt[1] < -20.0f) {
        tilt[1] = -20.0f;
    }
    turn = tilt[0] * tilt[0] + tilt[1] * tilt[1];
    offset[0] = tilt[0] + 0.5;
    offset[1] = tilt[1] + 0.5;

    /* Update the blink timers and work out how much shield remains. */
    gSpeederBlinkPhase -= 2.0 * gFrameSeconds;
    if (gSpeederBlinkPhase < 0.0) {
        gSpeederBlinkPhase = 1.0f;
    }
    gDisplayBlinkTime -= gFrameSeconds;
    while (gDisplayBlinkTime < 0.0) {
        gDisplayBlinkTime += 0.05f;
        gSpeederBlinkStep++;
        if (gSpeederBlinkStep >= 0x10000000) {
            gSpeederBlinkStep = 0;
        }
    }
    if (!gSpeederInvincible & 1) {
        strength = speeder->health / BY_DIFFICULTY(100, 110, 100);
    } else {
        strength = 1.0f;
    }
    /* Cockpit/external HUD layout, shield gauge, and lives readout. */
    if (hidden) {
        for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
            HIDE(hud.i);
        }
        radarX = 240;
        radarY = 176;
        if (gSpeederIntroTime <= 0.0f && gSpeederCameraMode) {
            PLACE(ENTRY_RADAR, 240, 176);
            COLOR(ENTRY_RADAR, 0, 128, 255, 128);
        }
        radarAlpha = 128;
        if (gSpeederIntroTime <= 0.0f && gSpeederCameraMode) {
            PLACE(ENTRY_SHIELD, 25, 182);
        }
    } else {
        hud.x = offset[0] - 5;
        hud.y = offset[1] + 152;
        PLACE(ENTRY_COCKPIT, hud.x, hud.y);
        hud.x += 296;
        hud.y -= 159;
        PLACE(ENTRY_COCKPIT + 1, hud.x, hud.y);
        hud.x -= 354;
        PLACE(ENTRY_COCKPIT + 2, hud.x, hud.y);
        hud.x += 378;
        hud.y += 210;
        PLACE(ENTRY_COCKPIT + 3, hud.x, hud.y);
        hud.x -= 420;
        PLACE(ENTRY_COCKPIT + 4, hud.x, hud.y);
        hud.x += 189;
        hud.y -= 210;
        PLACE(ENTRY_COCKPIT + 5, hud.x, hud.y);
        hud.x += 68;
        PLACE(ENTRY_COCKPIT + 6, hud.x, hud.y);
        PLACE(ENTRY_AIM, 151, 111);
        if (turn > 2500.0f) {
            hud.alpha = 0;
        } else {
            hud.alpha = 200.0f - turn / 2500.0f * 200.0f;
        }
        if (hud.alpha < 0) {
            hud.alpha = 0;
        }
        if (hud.alpha) {
            /* guess: the strength was used for the color before. The original still computes it. */
        }
        COLOR(ENTRY_AIM, 0, 255, 0, 255);
        shieldX = offset[0] + 30;
        shieldY = offset[1] + 194;
        PLACE(ENTRY_SHIELD, shieldX, shieldY);
        hud.x = offset[0];
        hud.y = offset[1];
        radarX = hud.x + 168;
        radarY = hud.y + 177;
        radarAlpha = 255;
        PLACE(ENTRY_RADAR, radarX, radarY);
        hud.x = offset[0] + 268;
        hud.y = offset[1] + 194;
        if (strength > 0.25) {
            HIDE(ENTRY_LOW_SHIELD);
        } else {
            PLACE(ENTRY_LOW_SHIELD, hud.x, hud.y);
            COLOR(ENTRY_LOW_SHIELD, 255, 255, 255, gSpeederBlinkPhase * 255.0f);
        }
        COLOR(ENTRY_COCKPIT, light, light, light, 255);
        COLOR(ENTRY_COCKPIT + 1, light, light, light, 255);
        COLOR(ENTRY_COCKPIT + 2, light, light, light, 255);
        COLOR(ENTRY_COCKPIT + 3, light, light, light, 255);
        COLOR(ENTRY_COCKPIT + 4, light, light, light, 255);
        COLOR(ENTRY_COCKPIT + 5, light, light, light, 255);
        COLOR(ENTRY_COCKPIT + 6, light, light, light, 255);
        COLOR(ENTRY_RADAR, 0, 128, 255, 255);
    }

    /* Warn the player to turn back if the speeder strays too far. */
    if ((gSpeederBlinkStep & 2) && speeder->state == SPEEDER_TOO_FAR && gSpeederIntroTime <= 0.0f
        && gSpeederOutroTime <= 0.0f && gGameState != GAME_WON) {
        PLACE(ENTRY_RETURN_BATTLE, 160, 50);
        COLOR(ENTRY_RETURN_BATTLE, 255, 255, 0, 255);
    } else {
        HIDE(ENTRY_RETURN_BATTLE);
    }

    /* The shield turns from green to red as it gets weaker, and white when it is hit. */
    if (strength < lastStrength) {
        hud.red = 255;
        hud.green = 255;
        hud.blue = 255;
        hud.alpha = 255;
        gSpeederHitFlashTime = (lastStrength - strength) * 4.0;
        if (gSpeederHitFlashTime > 1.0) {
            gSpeederHitFlashTime = 1.0f;
        }
    } else {
        hud.red = (1 - (strength - 0.5) * 2) * 255.0;
        hud.green = strength * 2 * 255.0f;
        CLAMP_COLOR(hud.red);
        CLAMP_COLOR(hud.green);
        hud.blue = 0;
        hud.alpha = radarAlpha;
    }
    if (strength < 0.2 && (gSpeederBlinkStep & 7) == 0 && gSpeederIntroTime <= 0.0f && gSpeederCameraMode
        && gGameState != GAME_WON) {
        /* guess: a warning sound stood here. The original still compares the first three. The last two are gone,
         * only their number is certain. */
    }
    if (gSpeederInvincible & 1) {
        hud.alpha = 128;
        hud.red = 128;
        hud.green = 128;
        hud.blue = 255;
    } else if (strength < 0.2) {
        hud.alpha = radarAlpha * gSpeederBlinkPhase;
    }
    if (gSpeederIntroTime <= 0.0f && gSpeederCameraMode) {
        COLOR(ENTRY_SHIELD, hud.red, hud.green, hud.blue, hud.alpha);
    }
    lastStrength = strength;

    /* Keep the lives count in chase and target views. In the cockpit it fades away. */
    if (gSpeederLivesTime > 0.0f) {
        gSpeederLivesTime -= gFrameSeconds;
    }
    if (hidden && gSpeederIntroTime <= 0.0f && gSpeederCameraMode) {
        formatText(text, "~f3x%d", gLives);
        overlaySetText(ENTRY_LIVES, text);
        PLACE(ENTRY_LIVES, 57, 191);
        COLOR(ENTRY_LIVES, hud.red, hud.green, hud.blue, hud.alpha);
    } else if (gSpeederIntroTime <= 0.0f && gSpeederCameraMode == SPEEDER_CAM_COCKPIT) {
        hud.x = offset[0] + 40;
        hud.y = offset[1] + 203;
        formatText(text, "~f3~o%d", gLives);
        overlaySetText(ENTRY_LIVES, text);
        PLACE(ENTRY_LIVES, hud.x, hud.y);
        COLOR(ENTRY_LIVES, 255, 255, 0, FADE(gSpeederLivesTime));
        if (gSpeederLivesTime <= 0.0f) {
            HIDE_BOTH(ENTRY_LIVES);
        }
    }

    /* Stage intro title, opening flyby, and stage-clear outro transitions. */
    if (gSpeederIntroTime > 0.0 && gSpeederOutroTime <= 0) {
        PLACE(gSpeederStage + ENTRY_STAGE_TITLE, 160, gSpeederTitleY);
        COLOR(gSpeederStage + ENTRY_STAGE_TITLE, 255, 255, 0, FADE(gSpeederIntroTime));
        gSpeederPilotFrame++;
        gSpeederPilotFrame &= 0xFF;
        for (hud.i = 0; hud.i < PILOT_FRAMES; hud.i++) {
            PLACE(hud.i + ENTRY_PILOT, OFF_SCREEN, 32);
        }
        hud.i = (gSpeederPilotFrame & 0xE) >> 1;
        pilot = hud.i + ENTRY_PILOT;
        PLACE(pilot, 136, gSpeederTitleY + 16);
        COLOR(pilot, 0, 255, 0, 192);
        gSpeederIntroTime -= gFrameSeconds;
        if (gSpeederIntroTime <= 0.0f) {
            /* The intro is over: the stage starts in the view that the player chose, the first one with a flyby. */
            viewSetProjection(-1.0f, -1.0f, 1.0f, 9000.0f);
            speederStartStage(speeder, gSpeederStage);
            gSpeederIntroActive = 0;
            gSpeederIntroTime = 0.0f;
            gSpeederFlybyTime = 0.0f;
            gSpeederFriendTextTime = 0.0f;
            gSpeederRespawnTipTime = 0.0f;
            speederSetState(speeder, SPEEDER_FLY);
            if (gChosenCamera == CAMERA_NEAR) {
                speederResetChaser(speeder);
                gSpeederCameraMode = SPEEDER_CAM_CHASE;
                gSpeederLivesTime = 0.0f;
                cameraSwitch(CAMERA_NEAR);
            } else {
                gSpeederCameraMode = SPEEDER_CAM_COCKPIT;
                gSpeederLivesTime = 4.0f;
                cameraSwitch(CAMERA_EYES);
            }
            if (gSpeederStage == HOTH_STAGE_PROBES) {
                gSpeederCameraMode = SPEEDER_CAM_EXTERNAL;
                gSpeederCameraDelay = 0;
                gSpeederCameraActive = 1;
                gSpeederCameraDistance = -1.0f;
                gSpeederCameraTarget = (Actor *)speeder;
                vec3Set(gSpeederCameraOffset, 0.0f, 0.0f, 0.0f);
                gSpeederCameraHeight = 0.0f;
                COPY3(gSpeederCameraPlace, gSpeederFlybyPlace);
                cameraSwitch(CAMERA_WATCH);
                gSpeederFlybyTime = 3.5f;
            }
        }
    } else {
        HIDE(gSpeederStage + ENTRY_STAGE_TITLE);
        for (hud.i = 0; hud.i < PILOT_FRAMES; hud.i++) {
            PLACE(hud.i + ENTRY_PILOT, OFF_SCREEN, 32);
        }
    }
    if (gSpeederFlybyTime > 0.0f && !gSpeederCameraMode) {
        gSpeederFlybyTime -= gFrameSeconds;
        if (gSpeederFlybyTime < 0.0f) {
            VIEW_BEHIND();
        }
    }

    /* A cleared stage shows its text for a while and leads to the next one. The last stage ends the level. */
    HIDE(ENTRY_LEVEL_COMPLETE);
    HIDE(ENTRY_SHIELD_LOST);
    HIDE(ENTRY_STAGE_COMPLETE);
    if (gSpeederOutroTime > 0 && gGameState != GAME_WON) {
        gSpeederOutroTime += gFrameSeconds;
        if (gSpeederStage != HOTH_STAGE_FINAL) {
            limit = 6;
        } else {
            limit = 12.0f;

            /* At the end of the last stage the camera turns to the Shield Generator. */
            if (gSpeederOutroTime > limit / 3.0f) {
                if (actorGet(KIND_GUN, SHIELD_GENERATOR_INDEX) != gSpeederCameraTarget) {
                    gSpeederCameraTarget = actorGet(KIND_GUN, SHIELD_GENERATOR_INDEX);
                    gSpeederCameraPlace[2] = 100.0f;
                    vec3Set(gSpeederCameraPlace, 1500.0f, 1800.0f, 150.0f);
                    gSpeederCameraActive = 1;
                    gSpeederCameraSpin = -20.0f;
                    gSpeederCameraDelay = -1.0f;
                    gSpeederCameraDistance = 400.0f;
                    gSpeederCameraHeight = 100.0f;
                    gSpeederCameraAngle = 90.0f;
                    vec3Set(gSpeederCameraOffset, 0.0f, 0.0f, 0.0f);
                    viewSetProjection(-1.0f, -1.0f, 200.0f, 9000.0f);
                }
            }
        }
        if (gSpeederOutroTime > limit && !gSpeederIntroActive) {
            gSpeederOutroTime = 0.0f;
            if (++gSpeederStage == HOTH_STAGE_COUNT && gGameState != GAME_WON) {
                gGameState = GAME_WON;
                fadeStart(2.0f);
                gSpeederIntroActive = 0;
            } else {
                gSpeederIntroActive = 1;
                gSpeederIntroTime = 10.0f;
                speederStartStage(speeder, gSpeederStage);
                speederAimIntroCamera(speeder);
            }
        } else {
            for (hud.i = 0; hud.i < PILOT_FRAMES; hud.i++) {
                PLACE(hud.i + ENTRY_PILOT, OFF_SCREEN, 32);
            }
            if (gSpeederStage != HOTH_STAGE_FINAL) {
                PLACE(ENTRY_STAGE_COMPLETE, 160, 50);
                COLOR(ENTRY_STAGE_COMPLETE, 255, 255, 0, FADE(gSpeederOutroTime));
            } else {
                gSpeederTitleY = 112;
                PLACE(ENTRY_LEVEL_COMPLETE, 160, gSpeederTitleY);
                COLOR(ENTRY_LEVEL_COMPLETE, 255, 255, 0, FADE(gSpeederOutroTime));
                PLACE(ENTRY_SHIELD_LOST, 160, gSpeederTitleY + 64);
                COLOR(ENTRY_SHIELD_LOST, 255, 255, 0, FADE(gSpeederOutroTime));
                gSpeederPilotFrame++;
                gSpeederPilotFrame &= 0xFF;
                hud.i = (gSpeederPilotFrame & 0xE) >> 1;
                pilot = hud.i + ENTRY_PILOT;
                PLACE(pilot, 136, gSpeederTitleY + 16);
                COLOR(pilot, 0, 255, 0, 192);
            }
        }
    }

    /* Tow-cable status text and "Fire tow cable!" prompt. */
    if (gCableTextTime > 0.0 && gGameState != GAME_WON && !gSpeederIntroActive && gSpeederIntroTime <= 0.0f
        && gSpeederFlybyTime <= 0.0f && speeder->state != SPEEDER_TOO_FAR) {
        gCableTextTime -= gFrameSeconds;
        if (gCableTextTime > 0.0f) {
            PLACE(gCableTextSprite, 160, 50);
            COLOR(gCableTextSprite, 255, 255, 0, FADE(gCableTextTime));
            if (gCableTextSprite == ENTRY_CABLE_ATTACHED) {
                if (gCablesLeft > 0) {
                    formatText(text, "%s %s~f%2d", gTextCableAttached, gTextHarpoonsLeft, gCablesLeft);
                } else {
                    formatText(text, gTextCableAttached);
                }
                if (gCablesLeft == 0) {
                    formatText(text, "%s %s", gTextCableAttached, gTextNoHarpoonsLeft);
                }
                overlaySetText(ENTRY_CABLE_ATTACHED, text);
            }
        } else if (gSpeederCameraMode == SPEEDER_CAM_TARGET && !gCableAttached) {
            if (gChosenCamera == CAMERA_NEAR) {
                VIEW_BEHIND();
            } else {
                VIEW_COCKPIT();
            }
        }
    } else {
        HIDE(gCableTextSprite);
    }
    if (cableCanAttach(speeder) && speeder->state != SPEEDER_FALL && speeder->state != SPEEDER_BREAK
        && speeder->state != SPEEDER_GONE && gCableTripTextTime <= 0.0f) {
        COLOR(ENTRY_CABLE_READY, 255, 255, 0, 255);
        PLACE(ENTRY_CABLE_READY, 160, 32);
    } else {
        HIDE_BOTH(ENTRY_CABLE_READY);
    }

    /* Radar blips and eight directional threat wedges. */
    nearest = NONE;
    nearestAngle = 90.0f;
    for (hud.i = 0; hud.i < SECTOR_COUNT; hud.i++) {
        sectors[hud.i] = SECTOR_EMPTY;
    }
    hud.count = 0;
    sinCosDegrees(speeder->pose.angles[0], &sine, &cosine);
    for (hud.i = 0; hud.i < gSpeederRadarCount; hud.i++) {
        SUBTRACT3(delta, gSpeederRadarEntries[hud.i].position, speeder->pose.position);
        dot[0] = (delta[0] * cosine + delta[1] * sine) * 0.03;
        dot[1] = (delta[1] * cosine - delta[0] * sine) * -0.03;
        distanceSquared = dot[0] * dot[0] + dot[1] * dot[1];
        angle = atan2Degrees(dot[0], -dot[1]) + 22.5;
        if (angle < 0.0f) {
            angle += 360.0f;
        }
        if (angle > 360.0f) {
            angle -= 360.0f;
        }
        sector = angle / 45.0;
        if (sector < 0) {
            sector = 0;
        }
        if (sector > 7) {
            sector = 7;
        }
        if (sectors[sector] <= SECTOR_EMPTY) {
            sectors[sector] = SECTOR_ENEMY;
        }
        if ((gSpeederRadarEntries[hud.i].flags & RADAR_AIMS) && sectors[sector] < SECTOR_DANGER) {
            sectors[sector] = SECTOR_DANGER;
        }
        angle -= 22.5;
        if (angle > 180.0f) {
            angle -= 360.0f;
        }
        if (angle < 0.0f) {
            angle = -angle;
        }
        if (sector == 0 && angle < nearestAngle) {
            nearest = hud.i;
            freshness = 1.0f;
            nearestAngle = angle;
        }
        if (distanceSquared < 400.0f && hud.count < DOT_COUNT && gSpeederCameraMode) {
            id = hud.count + ENTRY_DOT;
            hud.x = dot[0] + (radarX + 20);
            hud.y = dot[1] + (radarY + 20);
            PLACE(id, hud.x, hud.y);
            COLOR(id, 255, 128, 0, 255);
            hud.count++;
        }
    }
    for (; hud.count < DOT_COUNT; hud.count++) {
        HIDE(hud.count + ENTRY_DOT);
    }

    /* The wedges around the radar: blue where an enemy is, blinking red where one aims at the player. */
    if (gSpeederIntroTime <= 0.0f && gSpeederCameraMode) {
        for (hud.i = 0; hud.i < SECTOR_COUNT; hud.i++) {
            if (!sectors[hud.i]) {
                HIDE(hud.i + ENTRY_SECTOR);
            } else {
                switch (hud.i) {
                case 0:
                    id = hud.i + ENTRY_SECTOR;
                    PLACE(id, radarX + 13, radarY + 1);
                    break;
                case 1:
                    id = hud.i + ENTRY_SECTOR;
                    PLACE(id, radarX + 23, radarY + 4);
                    break;
                case 2:
                    id = hud.i + ENTRY_SECTOR;
                    PLACE(id, radarX + 23, radarY + 14);
                    break;
                case 3:
                    id = hud.i + ENTRY_SECTOR;
                    PLACE(id, radarX + 23, radarY + 23);
                    break;
                case 4:
                    id = hud.i + ENTRY_SECTOR;
                    PLACE(id, radarX + 13, radarY + 23);
                    break;
                case 5:
                    id = hud.i + ENTRY_SECTOR;
                    PLACE(id, radarX + 3, radarY + 23);
                    break;
                case 6:
                    id = hud.i + ENTRY_SECTOR;
                    PLACE(id, radarX + 1, radarY + 14);
                    break;
                case 7:
                    id = hud.i + ENTRY_SECTOR;
                    PLACE(id, radarX + 3, radarY + 4);
                    break;
                default:
                    id = hud.i + ENTRY_SECTOR;
                    break;
                }
                if (sectors[hud.i] == SECTOR_DANGER && (gSpeederBlinkStep & 1)) {
                    COLOR(id, 255, 64, 0, 128);
                } else {
                    COLOR(id, 0, 0, 128, 128);
                }
            }
        }
    }

    /* "Challenge Point Awarded" banner after tripping an AT-AT. */
    if (gSpeederIntroTime <= 0.0f) {
        if (gCableTripTextTime > 0.0) {
            gCableTripTextTime -= gFrameSeconds;
            PLACE(ENTRY_CHALLENGE, 160, 60);
            overlaySetText(ENTRY_CHALLENGE, gTextChallengePointAwarded);
            COLOR(ENTRY_CHALLENGE, RANDOM_RANGE(0.5, 1.0) * 255.0, RANDOM_RANGE(0.5, 1.0) * 255.0,
                  RANDOM_RANGE(0.5, 1.0) * 255.0, 255);
            if (gCableTripTextTime < 0.0 && gSpeederCameraMode) {
                if (gChosenCamera == CAMERA_NEAR) {
                    VIEW_BEHIND();
                } else {
                    VIEW_COCKPIT();
                }
            }
        } else {
            HIDE_BOTH(ENTRY_CHALLENGE);
        }
    }

    /* Target display silhouette, name, and health percentage. */
    HIDE(ENTRY_TARGET_PROBE);
    HIDE(ENTRY_TARGET_ATAT);
    HIDE(ENTRY_TARGET_ATST);
    if (freshness >= 0.0f) {
        freshness -= gFrameSeconds;
    } else {
        lastTarget = NONE;
    }
    if (gSpeederCameraMode) {
        if (nearest >= 0 && nearest != lastTarget && !hidden) {
            soundPlay(SOUND_NEW_TARGET, 6, 0.5f, 32000, 0);
        }
        if (nearest < 0 && lastTarget >= 0 && freshness > 0.0f) {
            nearest = lastTarget;
        }
        if (nearest >= 0) {
            sprite = NONE;
            named = 0;

            /* Prefer a recent hit over the enemy closest to straight ahead. */
            actor = actorFind(gSpeederRadarEntries[nearest].kind, gSpeederRadarEntries[nearest].id);
            if (gSpeederHitTarget) {
                actor = gSpeederHitTarget;
                gSpeederRadarEntries[nearest].kind = actor->kind;
            } else if (gSpeederLastHitTarget && actor != gSpeederLastHitTarget && gDisplayTargetTime < 0.5) {
                gDisplayTargetTime = 0.0f;
            }
            switch (gSpeederRadarEntries[nearest].kind) {
            default:
                gSpeederLastHitTarget = 0;
                gSpeederHitTarget = 0;
                break;
            case KIND_PROBE:
                sprite = ENTRY_TARGET_PROBE;
                formatText(text, gTextProbeDroid);
                if (gSpeederHitTarget) {
                    named = 1;
                }
                /* Probe.health at +0x1A4 (probe_actor.c) */
                gSpeederRadarEntries[nearest].health =
                    *(float *)((char *)actor + 0x1A4) / BY_DIFFICULTY(10, 30, 50);
                break;
            case KIND_ATAT:
                sprite = ENTRY_TARGET_ATAT;
                formatText(text, gTextAtat);
                if (gSpeederHitTarget) {
                    named = 1;
                }
                gSpeederRadarEntries[nearest].health = ((Atat *)actor)->health / BY_DIFFICULTY(400, 1000, 1250);
                break;
            case KIND_ATST:
                sprite = ENTRY_TARGET_ATST;
                formatText(text, gTextAtst);
                if (gSpeederHitTarget) {
                    named = 1;
                }
                /* Atst.health at +0x1D4 (atst.h) */
                gSpeederRadarEntries[nearest].health =
                    *(float *)((char *)actor + 0x1D4) / BY_DIFFICULTY(200, 500, 750);
                break;
            }
            if (gSpeederRadarEntries[nearest].health <= 0) {
                gSpeederRadarEntries[nearest].health = 0;
            } else if (gSpeederRadarEntries[nearest].health < 0.01f) {
                gSpeederRadarEntries[nearest].health = 0.01;
            }
            hud.x = offset[0] + 103;
            hud.y = offset[1] + 176;
            if (sprite != NONE || gSpeederHitTarget) {
                hud.alpha = 255;
                if (gSpeederHitTarget) {
                    gDisplayTargetTime = 1.0f;
                    gSpeederLastHitTarget = gSpeederHitTarget;
                    gSpeederHitTarget = 0;
                    gSpeederFriendTextTime = 0.0f;
                }
                hud.red = (1 - (gSpeederRadarEntries[nearest].health - 0.5) * 2) * 255.0 * freshness;
                hud.green = gSpeederRadarEntries[nearest].health * 2 * 255.0f * freshness;
                CLAMP_COLOR(hud.red);
                CLAMP_COLOR(hud.green);
                gSpeederHitTarget = 0;
                if (!hidden && sprite != NONE) {
                    PLACE(sprite, hud.x, hud.y);
                    COLOR(sprite, hud.red, hud.green, 0, 255);
                }
            }
            if (named) {
                overlaySetText(ENTRY_TARGET_NAME, text);
                formatText(text, "~f3~o~c%d%%", (int)(gSpeederRadarEntries[nearest].health * 100.0f));
                overlaySetText(ENTRY_TARGET_HEALTH, text);
            }
            if (!hidden && sprite != NONE && !named) {
                HIDE_BOTH(ENTRY_TARGET_NAME);
                HIDE_BOTH(ENTRY_TARGET_HEALTH);
            }
            lastTarget = nearest;
            targetStrength = gSpeederRadarEntries[nearest].health;
        } else {
            gSpeederHitTarget = 0;
            gSpeederLastHitTarget = 0;
        }
    }

    /* Show the health of the enemy just hit. Outside the cockpit, show its name too. */
    if (gDisplayTargetTime > 0.0) {
        hud.x = offset[0] + 103;
        hud.y = offset[1] + 176;
        COLOR(ENTRY_TARGET_NAME, 255, 255, 0, (gDisplayTargetTime > 1.0 ? 1.0 : gDisplayTargetTime) * hud.alpha);
        if (hidden) {
            PLACE(ENTRY_TARGET_NAME, 160, 190);
        } else {
            HIDE_BOTH(ENTRY_TARGET_NAME);
        }
        COLOR(ENTRY_TARGET_HEALTH, 255, 255, 0, (gDisplayTargetTime > 1.0 ? 1.0 : gDisplayTargetTime) * hud.alpha);
        if (hidden) {
            PLACE(ENTRY_TARGET_HEALTH, 160, 200);
        } else {
            PLACE(ENTRY_TARGET_HEALTH, hud.x + 25, hud.y + 25);
        }
    } else {
        HIDE_BOTH(ENTRY_TARGET_NAME);
        HIDE_BOTH(ENTRY_TARGET_HEALTH);
    }

    /* Friendly-fire warning and post-respawn gameplay tip banners. */
    HIDE_BOTH(ENTRY_FRIEND_1);
    HIDE_BOTH(ENTRY_FRIEND_2);
    HIDE_BOTH(ENTRY_FRIEND_3);
    if (gSpeederIntroTime <= 0.0f && gSpeederOutroTime <= 0.0f && gSpeederRespawnTipTime <= 0.0f
        && gGameState != GAME_WON && gSpeederFriendTextTime > 0.0f) {
        gSpeederFriendTextTime -= gFrameSeconds;
        if (gSpeederFriendTextTime < 0.0f) {
            gSpeederFriendTextTime = 0.0f;
        }
        PLACE(gSpeederFriendText, 160, 60);
        COLOR(gSpeederFriendText, 255, 255, 0, FADE(gSpeederFriendTextTime));
    }
    HIDE_BOTH(ENTRY_TIP_BRAKES);
    HIDE_BOTH(ENTRY_TIP_SPEED);
    HIDE_BOTH(ENTRY_TIP_RADAR_RED);
    HIDE_BOTH(ENTRY_TIP_RADAR);
    if (gSpeederIntroTime <= 0.0f && gSpeederOutroTime <= 0.0f && gGameState != GAME_WON
        && gSpeederRespawnTipTime > 0.0f) {
        for (hud.i = 0; hud.i < PILOT_FRAMES; hud.i++) {
            PLACE(hud.i + ENTRY_PILOT, OFF_SCREEN, 32);
        }
        gSpeederPilotFrame++;
        gSpeederPilotFrame &= 0xFF;
        hud.i = (gSpeederPilotFrame & 0xE) >> 1;
        pilot = hud.i + ENTRY_PILOT;
        PLACE(pilot, 136, gSpeederTitleY + 16);
        COLOR(pilot, 0, 255, 0, 192);
        gSpeederRespawnTipTime -= gFrameSeconds;
        if (gSpeederRespawnTipTime < 0.0f) {
            gSpeederRespawnTipTime = 0.0f;
        }
        PLACE(gSpeederRespawnTips[gSpeederRespawnTipIndex], 160, 60);
        COLOR(gSpeederRespawnTips[gSpeederRespawnTipIndex], 255, 255, 0, FADE(gSpeederRespawnTipTime));
    }

    /* Nothing of all this shows once the speeder goes down, in a demo or with the display switched off. */
    if (speeder->state == SPEEDER_BREAK || speeder->state == SPEEDER_GONE || gHideDisplay
        || speeder->state == SPEEDER_FALL || gDemoTime > 0.0) {
        for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
            HIDE(hud.i);
        }
    }
}

/* Draws the display, without the cockpit while the speeder's own model is shown. */
void speederUpdateDisplay(Speeder *speeder)
{
    int flags;
    Node *node;
    int hidden;

    inputReadFlags(&flags);
    node = speeder->node;
    hidden = nodeGetVisible(node, 0) != 0;
    if (speeder->state == SPEEDER_OUTRO) {
        hidden = 1;
    }
    speederDrawDisplay(speeder, hidden);
}

/* The states of a speeder, its shots and the way of the player through the level. */

/* Lets a speeder go over to another state.
 * guess: distance to id as variables, and their order. They fit the original stack. */
void speederSetState(Speeder *speeder, int state)
{
    Vec3 forward;
    float distance;
    float facing;
    float tilt;
    float chance;
    float pitch;
    int volume;
    int id;
    int i;
    Vec3 zero = { 0.0f, 0.0f, 0.0f };

    speeder->state = state;

    /* Find the distance and direction to the center of the battle or the exit point. */
    vec3Copy(forward, speeder->matrix[1]);
    gSpeederGoalDirection[0] = speeder->goal[0] - speeder->matrix[3][0];
    gSpeederGoalDirection[1] = speeder->goal[1] - speeder->matrix[3][1];
    gSpeederGoalDirection[2] = speeder->goal[2] - speeder->matrix[3][2];
    distance = vec3Length(gSpeederGoalDirection);
    gSpeederGoalDistance = distance;
    vec3Normalize(gSpeederGoalDirection);
    facing = vec3Dot(forward, gSpeederGoalDirection);
    gSpeederGoalFacing = facing;
    gSpeederGoalSide = gSpeederGoalDirection[0] * forward[1] - gSpeederGoalDirection[1] * forward[0];
    switch (state) {
    case SPEEDER_FLY:
        if (speeder != 0) {
            speeder->flags &= ~ACTOR_IGNORED;
        }
        MAKE_SOLID(speeder);
        speeder->time = 0.0f;
        break;
    case 1:
        break;
    case SPEEDER_TOO_FAR:
        MAKE_SOLID(speeder);

        /* Turn back in the direction of a steep bank. Otherwise take the shorter turn. */
        tilt = speeder->pose.angles[2];
        if (tilt < -30.0f) {
            gSpeederTurnSide = -1;
        } else if (tilt > 30.0f) {
            gSpeederTurnSide = 1;
        } else if (gSpeederGoalSide < 0.0f) {
            gSpeederTurnSide = -1;
        } else {
            gSpeederTurnSide = 1;
        }
        gCableTextTime = 0.0f;
        break;
    case SPEEDER_UNK3:
        MAKE_SOLID(speeder);
        break;
    case SPEEDER_BREAK:
        MAKE_UNTOUCHABLE(speeder);
        speeder->speed = 0.0f;
        if (speeder->isPlayer) {
            cableRelease();
        }

        /* The speeder bursts. For the player a camera circles the wreck. */
        MAKE_UNTOUCHABLE(speeder);
        speeder->time = 0.0f;
        speeder->sparkTime = 0;
        if (speeder->isPlayer) {
            gSpeederCameraMode = SPEEDER_CAM_EXTERNAL;
            gSpeederCameraActive = 1;
            gSpeederCameraAngle = 0.0f;
            gSpeederCameraDistance = 50.0f;
            gSpeederCameraHeight = 30.0f;
            chance = RANDOM();
            if (chance < 0.5) {
                gSpeederCameraSpin = 45.0f;
            } else {
                gSpeederCameraSpin = -45.0f;
            }
            gSpeederCameraDelay = 0;
            gSpeederCameraTarget = (Actor *)speeder;
            vec3Set(gSpeederCameraOffset, 0.0f, 0.0f, 0.0f);
            speederUpdateCamera(speeder);
            gSpeederCameraDelay = 0.5f;
            cameraSwitch(CAMERA_WATCH);
        }
        gSpeederHitFlashTime = 0.0f;
        speeder->duration = 5;
        for (i = 0; i < 1; i++) {
            COPY3(forward, speeder->pose.position);
            SCATTER(forward, 5.0);
            particleAddCustom(forward, zero, PARTICLE_KIND_PUFF, 1.0f, 0, 1, PARTICLE_FACES_CAMERA, zero, 1.01f, 2.2f,
                              50.0f, SHOT_BY_PLAYER | SHOT_SILENT, 0, 0);
            volume = 32000;
            if (speeder->isPlayer) {
                pitch = RANDOM_PITCH(0.5, 1.5);
                soundPlay(SOUND_EXPLOSION, 6, pitch, volume, 0);
            } else {
                pitch = RANDOM_PITCH(0.5, 1.5);
                soundPlayAt(SOUND_EXPLOSION, 6, pitch, volume, speeder->matrix[3], 0);
            }
        }
        sparksStart(speeder->sparks, speeder->sparkVelocities, 4, 4, speeder->sparkTime, 50.0f);
        if (speeder->isPlayer) {
            gCableTripTextTime = -1.0f;
        }
        break;
    case SPEEDER_FALL:
        if (speeder->isPlayer) {
            cableRelease();
        }
        MAKE_SOLID(speeder);
        speeder->duration = 5;
        speeder->turnPush = 10.0f;
        speeder->risePush = -2.0f;
        speeder->time = 0.0f;

        /* The camera may switch to chase view when the player starts to fall. */
        if (speeder->isPlayer && (randomNumber() & 1) && gSpeederCameraMode != SPEEDER_CAM_CHASE) {
            speederResetChaser(speeder);
            gSpeederCameraMode = SPEEDER_CAM_CHASE;
            cameraSwitch(CAMERA_NEAR);
        }
        if (speeder->isPlayer) {
            gCableTripTextTime = -1.0f;
        }
        break;
    case SPEEDER_GONE:
        /* Losing a speeder can end a demo. Only the player's own speeder costs a life. */
        if (gDemoTime != 0.0f) {
            id = speeder->id;
            if (id == 0 || id == 1) {
                gDemoTime = 0.0f;
                gScreenBlackFrames = 4;
                levelRequest(LEVEL_MENU);
            }
        }
        if (speeder->isPlayer) {
            cableRelease();
        }
        MAKE_UNTOUCHABLE(speeder);
        speeder->time = 0.0f;
        KILL(speeder);
        if (speeder->isPlayer) {
            if (--gLives < 0) {
                END_LEVEL(GAME_LOST)
            }
        } else {
            gSpeedersLeft--;
        }
        if (speeder->isPlayer) {
            gCableTripTextTime = -1.0f;
        }
        break;
    case SPEEDER_OFF:
        vec3Set(speeder->pose.position, -5000.0f, -5000.0f, -5000.0f);
        vec3Set(speeder->pose.angles, -5000.0f, -5000.0f, -5000.0f);
        mat4FromPose(speeder->matrix, &speeder->pose);
        break;
    case SPEEDER_OUTRO:
        if (speeder->isPlayer) {
            cableRelease();
        }
        SHOW_NODE(speeder->node);
        SHOW_NODE(speeder->shadow);
        gCableTextTime = 0.0f;
        gDisplayTargetTime = 0.0f;
        gCableDropTime = 0.0f;
        gCableProgress = 0.0f;
        gCableTripTextTime = -1.0f;
        break;
    }
}

/* Fires a laser bolt from both wing cannons. */
void speederFire(Speeder *speeder)
{
    Vec3 offset;
    float strength;
    Mat4 m;

    if (gSpeederIntroTime > 0) {
        return;
    }
    if (speeder->isPlayer) {
        strength = 10.0f;
    } else {
        strength = 2.0f;
    }
    speeder->fireTime = 0.3f;
    offset[0] = 3.5f;
    offset[1] = 10.0f;
    offset[2] = 0.0f;
    shotFire(speeder->matrix, offset, 0, 1.0f, 1000.0f, 60.0f, strength, SHOT_BY_PLAYER | SHOT_SILENT,
             (Actor *)speeder);
    if (gSpeederCameraMode != SPEEDER_CAM_COCKPIT) {
        mat4Identity(m);
        vec3Copy(m[3], offset);
        mat4PostMultiply(m, speeder->matrix);
        particleAddOptional(m[3], 0, PARTICLE_KIND_FLASH, 0.75f, 0.1f);
    }
    offset[0] = -3.5f;
    offset[1] = 10.0f;
    offset[2] = 0.0f;
    shotFire(speeder->matrix, offset, 0, 1.0f, 1000.0f, 60.0f, strength, SHOT_BY_PLAYER | SHOT_SILENT,
             (Actor *)speeder);
    if (gSpeederCameraMode != SPEEDER_CAM_COCKPIT) {
        mat4Identity(m);
        vec3Copy(m[3], offset);
        mat4PostMultiply(m, speeder->matrix);
        particleAddOptional(m[3], 0, PARTICLE_KIND_FLASH, 0.75f, 0.1f);
    }
    soundPlayAt(SOUND_LASER, 6, 0.5f, 20000, speeder->matrix[3], 0);
}

/* Sets the battle-area center and 1300-unit boundary radius for the current stage. */
void speederSetStageCenter(Speeder *speeder)
{
    speeder->goalDistance = 1300.0f;
    speeder->goal[0] = gSpeederStageCenters[gSpeederStage][0];
    speeder->goal[1] = gSpeederStageCenters[gSpeederStage][1];
    speeder->goal[2] = gSpeederStageCenters[gSpeederStage][2];
}

/* Two seconds after the last enemy dies, starts the stage outro camera and fly-away. Returns 1 from then on. */
int speederCheckStageClear(Speeder *speeder)
{
    Vec3 offset;
    int message[2];
    float x;

    if (gEnemiesLeft == 0) {
        gSpeederClearTime += gFrameSeconds;
        if (gSpeederClearTime >= 2.0f) {
            if (gSpeederOutroTime <= 0.0f && gGameState != GAME_WON && gSpeederIntroActive == 0) {
                gSpeederOutroTime = 0.1f;
                gSpeederCameraTarget = actorFind(KIND_SPEEDER, 0);
                gSpeederCameraDistance = 30.0f;
                vec3Set(gSpeederCameraOffset, 0.0f, 0.0f, 0.0f);
                gSpeederCameraHeight = 10.0f;
                if (RANDOM() > 0.5) {
                    gSpeederCameraSpin = 30.0f;
                } else {
                    gSpeederCameraSpin = -30.0f;
                }
                gSpeederCameraActive = 1;
                gSpeederCameraAngle = 30.0f;
                gSpeederCameraDelay = 0;
                gSpeederCameraMode = SPEEDER_CAM_EXTERNAL;
                gSpeederCameraDistance = -1.0f;
                speeder->pose.position[2] = 75.0f;
                speeder->matrix[3][2] = 75.0f;
                x = (RANDOM() - 0.5) * 60.0;
                vec3Set(offset, x, 150.0f, (RANDOM() - 0.5) * 60.0);
                mat4TransformPoint(gSpeederCameraPlace, offset, speeder->matrix);
                if (gSpeederCameraPlace[2] < 20.0f) {
                    gSpeederCameraPlace[2] = speeder->matrix[3][2];
                }
                if (gSpeederStage == HOTH_STAGE_FINAL) {
                    message[0] = MESSAGE_BURN;
                    actorSend(actorGet(KIND_GUN, SHIELD_GENERATOR_INDEX), message);
                }
                vec3Set(speeder->goal, 1875.0f, 1825.0f, 120.0f);
                speeder->goalDistance = 50.0f;
                speederSetState(speeder, SPEEDER_TOO_FAR);
                cameraSwitch(CAMERA_WATCH);
            }
            return 1;
        }
    }
    return 0;
}

/* Resets HUD timers, tow-cable state and harpoon count for a fresh start or respawn. */
int speederResetState(Speeder *speeder)
{
    gSpeederRadarCount = 0;
    gSpeederBlinkStep = 0;
    gSpeederBlinkPhase = 0.0f;
    gDisplayBlinkTime = 0.0f;
    gDisplayTargetTime = 0.0f;
    gSpeederRespawnTime = 0.0f;
    gSpeederHitFlashTime = 0.0f;
    gSpeederTitleY = 0;
    gCableTextTime = 0.0f;
    gSpeederInvincible = 0;
    gCablePointCount = 0;
    gCableCorner = 0;
    gCableWrapDirection = 0;
    gCableDropTime = 0.0f;
    gCableProgress = 0.0f;
    gSpeederClearTime = 0.0f;
    gSpeederPilotFrame = 0;
    gSpeederOutroTime = 0.0f;
    gSpeederFriendTextTime = 0.0f;
    gSpeederFriendText = ENTRY_FRIEND_1;
    gSpeederLastHitTarget = 0;
    gSpeederHitTarget = 0;
    gSpeederFlybyTime = 0.0f;
    gSpeederRespawnTipTime = 0.0f;
    gCablesLeft = BY_DIFFICULTY(-1, 6, 3);
}

/* Tells all actors of a kind to go away, from number `first` on. A speeder ignores this message. */
#define SLEEP_ALL(list, kind, first) \
    for (i = first; i < list.count; i++) { \
        message = MESSAGE_VANISH; \
        actorSend(actorFind(kind, i), &message); \
    }

/* Starts a stage of the Battle of Hoth, resetting all enemies and placing the speeders. */
void speederStartStage(Speeder *speeder, int stage)
{
    SpawnGroup **parts;
    int i;
    int message;

    gSpeederStage = stage;
    parts = speeder->stages;
    if (parts[stage] == 0) {
        gSpeederStage = HOTH_STAGE_PROBES;
    }
    gSpeederClearTime = 0.0f;
    SLEEP_ALL(gSpeederList, KIND_SPEEDER, 1)
    SLEEP_ALL(gAtatList, KIND_ATAT, 0)
    SLEEP_ALL(gAtstList, KIND_ATST, 0)
    SLEEP_ALL(gProbeList, KIND_PROBE, 0)
    speederSpawnStage(speeder->stages, gSpeederStage);
    speederSetStageCenter((Speeder *)actorFind(KIND_SPEEDER, 0));
    speederPlaceForStage(gSpeederStage);
    gSpeederIntroActive = 0;
}

#define BURST_TIME 80           /* steps until the sparks start again */

/* The sound of the engine: lower while the speeder climbs or its flaps are out */
#define ENGINE_LOAD(speeder) \
    (((speeder)->pose.angles[1] * 2 + (speeder)->flapAngles[0] + (speeder)->flapAngles[1] \
        + (speeder)->flapAngles[2] + (speeder)->flapAngles[3]) / 1440.0f)

/* Fire and smoke at a burst speeder. */
#define BURN(speeder) \
    speeder->time += gFrameSeconds; \
    if ((randomNumber() & 3) == 0) { \
        COPY3(point, speeder->pose.position); \
        SCATTER(point, 5.0); \
        particleAdd(point, 0, PARTICLE_KIND_EXPLOSION, RANDOM() * 6.0f + 6.0); \
        if (speeder->isPlayer) { \
            soundPlay(SOUND_EXPLOSION, 6, RANDOM_PITCH(0.5, 1.5), 32000, 0); \
        } else { \
            soundPlayAt(SOUND_EXPLOSION, 6, RANDOM_PITCH(0.5, 1.5), 32000, speeder->matrix[3], 0); \
        } \
    } \
    if (randomNumber() & 4) { \
        COPY3(point, speeder->pose.position); \
        SCATTER(point, 5.0); \
        SMOKE(point); \
    } \
    if (speeder->time > speeder->duration) { \
        speederSetState(speeder, SPEEDER_GONE); \
    } \
    speeder->sparkTime++; \
    if (speeder->sparkTime == BURST_TIME) { \
        sparksStart(speeder->sparks, speeder->sparkVelocities, 4, 4, speeder->sparkTime, 50.0f); \
    } \
    sparksShow(speeder->matrix[3], speeder->sparks, speeder->sparkVelocities, 4, speeder->sparkTime, \
               SHOT_KILLS_SHIP | SHOT_BY_PLAYER | SHOT_SILENT, speeder, PARTICLE_TYPE_SPARKS)

/* Smoke and flames behind a falling speeder, until it breaks up. */
#define TRAIL(speeder) \
    speeder->time += gFrameSeconds; \
    if (randomNumber() & 4) { \
        particleAddColored(speeder->pose.position, 0, PARTICLE_KIND_FLAME, RANDOM() + 2.5, 0.5f, 10, 10, 10, 150, 0); \
    } \
    if (randomNumber() & 2) { \
        particleAdd(speeder->pose.position, 0, PARTICLE_KIND_FLAME, RANDOM() + 2.5); \
    } \
    if (speeder->time > speeder->duration) { \
        speederSetState(speeder, SPEEDER_BREAK); \
    }

/* Stationary flyby camera planted at the speeder's current position. */
#define VIEW_FLYBY(speeder) \
    gSpeederCameraMode = SPEEDER_CAM_EXTERNAL; \
    gSpeederCameraDelay = 0; \
    gSpeederCameraActive = 1; \
    gSpeederCameraDistance = -1.0f; \
    gSpeederCameraTarget = (Actor *)speeder; \
    vec3Set(gSpeederCameraOffset, 0.0f, 0.0f, 0.0f); \
    gSpeederCameraHeight = 0; \
    COPY3(gSpeederCameraPlace, speeder->matrix[3]); \
    cameraSwitch(CAMERA_WATCH)

/* Camera on the other side of the speeder, seen from gCableAtat or speeder->goal: both are in the picture. */
#define VIEW_GOAL(speeder) \
    gSpeederCameraMode = SPEEDER_CAM_TARGET; \
    gSpeederCameraActive = 1; \
    gSpeederCameraAngle = 0.0f; \
    gSpeederCameraDistance = 50.0f; \
    gSpeederCameraHeight = 10.0f; \
    gSpeederCameraSpin = 0.0f; \
    gSpeederCameraDelay = 0; \
    vec3Set(gSpeederCameraOffset, 0.0f, 0.0f, 0.0f); \
    gSpeederCameraTarget = (Actor *)speeder; \
    cameraSwitch(CAMERA_WATCH)

/*
 * Updates one speeder per frame; speeder 0 also drives Hoth stage flow, HUD, audio and camera input.
 * guess: other, part, kind, aimed and heading as variables, and the order of the locals.
 * They fit the original stack.
 */
void speederUpdate(Speeder *speeder)
{
    int flags;
    int alpha;
    float pitch;
    float volume;
    Speeder *other;
    int part;
    Vec3 zero = { 0.0f, 0.0f, 0.0f };
    Aim aim;
    Vec3 point;
    int kind;
    Atat *aimed;
    float heading;
    float angle;
    AmountMessage message;
    Vec3 toGoal;
    float distance;
    static float held = 0.0f;       /* how long the camera button is held, starts again each second */
    static float heldInAll = 0.0f;

    if (speeder->state == SPEEDER_OFF) {
        return;
    }
    if (speeder->id == 0) {
        /* Level startup/exit, HUD update, harpoon trigger, engine sound, and stage-clear check. */
        if (gSpeederIntroTime <= 0) {
            gLevelTime += gFrameSeconds;
        }

        /* The level begins with the intro of stage one, a demo with one of the first three stages. */
        if (gGameState == GAME_BEGIN) {
            gGameState = GAME_FADE_IN;
            fadeStart(2.0f);
            speederResetState(speeder);
            gControlLayout = SLOT.controlLayouts[LAYOUT_OF_SPEEDER];
            SET_CONTROLS_OPTION(gControlLayout & 0xF);
            optionsApply();
            missionSelectByLevel(gLevel);
            gLevelTime = 0.0;
            gChallengePointsTotal = 3;
            gChallengePoints = 0;
            gCableTripTextTime = -1.0f;
            gChosenCamera = CAMERA_NEAR;
            gSpeederRespawnTipIndex = 0;
            gSpeederFriendTextIndex = 0;
            levelFadeIn();
            gSpeederTurnSide = 0;
            gSpeederStage = HOTH_STAGE_PROBES;
            if (gDemoTime > 0.0) {
                other = (Speeder *)actorFind(KIND_SPEEDER, 1);
                cameraSetTarget(CAMERA_WATCH, other->matrix, PLACE_MATRIX);
                gChasers->target = actorFind(KIND_SPEEDER, 1);
                part = RANDOM() * 3.0f;
                gSpeederStage = part;
                if (gSpeederStage >= HOTH_STAGE_FINAL) {
                    gSpeederStage = HOTH_STAGE_ATAT;
                }
            }
            speederStartStage(speeder, gSpeederStage);
            speederAimIntroCamera(speeder);
            gSpeederIntroTime = 10.0f;
            if (gDemoTime > 0.0) {
                gSpeederIntroTime = 5.0f;
            }
            gSpeederIntroActive = 1;
            gSpeedersLeft = 4;
        } else if (gGameState == GAME_FADE_IN) {
            levelFadeIn();
        } else if (gGameState == GAME_WON) {
            levelLeave(TO_NEXT_LEVEL);
        } else if (gGameState == GAME_LOST) {
            levelLeave(TO_GAME_OVER);
        }
        speederUpdateDisplay(speeder);

        /* Each press of the button fires at most one tow cable. */
        if (HELD(speeder.harpoon)) {
            if (speeder->health > 0.0f && speeder->state != SPEEDER_FALL && speeder->state != SPEEDER_BREAK
                && !IS_DEAD(speeder) && gCableTripTextTime <= 0.0f && gSpeederIntroActive == 0
                && !(gSpeederHeldButtons & HELD_HARPOON)) {
                gSpeederHeldButtons |= HELD_HARPOON;
                cableFire(speeder);
            }
        } else {
            gSpeederHeldButtons &= ~HELD_HARPOON;
        }
        cableFindAtat(speeder);

        /* The engine sounds lower in a climb and with open flaps. In a fall it howls higher and higher. */
        soundSetRange(50.0f, 600.0f);
        if (speeder->state == SPEEDER_FALL) {
            pitch = (1.0 - 0.5) * (speeder->time / speeder->duration) + 0.5 - ENGINE_LOAD(speeder);
            volume = 32000.0f;
            if (gSpeederCameraMode) {
                soundPlay(SOUND_ENGINE, 6, pitch, volume, 1);
            } else {
                soundPlayAt(SOUND_ENGINE, 6, pitch, volume, speeder->matrix[3], 1);
            }
        } else if (speeder->state != SPEEDER_BREAK && speeder->state != SPEEDER_GONE) {
            pitch = 0.5f - ENGINE_LOAD(speeder);
            volume = 20000.0f;
            if (gSpeederCameraMode) {
                soundPlay(SOUND_ENGINE, 6, pitch, volume, 1);
            } else {
                soundPlayAt(SOUND_ENGINE, 6, pitch, volume, speeder->matrix[3], 1);
            }
        }

        /* A cleared stage leads to its outro, a speeder without health goes down. */
        if (speeder->state != SPEEDER_GONE && speeder->state != SPEEDER_BREAK && speeder->state != SPEEDER_FALL
            && speederCheckStageClear(speeder) && gSpeederIntroTime <= 0.0f && speeder->state != SPEEDER_OUTRO) {
            speederSetState(speeder, SPEEDER_OUTRO);
        }
        if (speeder->health <= 0.0f) {
            if (speeder->state == SPEEDER_FLY || speeder->state == SPEEDER_UNK3
                || speeder->state == SPEEDER_TOO_FAR) {
                speederSetState(speeder, SPEEDER_FALL);
            }
        }
    }
    if (speeder->isPlayer) {
        /* Player boundary check, screen flashes, button skip, and state timers. */
        if ((speeder->state == SPEEDER_FLY || speeder->state == SPEEDER_UNK3)
            && speeder->goalDistance < gSpeederGoalDistance && (!gSpeederInvincible & 1)
            && gSpeederGoalFacing < 0) {
            speederSetState(speeder, SPEEDER_TOO_FAR);
        }

        /* The picture comes back from white after a crash, and flashes orange at a hit. */
        if (gSpeederRespawnTime > -0.5) {
            if (gChosenCamera > 0 && gSpeederIntroTime <= 0.0f) {
                cameraSwitch(gChosenCamera);
            }
            gSpeederRespawnTime -= gFrameSeconds;
            alpha = gSpeederRespawnTime / 1.0 * 255.0;
            CLAMP_BYTE(alpha)
            if (gGameState == GAME_RUNS) {
                overlaySetPosition(COVER_RED_GREEN, 255, 255);
                overlaySetPosition(COVER_BLUE_ALPHA, 255, alpha);
            }
        } else if (gSpeederHitFlashTime > -0.5) {
            gSpeederHitFlashTime -= gFrameSeconds;
            alpha = gSpeederHitFlashTime / 1.0 * 255.0;
            CLAMP_BYTE(alpha)
            if (gGameState == GAME_RUNS) {
                overlaySetPosition(COVER_RED_GREEN, 255, 128);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, alpha);
            }
        }
        if (gDisplayTargetTime >= 0.0) {
            gDisplayTargetTime -= gFrameSeconds;
        }

        /* Thrust or fire cuts the intro and the sight of the wreck short. */
        inputReadFlags(&flags);
        if (HELD(speeder.thrust) || HELD(speeder.fire)) {
            if (gSpeederIntroTime < 8.0f && gSpeederIntroTime > 0.0f) {
                gSpeederIntroTime = 0.001f;
            }
            if (speeder->state == SPEEDER_BREAK && speeder->time > 1.0) {
                speederSetState(speeder, SPEEDER_GONE);
                speeder->time = 3.0f;
            }
        }

        /* Tapping the button fires faster than holding it down. */
        if (!HELD(speeder.fire)) {
            if (speeder->fireTime > 0.1) {
                speeder->fireTime = 0.1f;
            }
        }
        if (speeder->fireTime > 0.0) {
            speeder->fireTime -= gFrameSeconds;
        }
        switch (speeder->state) {
        case SPEEDER_OUTRO:
            speeder->time += gFrameSeconds;
            mat4ToPose(speeder->matrix, &speeder->pose);
            speeder->pose.angles[1] = 0.0f;
            mat4FromPose(speeder->matrix, &speeder->pose);
            break;
        case SPEEDER_FLY:
            speeder->time += gFrameSeconds;
            break;
        case SPEEDER_FALL:
            TRAIL(speeder);
            break;
        case SPEEDER_BREAK:
            BURN(speeder);
            break;
        case SPEEDER_GONE:
            /* The picture turns white. Then the player flies again, from the start of the stage and with a tip. */
            speeder->time += gFrameSeconds;
            if (speeder->isPlayer) {
                if (speeder->time < 3.0 * 1.1) {
                    if (speeder->time < 3.0) {
                        alpha = speeder->time / 3.0 * 255.0;
                        CLAMP_BYTE(alpha)
                        if (gGameState == GAME_RUNS) {
                            overlaySetPosition(COVER_RED_GREEN, 255, 255);
                            overlaySetPosition(COVER_BLUE_ALPHA, 255, alpha);
                        }
                    }
                } else {
                    if (gGameState == GAME_RUNS) {
                        overlaySetPosition(COVER_RED_GREEN, 255, 255);
                        overlaySetPosition(COVER_BLUE_ALPHA, 255, 255);
                    }
                    if (gSpeederStage < HOTH_STAGE_COUNT) {
                        speederSetState(speeder, SPEEDER_FLY);
                        speeder->health = BY_DIFFICULTY(100.0f, 110, 100);
                        gSpeederRespawnTime = 1.5f;
                        speeder->pose.position[0] = gSpeederStartPoses[gSpeederStage][0].position[0];
                        speeder->pose.position[1] = gSpeederStartPoses[gSpeederStage][0].position[1];
                        speeder->pose.position[2] = gSpeederStartPoses[gSpeederStage][0].position[2];
                        speeder->pose.angles[0] = gSpeederStartPoses[gSpeederStage][0].angles[0];
                        speeder->pose.angles[1] = gSpeederStartPoses[gSpeederStage][0].angles[1];
                        speeder->pose.angles[2] = gSpeederStartPoses[gSpeederStage][0].angles[2];
                        mat4FromPose(speeder->matrix, &speeder->pose);
                        gCableAttached = 0;
                        gCablePointCount = 0;
                        gCableDropTime = 0.0f;
                        speederResetState(speeder);
                        if (gChosenCamera == CAMERA_NEAR) {
                            speederResetChaser(speeder);
                            gSpeederCameraMode = SPEEDER_CAM_CHASE;
                            cameraSwitch(CAMERA_NEAR);
                        } else {
                            gSpeederCameraMode = SPEEDER_CAM_COCKPIT;
                            gSpeederLivesTime = 4.0f;
                            cameraSwitch(CAMERA_EYES);
                        }
                        SHOW_NODE(speeder->node);
                        SHOW_NODE(speeder->shadow);
                        gSpeederRespawnTipTime = 4.0f;
                        gSpeederRespawnTipIndex++;
                        if (gSpeederRespawnTipIndex >= 4) {
                            gSpeederRespawnTipIndex = 0;
                        }
                    }
                }
            }
            break;
        }
    } else {
        /* AI wingman state update and target firing. */
        switch (speeder->state) {
        case SPEEDER_FALL:
            TRAIL(speeder);
            mat4ToPose(speeder->matrix, &speeder->pose);
            speeder->pose.angles[2] += 10.0f;
            if (speeder->pose.angles[2] >= 180.0f) {
                speeder->pose.angles[2] -= 360.0f;
            }
            mat4FromPose(speeder->matrix, &speeder->pose);
            break;
        case SPEEDER_BREAK:
            BURN(speeder);
            break;
        case SPEEDER_FLY:
            if (speeder->health <= 0.0f && speeder->state == SPEEDER_FLY) {
                speederSetState(speeder, SPEEDER_FALL);
            }
            if (speeder->fireTime > 0.0) {
                speeder->fireTime -= gFrameSeconds;
            }
            if (speeder->fireTime <= 0) {
                aim.target = 0;
                aim.locked = 0;
                aimFind(&aim, (Target *)speeder, speeder->matrix[3], gSpeederTargetKinds, 400.0f, 0.9659258f);
                if (aim.target != 0) {
                    kind = aim.target->kind;
                    if (kind == KIND_ATAT || kind == KIND_ATST || kind == KIND_PROBE) {
                        speederFire(speeder);
                    }
                }
            }
            break;
        }
    }
    if (speeder->id == 0) {
        /* Camera mode buttons, target-tracking orbit angle, and chase camera distance. */
        gSpeederRadarCount = 0;
        if (speeder->state != SPEEDER_BREAK && speeder->state != SPEEDER_FALL && speeder->state != SPEEDER_GONE
            && gSpeederIntroActive == 0 && gSpeederIntroTime <= 0.0f && gSpeederOutroTime <= 0.0f
            && gSpeederFlybyTime <= 0.0f && gCameraIndex != NO_CAMERA) {
            /* A tap on the button goes to the next view. Held down, it plants the camera at this place. */
            if (HELD(speeder.view)) {
                if (gNameIsWampaStompa && HELD(left)) {
                    gPlayerSteersWalker = 1;
                }
                if (!(gSpeederHeldButtons & HELD_VIEW)) {
                    gSpeederHeldButtons |= HELD_VIEW;
                } else {
                    held += gFrameSeconds;
                    heldInAll += gFrameSeconds;
                    if (held > 1.0) {
                        held = 0.0f;
                        switch (gSpeederCameraMode) {
                        case SPEEDER_CAM_EXTERNAL:
                        case SPEEDER_CAM_CHASE:
                        case SPEEDER_CAM_COCKPIT:
                        case SPEEDER_CAM_TARGET:
                            VIEW_FLYBY(speeder);
                        }
                    }
                }
            } else {
                if ((gSpeederHeldButtons & HELD_VIEW) && heldInAll < 0.9) {
                    switch (gSpeederCameraMode) {
                    case SPEEDER_CAM_CHASE:
                        gSpeederCameraMode = SPEEDER_CAM_COCKPIT;
                        gSpeederCameraActive = 1;
                        cameraMoveTo(CAMERA_EYES, 0.5f);
                        if (gSpeederRespawnTime <= -0.5) {
                            gChosenCamera = CAMERA_EYES;
                        }
                        gSpeederLivesTime = 4.0f;
                        break;
                    case SPEEDER_CAM_COCKPIT:
                        VIEW_GOAL(speeder);
                        if (gSpeederRespawnTime <= -0.5) {
                            gChosenCamera = CAMERA_NEAR;
                        }
                        break;
                    case SPEEDER_CAM_EXTERNAL:
                    case SPEEDER_CAM_TARGET:
                        speederResetChaser(speeder);
                        gSpeederCameraMode = SPEEDER_CAM_CHASE;
                        cameraSwitch(CAMERA_NEAR);
                        if (gSpeederRespawnTime <= -0.5) {
                            gChosenCamera = CAMERA_NEAR;
                        }
                        break;
                    }
                }
                gSpeederHeldButtons &= ~HELD_VIEW;
                heldInAll = 0.0f;
                held = 0.0f;
            }

            /* Four more buttons each go straight to one view. */
            if (HELD(camera[0])) {
                gSpeederHeldButtons |= HELD_CAMERA_COCKPIT;
            } else {
                if ((gSpeederHeldButtons & HELD_CAMERA_COCKPIT) && gSpeederCameraMode != SPEEDER_CAM_COCKPIT) {
                    gSpeederCameraMode = SPEEDER_CAM_COCKPIT;
                    gSpeederCameraActive = 1;
                    cameraSwitch(CAMERA_EYES);
                    if (gSpeederRespawnTime <= -0.5) {
                        gChosenCamera = CAMERA_EYES;
                    }
                    gSpeederLivesTime = 4.0f;
                }
                gSpeederHeldButtons &= ~HELD_CAMERA_COCKPIT;
            }
            if (HELD(camera[1])) {
                gSpeederHeldButtons |= HELD_CAMERA_CHASE;
            } else {
                if ((gSpeederHeldButtons & HELD_CAMERA_CHASE) && gSpeederCameraMode != SPEEDER_CAM_CHASE) {
                    speederResetChaser(speeder);
                    gSpeederCameraMode = SPEEDER_CAM_CHASE;
                    cameraSwitch(CAMERA_NEAR);
                    if (gSpeederRespawnTime <= -0.5) {
                        gChosenCamera = CAMERA_NEAR;
                    }
                }
                gSpeederHeldButtons &= ~HELD_CAMERA_CHASE;
            }
            if (HELD(camera[2])) {
                gSpeederHeldButtons |= HELD_CAMERA_TARGET;
            } else {
                if ((gSpeederHeldButtons & HELD_CAMERA_TARGET) && gSpeederCameraMode != SPEEDER_CAM_TARGET) {
                    VIEW_GOAL(speeder);
                    if (gSpeederRespawnTime <= -0.5) {
                        gChosenCamera = CAMERA_NEAR;
                    }
                }
                gSpeederHeldButtons &= ~HELD_CAMERA_TARGET;
            }
            if (HELD(camera[3])) {
                gSpeederHeldButtons |= HELD_CAMERA_FLYBY;
            } else {
                if (gSpeederHeldButtons & HELD_CAMERA_FLYBY) {
                    VIEW_FLYBY(speeder);
                }
                gSpeederHeldButtons &= ~HELD_CAMERA_FLYBY;
            }
        }

        /* Look past the speeder toward the selected AT-AT or the stage goal. */
        if (gSpeederCameraMode == SPEEDER_CAM_TARGET && speeder->state != SPEEDER_OUTRO
            && gSpeederIntroTime <= 0.0f && gSpeederIntroActive == 0) {
            vec3Set(gSpeederCameraOffset, 0.0f, 0.0f, 0.0f);
            gSpeederCameraTarget = (Actor *)speeder;
            COPY3(toGoal, speeder->goal);
            aimed = gCableAtat;
            if (aimed != 0) {
                COPY3(toGoal, aimed->matrix[3]);
            }
            if (toGoal[0] != speeder->matrix[3][0] || toGoal[1] != speeder->matrix[3][1]
                || toGoal[2] != speeder->matrix[3][2]) {
                SUBTRACT3(toGoal, toGoal, speeder->matrix[3]);
                vec3Normalize(toGoal);
                heading = atan2Degrees(toGoal[0], toGoal[1]);
                angle = heading - speeder->pose.angles[0];
                while (angle < -180.0f) {
                    angle += 360.0f;
                }
                while (angle > 180.0f) {
                    angle -= 360.0f;
                }
                gSpeederCameraAngle = angle;
                gSpeederCameraDistance = 50.0f;
                gSpeederCameraHeight = 0;
                if (gSpeederCameraAngle < -180.0f) {
                    gSpeederCameraAngle += 360.0;
                }
                if (gSpeederCameraAngle > 180.0f) {
                    gSpeederCameraAngle -= 360.0;
                }
            }
        }

        /* The camera falls back when the speeder thrusts and comes closer when it brakes. */
        if (gSpeederCameraMode == SPEEDER_CAM_CHASE && speeder->state != SPEEDER_TOO_FAR) {
            distance = 50.0f;
            if (HELD(speeder.rightBrake) || HELD(speeder.brakes)) {
                distance -= 12.0f;
            }
            if (HELD(speeder.leftBrake) || HELD(speeder.brakes)) {
                distance -= 12.0f;
            }
            if (HELD(speeder.thrust)) {
                distance += 20.0f;
            }
            message.kind = MESSAGE_SET_DISTANCE;
            message.amount = distance;
            actorSend(actorFind(KIND_CHASER, 0), &message);
        }
    }
}

/* How a speeder flies, the paths of the wingmen, drawing, and the messages for 'Spdr'. */

float gSpeederDetailDistances[] = { 120.0f, 200.0f, -1.0f }; /* distances for nodeShowDetail */

#define IS_HIDDEN_STATE(state) ((state) == SPEEDER_BREAK || (state) == SPEEDER_GONE || (state) == SPEEDER_OFF)

#define MAX_HEALTH BY_DIFFICULTY(100, 110, 100)

#define ABS_DOUBLE(x) ((x) < 0.0 ? -(x) : (x))

/* The ground below a position, and how high the speeder is above it. */
#define FIND_GROUND(speeder, position) \
    COPY3(ground, position); \
    ground[2] = terrainGetTopHeight(ground[0], ground[1], normal, slope, TERRAIN_GROUND); \
    if (ground[2] == NO_GROUND) { \
        ground[2] = 0; \
    } \
    (speeder)->height = (position)[2] - ground[2]

#define SET_NODE(node, m) \
    if (node) { \
        nodeSetMatrix(node, m); \
    }

#define LIMIT(x, low, high) \
    if (x < low) { \
        x = low; \
    } \
    if (x > high) { \
        x = high; \
    }

/*
 * Moves a speeder: the first by the stick, the others along a path.
 * guess: which of its numbers have a name. The frame of the original holds one
 * more value at minSpeed, six before ahead, four behind it and one at the end.
 * Nothing touches these places, as with values that IDO keeps in a register
 * or folds.
 */
void speederUpdateLate(Speeder *speeder)
{
    Pose old;
    float speed;
    float climb;
    float limit;
    float minSpeed = 30.0f;
    float tilt;
    Vec3 forward;
    Vec3 change;
    Vec3 ground;
    int i;
    Mat4 m;
    Vec3 normal;
    Vec3 slope;
    Vec3 side;
    float wide;
    float deep;
    float lean;
    float angle;
    float turn;
    Atat *target;
    int flags;
    Mat4 place;
    Mat4 goal;
    float flapBrake = 25.0f;    /* speed lost by the open brake flap of one side */
    float boostSpeed = 70.0f;
    float flapTurn = 10.0f;     /* bank by the open brake flap of one side */
    float turnFade = 80.0f;     /* how much turnPush and risePush lose in a frame */
    float riseFade = 20.0f;
    float ease = 0.2f;          /* part of the way to the wanted angle in a frame */
    Vec3 ahead;
    float lowest = 10.0f;       /* heights: under low the nose is pushed up, over high down */
    float low = 25.0f;
    float high = 125.0f;
    float highest = 200.0f;
    Mat4 smoke;
    float alpha;
    float ratio;
    short grey;
    float chance;

    if (speeder->state == SPEEDER_OFF) {
        return;
    }
    mat4ToPose(speeder->matrix, &speeder->pose);
    COPY3(old.position, speeder->pose.position);
    COPY3(old.angles, speeder->pose.angles);

    /* A wingman follows its path while healthy. In a fall, hitting the ground triggers an explosion. */
    if (speeder->isPlayer == 0 && gSpeederIntroTime <= 0.0f) {
        if (speeder->health <= 0.0f) {
            switch (speeder->state) {
            case SPEEDER_FALL:
                speeder->speed = 150.0f;
                mat4GetRowVec3(speeder->matrix, 1, forward);
                vec3AddScaled(speeder->matrix[3], speeder->matrix[3], speeder->speed * gFrameSeconds, forward);
                speeder->matrix[3][2] -= 20.0 * gFrameSeconds;
                FIND_GROUND(speeder, speeder->matrix[3]);
                if (speeder->height < 2.0f) {
                    speeder->matrix[3][2] = 1.0f;
                    speederSetState(speeder, SPEEDER_BREAK);
                }
                mat4ToPose(speeder->matrix, &speeder->pose);
                break;
            case SPEEDER_BREAK:
                speeder->speed = 0;
                break;
            }
        } else {
            Vec3 toPlace;
            Vec3 direction;
            float distanceSquared;
            float heading;
            int isFollowing;
            int point;
            float step;
            Mat4 turned;

            point = speeder->follower.points[0];
            if (point & 1) {
                speeder->follower.branch = RANDOM() * 2;
            }

            /* The path goes around the AT-AT of this wingman or, once that is gone, the middle of the battle. */
            isFollowing = 1;
            if (speeder->goalActor == 0) {
                isFollowing = 0;
            } else {
                target = (Atat *)speeder->goalActor;
                if (target->state == ATAT_STATE_DEAD || target->state == ATAT_STATE_HIDDEN) {
                    isFollowing = 0;
                }
            }
            if (!isFollowing) {
                pathFollow(&speeder->follower, place);
                place[3][0] = place[3][0] + gSpeeders->goal[0];
                place[3][1] = place[3][1] + gSpeeders->goal[1];
                place[3][2] = place[3][2] + gSpeeders->goal[2];
            } else {
                pathFollow(&speeder->follower, place);
                mat4Copy(goal, speeder->goalActor->matrix);
                goal[3][2] = 0.0f;
                mat4PostMultiply(place, goal);
            }

            /* Near its path, or very far away, a wingman is put on it. Otherwise it flies there first. */
            SUBTRACT3(toPlace, place[3], speeder->matrix[3]);
            distanceSquared = toPlace[0] * toPlace[0] + toPlace[1] * toPlace[1] + toPlace[2] * toPlace[2];
            if (distanceSquared < 1600.0 || distanceSquared > 16000000.0
                || ((gCameraIndex == CAMERA_WATCH || gCameraIndex == CAMERA_NEAR) && gDemoTime > 0.0)) {
                mat4Copy(speeder->matrix, place);
                mat4ToPose(speeder->matrix, &speeder->pose);
            } else {
                step = 183.0 * gFrameSeconds;
                COPY3(direction, toPlace);
                vec3Normalize(direction);
                heading = atan2Degrees(-direction[0], direction[1]);
                mat4FromAngles(turned, heading, asinDegrees(direction[2]), 0.0f);
                turned[3][0] = speeder->matrix[3][0] + direction[0] * step;
                turned[3][1] = speeder->matrix[3][1] + direction[1] * step;
                turned[3][2] = speeder->matrix[3][2] + direction[2] * step;
                COPY_MATRIX(speeder->matrix, turned);
                mat4ToPose(speeder->matrix, &speeder->pose);
            }
            FIND_GROUND(speeder, speeder->matrix[3]);
        }
    } else {
        /* Player speed, thrust/brakes, steering, pitch, and altitude limits. */
        inputReadFlags(&flags);
        speed = 120;
        if (speeder->state != SPEEDER_TOO_FAR && gSpeederOutroTime <= 0.0f && gSpeederFlybyTime <= 0.0f) {
            if (HELD(speeder.leftBrake) || HELD(speeder.brakes)) {
                speed -= flapBrake;
            }
            if (HELD(speeder.rightBrake) || HELD(speeder.brakes)) {
                speed -= flapBrake;
            }
            if (HELD(speeder.thrust)) {
                speed += boostSpeed;
            }
        }
        if (speed < minSpeed) {
            speed = minSpeed;
        }
        if (gCableAttached) {
            speed *= 0.6;
        }
        /* These limits have no effect: the 'else' of the second one always sets the wanted speed. */
        if (speed - speeder->speed > speeder->faster) {
            speeder->speed += speeder->faster;
        } else {
            speeder->speed = speed;
        }
        if (speed - speeder->speed < -speeder->slower) {
            speeder->speed -= speeder->slower;
        } else {
            speeder->speed = speed;
        }
        if (speeder->state == SPEEDER_BREAK || speeder->state == SPEEDER_GONE || gSpeederIntroTime > 0.0f) {
            speeder->speed = 0.0f;
        }
        mat4GetRowVec3(speeder->matrix, 1, forward);
        vec3AddScaled(speeder->pose.position, old.position, speeder->speed * gFrameSeconds, forward);
        FIND_GROUND(speeder, speeder->pose.position);

        /* The stick banks the speeder. Too far away, and at the end of a stage, it turns to its goal on its own. */
        turn = 0;
        vec3Copy(ahead, speeder->matrix[1]);
        SUBTRACT3(gSpeederGoalDirection, speeder->goal, speeder->matrix[3]);
        gSpeederGoalDistance = vec3Length(gSpeederGoalDirection);
        vec3Normalize(gSpeederGoalDirection);
        gSpeederGoalFacing = vec3Dot(ahead, gSpeederGoalDirection);
        gSpeederGoalSide = gSpeederGoalDirection[0] * ahead[1] - gSpeederGoalDirection[1] * ahead[0];
        switch (speeder->state) {
        case SPEEDER_FLY:
            if (gSpeederIntroTime <= 0.0f && gSpeederFlybyTime <= 0.0f) {
                if (ABS_DOUBLE(STICK_X) > 0.2) {
                    turn = STICK_X * 1.4 * 70.0;
                }
                if (HELD(right) && gPlayerSteersWalker == 0) {
                    turn = 70.0f;
                }
                if (HELD(speeder.rightBrake) || HELD(speeder.brakes)) {
                    turn += flapTurn;
                }
                if (HELD(left) && gPlayerSteersWalker == 0) {
                    turn = -70.0f;
                }
                if (HELD(speeder.leftBrake) || HELD(speeder.brakes)) {
                    turn -= flapTurn;
                }
            }
            break;
        case SPEEDER_TOO_FAR:
        case SPEEDER_OUTRO:
            if (gSpeederGoalDistance < speeder->goalDistance - 150.0f) {
                speederSetState(speeder, SPEEDER_FLY);
            } else if (gSpeederGoalFacing > 0.866f) {
                turn = 0.0f;
            } else if (gSpeederTurnSide < 0) {
                turn = -70.0f;
            } else {
                turn = 70.0f;
            }
            gCableTextTime = 0.0f;
            break;
        case SPEEDER_FALL:
            break;
        }

        /* The bank makes the speeder turn, and hits throw it to the side. A falling one spins and steers badly. */
        if (speeder->state != SPEEDER_FALL) {
            turn += speeder->turnPush;
            if (speeder->turnPush > 0.0f) {
                speeder->turnPush -= turnFade;
                if (speeder->turnPush < 0.0f) {
                    speeder->turnPush = 0;
                }
            } else {
                speeder->turnPush += turnFade;
                if (speeder->turnPush > 0.0f) {
                    speeder->turnPush = 0;
                }
            }
            turn -= old.angles[2];
            turn *= ease;
            speeder->pose.angles[2] = old.angles[2] + turn;
            speeder->pose.angles[0] = old.angles[0] - speeder->pose.angles[2] / 5.0f;
        } else {
            speeder->pose.angles[2] += 10.0f + turn;
            if (speeder->pose.angles[2] >= 180.0f) {
                speeder->pose.angles[2] -= 360.0f;
            }
            if (HELD(right) || STICK_X > 0.2) {
                speeder->pose.angles[0] += 4.0f;
            }
            if (HELD(left) || STICK_X < -0.2) {
                speeder->pose.angles[0] -= 4.0f;
            }
        }

        /* The stick raises and lowers the nose, and hits push it up or down. */
        climb = 0;
        switch (speeder->state) {
        case SPEEDER_FLY:
        case SPEEDER_TOO_FAR:
            if (gSpeederIntroTime <= 0.0f && gSpeederFlybyTime <= 0.0f) {
                if (ABS_DOUBLE(STICK_Y) > 0.2) {
                    climb = -(STICK_Y * 1.4) * 25.0;
                }
                if (HELD(back) && gPlayerSteersWalker == 0) {
                    climb = 25.0f;
                }
                if (HELD(forward) && gPlayerSteersWalker == 0) {
                    climb = -25.0f;
                }
                if (CONTROLS.invertedFlight) {
                    climb = -climb;
                }
                climb = climb - 1.0;
            }
            break;
        case SPEEDER_FALL:
            break;
        }
        climb += speeder->risePush;
        if (speeder->risePush > 0.0f) {
            speeder->risePush -= riseFade;
            if (speeder->risePush < 0.0f) {
                speeder->risePush = 0;
            }
        } else {
            if (speeder->state != SPEEDER_FALL) {
                speeder->risePush += riseFade;
            }
            if (speeder->risePush > 0.0f) {
                speeder->risePush = 0;
            }
        }
        if (speeder->pose.angles[1] < -10.0f || speeder->pose.angles[1] > 10.0f) {
            climb -= old.angles[1];
        }
        climb *= ease;
        speeder->pose.angles[1] = old.angles[1] + climb;
        switch (speeder->state) {
        case SPEEDER_FLY:
        case SPEEDER_TOO_FAR:
        case SPEEDER_OUTRO:
            /* Limit dives near the ground and climbs at high altitude. Diving too low costs health. */
            if (speeder->height < low) {
                if (speeder->height < lowest && speeder->pose.angles[1] < -5.0f) {
                    if (gSpeederOutroTime <= 0.0f && gSpeederIntroTime <= 0.0f) {
                        speeder->health -= DIFFICULTY * 5;
                    }
                    if (speeder->health < 0.0f) {
                        speederSetState(speeder, SPEEDER_FALL);
                    } else {
                        soundPlayAt(SOUND_CRASH, 6, RANDOM_PITCH(0.5, 1.5), 32000, speeder->matrix[3], 0);
                    }
                }
                if (speeder->height < lowest) {
                    limit = 80.0f;
                } else {
                    limit = 1.0f - speeder->height / low;
                    limit = limit * limit;
                    limit = 120.0f * limit + -40.0f;
                }
                if (speeder->pose.angles[1] < limit) {
                    speeder->pose.angles[1] = limit;
                }
            }
            if (speeder->height > high) {
                if (speeder->height > highest) {
                    limit = -80.0f;
                } else {
                    limit = (speeder->height - high) / 75.0f;
                    limit = limit * limit;
                    limit = 40.0f - 120.0f * limit;
                }
                if (speeder->pose.angles[1] > limit) {
                    speeder->pose.angles[1] = limit;
                }
            }
            for (i = 0; i < 3; i++) {
                change[i] = speeder->pose.angles[i] - old.angles[i];
                if (change[i] > 180.0f) {
                    change[i] -= 360.0f;
                }
                if (change[i] < -180.0f) {
                    change[i] += 360.0f;
                }
                if (i == 2) {
                    change[i] *= 5.0f;
                } else {
                    change[i] *= 5.0f;
                }
                speeder->pose.angles[i] = old.angles[i] + change[i] * gFrameSeconds;
            }
            for (i = 0; i < 3; i++) {
                if (speeder->pose.angles[i] < 0.1 && speeder->pose.angles[i] > -0.1) {
                    speeder->pose.angles[i] = 0.0f;
                }
            }
            break;
        case SPEEDER_BREAK:
            speeder->speed = 0;
            break;
        case SPEEDER_FALL:
            if (speeder->height < 5) {
                speeder->matrix[3][2] = 1.0f;
                speederSetState(speeder, SPEEDER_BREAK);
            }
            break;
        default:
            break;
        }
    }
    mat4FromPose(speeder->matrix, &speeder->pose);

    /* Actor collision check and roll-adjusted hit cylinder. */
    if ((speeder->state == SPEEDER_FLY || speeder->state == SPEEDER_UNK3 || speeder->state == SPEEDER_FALL
        || speeder->state == SPEEDER_TOO_FAR) && (speeder->isPlayer || speeder->state == SPEEDER_FALL)
        && gSpeederIntroTime <= 0.0f && gSpeederOutroTime <= 0.0f) {
        float damage = 0.0f;
        ImpactMessage message;
        float depth;
        Vec3 push;
        Vec3 axis;
        Actor *hit;

        /* Head-on collisions do more damage. A collision during a fall runs out the crash timer. */
        depth = actorOverlap((Actor *)speeder, push, &hit, 0);
        if (depth > 0.f) {      /* guess: the spelling */
            tilt = vec3Dot(speeder->matrix[1], push);
            if (tilt < 0.0f) {
                tilt = -tilt;
            }
            if (speeder->state == SPEEDER_FALL) {
                speeder->time = speeder->duration + 1.0;
            } else {
                switch (hit->kind) {
                case KIND_SPEEDER:
                    damage = 20.0f * tilt;
                    break;
                case KIND_ATAT:
                    damage = 300.0f * tilt;
                    break;
                case KIND_SHIELD:
                    damage = 300.0f * tilt;
                    break;
                case KIND_ATST:
                    damage = 150.0f * tilt;
                    break;
                case KIND_PROBE:
                    damage = 50.0f * tilt;
                    break;
                case KIND_GUN:
                    damage = 100.0f * tilt;
                    break;
                }
                speeder->health -= damage;
                particleAdd(speeder->pose.position, push, PARTICLE_KIND_PUFF, 1.0f);
                if (speeder->isPlayer) {
                    soundPlay(SOUND_EXPLOSION, 6, RANDOM_PITCH(0.5, 1.5), 32000, 0);
                } else {
                    soundPlayAt(SOUND_EXPLOSION, 6, RANDOM_PITCH(0.5, 1.5), 32000, speeder->matrix[3], 0);
                }
                if (speeder->health < 0.0f) {
                    speederSetState(speeder, SPEEDER_BREAK);
                } else {
                    vec3Cross(axis, speeder->matrix[1], push);
                    speeder->pose.angles[0] += 45.0 * axis[2];
                    speeder->pose.angles[2] += 45.0 * axis[2];
                }
            }
            message.plow.kind = MESSAGE_RAM;
            message.plow.senderKind = KIND_SPEEDER;
            message.plow.sender = (Actor *)speeder;
            message.plow.strength = tilt;
            actorSend(hit, &message);
        }
    }

    /* On its side the speeder is narrow and tall, so the cylinder that can be hit changes with the bank. */
    if (!IS_DEAD(speeder)) {
        tilt = speeder->pose.angles[2];
        if (tilt < 0.0f) {
            tilt = -tilt;
        }
        if (tilt < 0.1 && tilt > -0.1) {
            speeder->radius = 6.0f;
            speeder->bottom = -1.5f;
            speeder->top = 1.5f;
        } else {
            lean = tilt / 20.0f;
            speeder->radius = 6.0f - lean / 2;
            if (speeder->radius < 1.0f) {
                speeder->radius = 1.0f;
            }
            speeder->bottom = -1.5f - lean;
            if (speeder->bottom < -5.5f) {
                speeder->bottom = -5.5f;
            }
            speeder->top = lean + 1.5;
            if (speeder->top > 5.5) {
                speeder->top = 5.5f;
            }
        }
    }
    if (speeder->state != SPEEDER_BREAK && speeder->state != SPEEDER_GONE && speeder->state != SPEEDER_FALL) {
        if (speeder->scroll) {
            textureScroll(speeder->scroll, 0, 0.0f, -speeder->speed * 0.002 * 0.25);
        }

        /* The shadow follows the slope of the ground. */
        if (speeder->flatNode) {
            wide = normal[0] / normal[2];
            wide = sqrtf(wide * wide + 1.0f);
            deep = 1.0f / slope[1];
            COPY_MATRIX(m, speeder->matrix);
            m[3][0] = .0f;      /* guess: a zero spelled unlike the others, IDO keeps them apart */
            m[3][1] = .0f;
            m[3][2] = .0f;
            for (i = 0; i < 3; i++) {
                m[i][0] *= wide;
                m[i][1] *= deep;
            }
            SET_NODE(speeder->flatNode, m)
        }
        if (speeder->shadow) {
            vec3Cross(side, slope, normal);
            COPY3(m[0], side);
            COPY3(m[1], slope);
            COPY3(m[2], normal);
            m[0][3] = 0;
            m[1][3] = 0;
            m[2][3] = 0;
            m[3][3] = 1.0f;
            m[3][0] = ground[0];
            m[3][1] = ground[1];
            m[3][2] = ground[2] + 0.5f;
            SET_NODE(speeder->shadow, m)
        }
    }
    /* Flap deflection, player firing, tow cable update, and low-health damage smoke. */
    tilt = speeder->pose.angles[2];
    for (i = 0; i < SPEEDER_FLAP_COUNT; i++) {
        if (speeder->flaps[i]) {
            switch (i) {
            case SPEEDER_FLAP_RIGHT_BANK:
                angle = 2.0 * tilt - 25.0;
                LIMIT(angle, 0.0f, 50.0f)
                break;
            case SPEEDER_FLAP_LEFT_BANK:
                angle = -tilt * 2.0 - 25.0;
                LIMIT(angle, 0.0f, 50.0f)
                break;
            case SPEEDER_FLAP_RIGHT_BRAKE:
                if (speeder->id == 0 && (HELD(speeder.rightBrake) || HELD(speeder.brakes))) {
                    angle = 70;
                } else {
                    angle = 0.0f;
                }
                if (HELD(speeder.thrust)) {
                    angle -= 40;
                }
                if (gSpeederOutroTime > 0.0f || gSpeederFlybyTime > 0.0f) {
                    angle = 0.0f;
                }
                break;
            case SPEEDER_FLAP_LEFT_BRAKE:
                if (speeder->id == 0 && (HELD(speeder.leftBrake) || HELD(speeder.brakes))) {
                    angle = 70;
                } else {
                    angle = 0.0f;
                }
                if (HELD(speeder.thrust)) {
                    angle -= 40;
                }
                if (gSpeederOutroTime > 0.0f || gSpeederFlybyTime > 0.0f) {
                    angle = 0.0f;
                }
                break;
            }
            speeder->flapAngles[i] = (speeder->flapAngles[i] + angle) / 2;
        }
    }
    if (speeder->isPlayer) {
        if ((speeder->state == SPEEDER_FLY || speeder->state == SPEEDER_TOO_FAR) && HELD(speeder.fire)
            && speeder->fireTime <= 0 && gSpeederOutroTime <= 0.0f && gSpeederFlybyTime <= 0.0f) {
            speederFire(speeder);
        }
        cableUpdate(speeder);
    }

    /* Smoke grows more frequent below three quarters of the player's starting health. */
    if (gFrameRate >= 15 && speeder->health > 0.0f && speeder->health < MAX_HEALTH * 0.75) {
        ratio = speeder->health / MAX_HEALTH;
        chance = RANDOM();
        if (ratio < chance && speeder->state != SPEEDER_BREAK) {
            alpha = 0.75f - ratio;
            if (ratio > 0.75f) {
                alpha = 0.0f;
            }
            mat4Identity(smoke);
            smoke[3][0] = RANDOM() * 5 - 2.5f;
            smoke[3][1] = RANDOM_RANGE(5, 10) - 15.0f;
            smoke[3][2] = RANDOM() * 8.0f - 4.0f;
            mat4PostMultiply(smoke, speeder->matrix);
            if (speeder->health < MAX_HEALTH * 0.25 && RANDOM() > 0.7 && speeder->state != SPEEDER_FALL) {
                particleAddType(PARTICLE_TYPE_SMOKE, smoke[3], gSpeederZeroVelocity, gSpeederZeroVelocity, SHOT_SILENT,
                                0, speeder);
            } else {
                grey = ratio * 10.0f;
                particleAddFading(smoke[3], smoke[1], PARTICLE_KIND_PUFF, RANDOM_RANGE(2.0f, 3.0f),
                                  RANDOM_RANGE(2.0, 3.0), grey, grey,
                                  grey, 255.0f * alpha);
            }
        }
    }
    mat4ToPose(speeder->matrix, &speeder->pose);
    if (speeder->isPlayer) {
        speederUpdateCamera(speeder);
    }
}

/* Updates the speeder's model, shadow, LOD, and flap nodes for rendering. */
void speederDraw(Speeder *speeder)
{
    int isHidden = 0;
    int i;
    short angle;
    Mat4 m;

    if (speeder->state == SPEEDER_OFF || speeder->state == SPEEDER_BREAK) {
        if (speeder->node) {
            HIDE_NODE(speeder->node);
        }
        if (speeder->shadow) {
            HIDE_NODE(speeder->shadow);
        }
        return;
    }
    if (speeder->isPlayer) {
        if (gCameraIndex == CAMERA_EYES) {
            HIDE_NODE(speeder->node);
        } else {
            SHOW_NODE(speeder->node);
        }
    }
    if (speeder->node == 0) {
        return;
    }
    nodeSetMatrix(speeder->node, speeder->matrix);
    if (speeder->id != 0) {
        isHidden = nodeCullSphere(speeder->matrix[3], speeder->radius, speeder->node);
        if (IS_HIDDEN_STATE(speeder->state)) {
            isHidden = 1;
            HIDE_NODE(speeder->node);
            HIDE_NODE(speeder->shadow);
        }
    } else {
        if (IS_HIDDEN_STATE(speeder->state)) {
            isHidden = 1;
            HIDE_NODE(speeder->node);
            HIDE_NODE(speeder->shadow);
        }
    }
    if (isHidden) {
        HIDE_NODE(speeder->shadow);
    } else {
        SHOW_NODE(speeder->shadow);
    }
    if (!isHidden) {
        nodeShowDetail(speeder->matrix[3], speeder->node, gSpeederDetailDistances, DETAIL_CHILDREN);
        for (i = 0; i < SPEEDER_FLAP_COUNT; i++) {
            if (speeder->flaps[i]) {
                angle = speeder->flapAngles[i];
                if (angle == 0) {
                    mat4Identity(m);
                } else {
                    mat4FromAngles(m, 0.0f, angle, 0.0f);
                }
                mat4PostMultiply(m, speeder->flapPlaces[i]);
                nodeSetMatrix(speeder->flaps[i], m);
            }
        }
    }
    if (!IS_SOLID(speeder)) {
        HIDE_NODE(speeder->shadow);
        HIDE_NODE(speeder->node);
    }
}

/* Handles radar pings, laser hits, wingman spawning, level end, friendly-fire notices, and hit replies. */
void speederReceive(Speeder *speeder, void *message, void *sameMessage)
{
    Vec3 position;
    Vec3 away;
    float side;
    Actor *sender;
    int reply[2];

    switch (*(int *)message) {
    case MESSAGE_RADAR:
        if (speeder->id == 0) {
            if (gSpeederRadarCount < PINGS) {
                gSpeederRadarEntries[gSpeederRadarCount] = ((PingMessage *)message)->entry;
                gSpeederRadarCount++;
            }
        }
        break;
    case MESSAGE_SHOT:
        /* Enemy fire and speeder shots knock the speeder off course. Outside demos they also cost health. */
        if (gSpeederOutroTime > 0.0f) {
            break;
        }
        if (gSpeederIntroTime > 0.0f) {
            break;
        }
        sender = ((ShotMessage *)message)->sender;
        if (((((ShotMessage *)message)->flags & SHOT_BY_ENEMY) && speeder->health > 0.0f)
            || sender->kind == KIND_SPEEDER) {
            if (sender->kind == KIND_SPEEDER && speeder->isPlayer == 0 && actorGet(KIND_SPEEDER, 0) == sender) {
                reply[0] = MESSAGE_FRIEND;
                actorSend(sender, reply);
            }
            if (!(gDemoTime > 0.0)) {
                speeder->health -= ((ShotMessage *)sameMessage)->strength;
            }
            if (speeder->health < 0.0f) {
                speeder->health = 0.0f;
            }
            vec3Copy(position, ((ShotMessage *)message)->position);
            SUBTRACT3(away, speeder->matrix[3], position);
            side = speeder->matrix[1][0] * away[1] - speeder->matrix[1][1] * away[0];
            if (side > 0.0f) {
                speeder->turnPush += 80.0f + DIFFICULTY * 5;
            } else {
                speeder->turnPush -= 80.0f + DIFFICULTY * 5;
            }
            if (speeder->turnPush > 140.0f) {
                speeder->turnPush = 140.0f;
            }
            if (speeder->turnPush < -140.0f) {
                speeder->turnPush = -140.0f;
            }
            if (away[2] < 0.0f) {
                speeder->risePush += 20.0f + DIFFICULTY * 2;
            } else {
                speeder->risePush -= 20.0f + DIFFICULTY * 2;
            }
            if (speeder->risePush > 50.0f) {
                speeder->risePush = 50.0f;
            }
            if (speeder->risePush < -50.0f) {
                speeder->risePush = -50.0f;
            }
            if (!IS_DEAD(speeder)) {
                if (actorGet(KIND_SPEEDER, 0) == sender) {
                    soundPlay(SOUND_HIT, 6, RANDOM_PITCH(0.75, 1.25), 24000, 0);
                } else {
                    soundPlayAt(SOUND_HIT, 6, RANDOM_RANGE(0.5, 1.5) / 2.0, 32000, position, 0);
                }
            }
        }
        break;
    case MESSAGE_APPEAR:
        /* Give each wingman a path, an optional AT-AT to follow and three times the player's health. */
        if (speeder->isPlayer == 0) {
            speeder->follower.speed = 0.7f;
            speeder->follower.t = 0;
            speeder->follower.length = -1.0f;
            speeder->follower.atEnd = 0;
            speeder->follower.atStart = 0;
            speeder->follower.points[0] = ((AppearMessage *)message)->start.firstPoint;
            speeder->follower.points[1] = ((AppearMessage *)message)->start.firstPoint + 1;
            speeder->follower.points[2] = ((AppearMessage *)message)->start.firstPoint + 2;
            speeder->follower.points[3] = ((AppearMessage *)message)->start.firstPoint + 3;
            if (((AppearMessage *)message)->goal >= 0) {
                speeder->goalActor = actorFind(KIND_ATAT, ((AppearMessage *)message)->goal);
            } else {
                speeder->goalActor = 0;
            }
        }
        speeder->duration = 0;
        speeder->fireTime = 0.0f;
        speeder->time = 0.0f;
        if (speeder->isPlayer) {
            speeder->health = BY_DIFFICULTY(100.0f, 110, 100);
        } else {
            speeder->health = BY_DIFFICULTY(100, 110, 100) * 3;
        }
        SHOW_NODE(speeder->node);
        SHOW_NODE(speeder->shadow);
        speederSetState(speeder, SPEEDER_FLY);
        if (speeder != 0) {
            speeder->flags &= ~ACTOR_IGNORED;
        }
        gSpeederOutroTime = 0.0f;
        break;
    case MESSAGE_LEVEL_END:
        gGameState = GAME_WON;
        fadeStart(2.0f);
        break;
    case MESSAGE_FRIEND:
        if (gSpeederIntroTime <= 0.0f && gSpeederFriendTextTime <= 0.0f) {
            gSpeederFriendTextTime = 2.0f;
            gSpeederFriendText = gSpeederFriendTexts[gSpeederFriendTextIndex];
            gSpeederFriendTextIndex++;
            if (gSpeederFriendTextIndex >= 3) {
                gSpeederFriendTextIndex = 0;
            }
        }
        break;
    case MESSAGE_HURT:
        if (speeder->isPlayer) {
            gSpeederHitTarget = ((ActorMessage *)message)->actor;
        }
        break;
    }
}
