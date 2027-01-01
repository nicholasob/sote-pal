#include "bike.h"

/*
 * The values of the race and its checkpoints.
 *
 * guess: gBikeRespawnFade..gBikeCheckpoint originally shared a file with bike.c and bike_gang.c. They form a
 * separate data unit because 60 unreferenced bytes of unmapped data at 0x800DE004..0x800DE03F separate
 * gBikeCheckpoint from gBikeTrackPlaces, and 8 zero bytes at 0x800DDEA0 precede gBikeRespawnFade.
 */

float gBikeRespawnFade = 0.0f;      /* seconds left of the black screen fade-in after respawning */
float gBikeCrashFlash = 0.0f;       /* seconds left of the orange screen flash after a wall crash */
int gBikeHintState = 0;             /* HINT_* state for Leebo's race messages and post-loss delay */
float gBikeHintTime = 0.0f;         /* seconds until the next gBikeHintState transition */
short gBikeAccelerateDelay = 0;     /* frames of acceleration lockout after a front wall hit */
short gBikeBrakeDelay = 0;          /* frames of brake lockout after a rear wall hit */
float gBikeImpactTime = 0.0f;       /* seconds to hold the rider impact pose after hitting a wall head-on */
float gBikeKick = 0.0f;             /* sideways kick impulse (-1 to 1) from Left/Right Kick buttons */
float gBikeImpactBank = 0.0f;       /* decaying roll impulse (-1 to 1) applied when bumping a gang bike */
float gBikeStallTime = 0.0f;        /* seconds wedged on a wall; raises engine pitch and crashes at 30 s */
int gBikeKickLocked = 0;            /* nonzero once sideways kick hits +/-1 until both kick buttons release */
int gGangArrived = 0;               /* nonzero once a gang bike reaches the end before being stopped */
float gBikeClipStartTime = 3.5f;    /* start timestamp (1.0..4.0) inside the 'Bike' rider clip for blending */
float gBikeClipTargetTime = 4.0f;   /* target timestamp (1.0..4.0) inside the 'Bike' rider clip */
float gBikeClipBlend = 0.0f;        /* blend factor (0 to 0.95) from gBikeClipStartTime to gBikeClipTargetTime */
float gGangSwayPhases[2] = { 0.0f, 0.0f }; /* wobble and sway oscillation phases in turns for a gang bike */
float gGangYawOffset = 0.0f;    /* smoothed yaw in degrees of a swaying gang bike. All bikes share the last value */
float gGangLastYawOffset = 0.0f;
float gGangSideOffset = 0.0f;   /* smoothed offset to the side. All bikes share the last value */
float gGangLastSideOffset = 0.0f;
float gGangBankOffset = 0.0f;   /* smoothed bank in degrees. All bikes share the last value */
float gGangLastBankOffset = 0.0f;
float gGangBumpTime = 0.0f;     /* accumulated bump time against a gang bike; exceeding the limit forces a spinout */
float gBikeAirTime = 0.0f;      /* seconds the player bike has been off the ground and clear of walls */
float gGangSpinoutTime = 0.0f;  /* seconds a gang bike has been spinning out before crashing */

/* Nine track checkpoint poses, ended by a sentinel with position[2] < -100.0f. */
Pose gBikeCheckpoints[10] = {
    { { -827.0f, -438.0f, 2.0f }, { 180.0f, 0.0f, 0.0f } },
    { { -405.0f, 140.0f, 2.0f }, { 180.0f, 0.0f, 0.0f } },
    { { -43.0f, 72.0f, 2.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 463.0f, -202.0f, 2.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 850.0f, 95.0f, 2.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 1497.0f, -200.0f, 2.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 1298.0f, 197.0f, 2.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 1690.0f, 720.0f, 14.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 1698.0f, -44.0f, 4.0f }, { 180.0f, 0.0f, 0.0f } },
    { { -1000.0f, -1000.0f, -1000.0f }, { 0.0f, 0.0f, 0.0f } },
};

short gBikeCheckpoint = 0;      /* current index into gBikeCheckpoints */
