#include "actor_kinds.h"
#include "aim_work.h"
#include "angles.h"
#include "boss.h"
#include "boss_routines.h"
#include "camera.h"
#include "debug_display.h"
#include "human_camera.h"
#include "level.h"
#include "message_kinds.h"
#include "missile.h"
#include "mover.h"
#include "numbers.h"
#include "particle_spawn.h"
#include "render.h"
#include "scene.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "transform.h"

/*
 * The six bosses: an AT-ST, IG-88, Boba Fett and his ship Slave One, the loader droid and the gladiator droid.
 * First what they share, then how each decides and moves, then what happens in a frame.
 *
 * guess: the navigation and boss update routines shared an object. See docs/facts.md.
 */

#define GLAD_WAYPOINT_COUNT 52
#define BOBA_PLACE_COUNT 14

/* The two muzzles of the gun of 'slav', from the middle of the gun */
Mat4 gSlaveOneLeftGun = {
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { -2.0f, 5.0f, 0.0f, 1.0f },
};
Mat4 gSlaveOneRightGun = {
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 2.0f, 5.0f, 0.0f, 1.0f },
};
/* times between its shots */
float gSlaveOneShotTimes[] = { 0.4f, 0.2f, 0.6f, 0.5f, 0.8f, 0.2f, 0.4f, 0.64f, 0.3f };
/* where the shots of 'ATST' start, from its head: two in front, one from each side */
Mat4 gAtstBossMuzzles[4] = {
    {
        { 1.0f, 0.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, 0.0f, 0.0f },
        { 0.0f, 0.0f, 1.0f, 0.0f },
        { -0.4f, 7.0f, -1.0f, 1.0f },
    },
    {
        { 1.0f, 0.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, 0.0f, 0.0f },
        { 0.0f, 0.0f, 1.0f, 0.0f },
        { 0.4f, 7.0f, -1.0f, 1.0f },
    },
    {
        { 1.0f, 0.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, 0.0f, 0.0f },
        { 0.0f, 0.0f, 1.0f, 0.0f },
        { -3.5f, 1.0f, 0.5f, 1.0f },
    },
    {
        { 1.0f, 0.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, 0.0f, 0.0f },
        { 0.0f, 0.0f, 1.0f, 0.0f },
        { 3.5f, 1.0f, 0.5f, 1.0f },
    },
};
/* times between the shots of 'ATST' for each difficulty */
float gAtstBossShotTimes[3][22] = {
    {
        0.2f, 0.2f, 0.2f, 0.2f, 2.0f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f,
        0.2f, 0.2f, 2.0f, 0.2f, 0.2f, 0.2f, 0.2f, 2.0f, 0.2f, 0.2f, 1.0f,
    },
    {
        0.2f, 0.2f, 0.2f, 0.2f, 1.5f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f,
        0.2f, 0.2f, 2.0f, 0.2f, 0.2f, 0.2f, 0.2f, 1.5f, 0.2f, 0.2f, 1.0f,
    },
    {
        0.2f, 0.2f, 0.2f, 0.2f, 1.5f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f,
        0.2f, 0.2f, 1.5f, 0.2f, 0.2f, 0.2f, 0.2f, 1.5f, 0.2f, 0.2f, 1.0f,
    },
};
/* id, clip, start, blend, rate, minimum time, length, next, priority */
Action gAtstBossActions[] = {      /* 'ATST' */
    { ATST_BOSS_ACTION_WALK, 'AWLK', 0.0f, 0.5f, 12.0f, 0.0f, 0.8f, ATST_BOSS_ACTION_WALK, 0 },
    { ATST_BOSS_ACTION_DIE, 'ADIE', 0.0f, 0.5f, 10.0f, 0.0f, 2.0f, ACTION_NONE, 1 },
    { ATST_BOSS_ACTION_IDLE, 'AFGT', 0.0f, 0.5f, 10.0f, 0.0f, 2.0f, ACTION_NONE, 0 },
    { ACTION_NONE }
};
/* Four rays around the middle of each arm of 'load' */
Vec3 gLoaderDroidArmShotOffsets[2][4] = {
    { { 0.5f, 0.0f, 0.0f }, { -0.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.5f }, { 0.0f, 0.0f, -0.5f } },
    { { 0.5f, 0.0f, 0.0f }, { -0.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.5f }, { 0.0f, 0.0f, -0.5f } },
};
/* guess: nine times between the shots of 'load'. Only the first is read, see D_800DF708. */
float D_800DE6BC[] = { 1.6f, 0.8f, 2.4f, 4.0f, 1.6f, 0.8f, 1.6f, 3.2f, 1.2f };

/* The lookup at 8003F260 advances through 19 words. The last is also
 * the descent fraction addressed directly at 800516C0. guess: 18 arm
 * choices followed by a separate variable. Both views use the same word.
 * Form the address in the PAL 32-bit address space, since entry 18 lies
 * outside the preceding array. See docs/facts.md. */
#define LOAD_ARM_SEQUENCE_LENGTH 19
typedef union LoadArmWord {
    int arm;
    float descent;
} LoadArmWord;

LoadArmWord gLoaderDroidArmOrder[LOAD_ARM_SEQUENCE_LENGTH - 1] = {
    { 0 }, { 1 }, { 0 }, { 0 }, { 1 }, { 0 }, { 1 }, { 1 }, { 0 },
    { 1 }, { 0 }, { 1 }, { 1 }, { 0 }, { 0 }, { 1 }, { 0 }, { 1 },
};
LoadArmWord gGladiatorDescent = { 0 };
#define LOAD_ARM_WORD(i) ((LoadArmWord *)((unsigned int)gLoaderDroidArmOrder + (i) * sizeof(LoadArmWord)))

float gGladiatorHoldFireTime = 0.0f;    /* seconds for which 'glad' moves on and does not begin to fire */
Action gGladiatorActions[] = {     /* 'glad' */
    { GLADIATOR_ACTION_WAKE, 'GWAK', 0.0f, 0.01f, 5.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { GLADIATOR_ACTION_WALK, 'GWLK', 0.0f, 0.01f, 10.0f, 0.0f, 1.0f, GLADIATOR_ACTION_WALK, 0 },
    { GLADIATOR_ACTION_RAISE, 'GDUP', 0.0f, 0.01f, 10.0f, 0.0f, 0.1f, ACTION_NONE, 0 },
    { GLADIATOR_ACTION_LOWER, 'GDWN', 0.0f, 0.01f, 10.0f, 0.0f, 0.5f, ACTION_NONE, 0 },
    { GLADIATOR_ACTION_DIE, 'GDIE', 0.0f, 0.5f, 15.0f, 2.0f, 2.0f, ACTION_NONE, 0 },
    { GLADIATOR_ACTION_RISE, 'GRSE', 0.0f, 0.1f, 7.0f, 4.0f, 4.0f, GLADIATOR_ACTION_RAISE_2, 0 },
    { GLADIATOR_ACTION_RAISE_2, 'GDUP', 0.0f, 1.0f, 10.0f, 0.0f, 0.1f, ACTION_NONE, 0 },
    { ACTION_NONE }
};
Vec3 gGladiatorRoomCenter = { 31.0f, -34.0f, 123.0f };  /* the center of the room of 'glad' */
/* times between the shots of 'glad': beam, missiles and pulses */
float gGladiatorShotTimes[] = { 0.2f, 0.2f, 0.3f, 0.1f, 0.4f, 0.2f, 0.75f, 0.34f, 0.1f };
/* times after which the flame changes to the other side */
float gGladiatorFlameTimes[] = { 0.4f, 0.2f, 0.3f, 0.75f, 0.4f, 0.2f, 0.75f, 0.34f, 0.5f };
/* where the shots of 'glad' start */
Vec3 gGladiatorRightMuzzle = { 4.0f, 4.0f, 12.0f };
Vec3 gGladiatorLeftMuzzle = { -7.0f, 4.0f, 12.0f };
Vec3 gGladiatorBeamMuzzle = { 0.0f, 1.0f, 20.0f };
/* The waypoints of 'glad' and for each the numbers of the waypoints that it leads to, see waypointBuild. */
Vec3 gGladiatorWaypointPlaces[GLAD_WAYPOINT_COUNT] = {
    { 59.0f, 23.0f, 106.0f },
    { -34.0f, -34.0f, 106.0f },
    { -28.0f, -7.0f, 106.0f },
    { -11.0f, 12.0f, 106.0f },
    { 19.0f, -15.0f, 106.0f },
    { 22.0f, 30.0f, 106.0f },
    { -5.0f, -41.0f, 106.0f },
    { -11.0f, -21.0f, 106.0f },
    { -28.0f, -65.0f, 106.0f },
    { -8.0f, -85.0f, 106.0f },
    { -7.0f, -67.0f, 106.0f },
    { 20.0f, -86.0f, 106.0f },
    { 20.0f, -60.0f, 106.0f },
    { 9.0f, -51.0f, 106.0f },
    { 28.0f, -52.0f, 106.0f },
    { 41.0f, -62.0f, 106.0f },
    { 51.0f, -57.0f, 106.0f },
    { 59.0f, -35.0f, 106.0f },
    { 74.0f, -34.0f, 106.0f },
    { 89.0f, -35.0f, 106.0f },
    { 89.0f, -67.0f, 106.0f },
    { 77.0f, 10.0f, 106.0f },
    { 58.0f, -86.0f, 106.0f },
    { 70.0f, -80.0f, 106.0f },
    { 58.0f, -70.0f, 106.0f },
    { 56.0f, -99.0f, 106.0f },
    { 38.0f, -76.0f, 106.0f },
    { 73.0f, -49.0f, 106.0f },
    { 73.0f, -24.0f, 106.0f },
    { 48.0f, -23.0f, 106.0f },
    { 57.0f, -4.0f, 106.0f },
    { 44.0f, 6.0f, 106.0f },
    { 32.0f, 17.0f, 106.0f },
    { 69.0f, -2.0f, 106.0f },
    { 100.0f, -25.0f, 106.0f },
    { 93.0f, -7.0f, 106.0f },
    { -31.5f, -49.5f, 106.0f },
    { 36.5f, -99.0f, 106.0f },
    { 14.0f, -40.5f, 106.0f },
    { 38.5f, -16.5f, 106.0f },
    { 45.5f, -10.0f, 106.0f },
    { 22.5f, 10.0f, 106.0f },
    { 45.0f, 30.5f, 106.0f },
    { -10.0f, -11.0f, 106.0f },
    { 8.0f, -71.5f, 106.0f },
    { -4.0f, -57.0f, 106.0f },
    { 69.5f, 12.5f, 106.0f },
    { 43.0f, -48.0f, 106.0f },
    { -6.5f, -92.5f, 106.0f },
    { 11.0f, -99.5f, 106.0f },
    { 99.0f, -48.0f, 106.0f },
    { -21.0f, -34.0f, 106.0f },
};
int gGladiatorWaypointLinks[GLAD_WAYPOINT_COUNT][LINK_COUNT] = {
    { 31, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 2, 36, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 1, 3, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 2, 4, 5, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 3, 6, 31, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 3, 42, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 4, 7, 8, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 6, 43, 51, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 6, 9, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 8, 10, 11, 48, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 9, 44, 45, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 9, 12, 22, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 11, 13, 14, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 12, 38, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 12, 15, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 14, 16, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 15, 17, 47, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 16, 18, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 17, 19, 28, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 18, 20, 34, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 19, 50, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 35, 46, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 11, 23, 25, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 22, 24, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 23, 26, 27, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 22, 37, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 24, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 24, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 18, 29, 33, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 28, 39, 40, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 31, 33, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 0, 4, 30, 32, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 31, 41, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 28, 30, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 19, 35, 50, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 21, 34, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 1, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 25, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 13, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 29, 40, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 39, 29, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 32, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 5, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 7, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 10, 45, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 10, 44, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 21, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 16, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 9, 49, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 48, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 20, 34, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
    { 7, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK, NO_LINK },
};
Action gBobaFettActions[] = {      /* 'boba' */
    { BOBA_ACTION_STAND, 'BSTD', 0.0f, 0.2f, 15.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { BOBA_ACTION_LIFT_OFF, 'BOFF', 0.0f, 0.01f, 15.0f, 0.0f, 0.5f, BOBA_ACTION_RISE, 0 },
    { BOBA_ACTION_RISE, 'BRSE', 0.0f, 0.01f, 15.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { BOBA_ACTION_FALL, 'BFAL', 0.0f, 0.01f, 15.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { BOBA_ACTION_HOVER, 'BHVR', 0.0f, 1.0f, 15.0f, 0.0f, 1.0f, BOBA_ACTION_HOVER, 0 },
    { BOBA_ACTION_LAND, 'BLND', 0.0f, 0.01f, 15.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { BOBA_ACTION_SHOOT, 'BSHT', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { BOBA_ACTION_MISSILE, 'BMIS', 0.0f, 0.01f, 15.0f, 1.0f, 1.0f, ACTION_NONE, 0 },
    { BOBA_ACTION_FLAME, 'BFLM', 0.0f, 0.01f, 30.0f, 0.0f, 0.5f, ACTION_NONE, 0 },
    { BOBA_ACTION_HIT, 'BHIT', 0.0f, 0.2f, 15.0f, 1.0f, 1.0f, ACTION_NONE, 1 },
    { BOBA_ACTION_HIT_IN_AIR, 'BHT2', 0.0f, 0.2f, 15.0f, 1.0f, 1.0f, ACTION_NONE, 1 },
    { BOBA_ACTION_CRASH, 'BCSH', 0.0f, 0.01f, 20.0f, 1.0f, 1.0f, BOBA_ACTION_CRASH, 2 },
    { BOBA_ACTION_LAND_FROM_HOVER, 'BLND', 0.1f, 0.01f, 15.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { BOBA_ACTION_LAND_SLOWLY, 'BLND', 0.0f, 0.01f, 3.0f, 0.0f, 0.2f, ACTION_NONE, 0 },
    { ACTION_NONE }
};
/* times between the shots of 'boba' */
float gBobaFettShotTimes[] = { 0.15f, 0.2f, 0.3f, 0.35f, 0.2f, 0.1f, 0.3f, 0.12f, 0.25f };
/* where the shots of 'boba' start */
Vec3 gBobaFettGroundGun = { -0.5f, 2.5f, 4.5f };    /* the blaster, less than 2.5 above the floor */
Vec3 gBobaFettAirGun = { 0.5f, 2.0f, 5.0f };    /* the blaster in the air */
Vec3 gBobaFettFlameMuzzle = { -1.5f, 0.5f, 4.5f };
Vec3 gBobaFettMissileMuzzle = { 0.0f, 3.0f, 4.0f };
Vec3 gBobaFettFirstGoal = { -190.0f, 312.0f, 596.0f }; /* 'boba' lands here first, and stands here on MESSAGE_RETREAT */
/* where the player is put, with the camera close by, while it shows 'boba' or 'slav' */
Vec3 gBobaFettCutscenePlayerPlace = { -139.0f, 269.0f, 596.0f };
Vec3 gBobaFettLandingPlaces[BOBA_PLACE_COUNT] = {   /* where 'boba' can land */
    { -127.39f, 290.78f, 620.0f },
    { -127.32f, 263.02f, 620.0f },
    { -152.81f, 226.7f, 668.0f },
    { -165.89f, 226.94f, 668.0f },
    { -223.35f, 267.49f, 652.0f },
    { -195.71f, 316.64f, 636.0f },
    { -152.81f, 315.65f, 636.0f },
    { -203.89f, 226.94f, 668.0f },
    { -222.6f, 246.98f, 652.0f },
    { -163.76f, 315.31f, 636.0f },
    { -126.33f, 242.61f, 620.0f },
    { -223.66f, 293.88f, 652.0f },
    { -178.69f, 315.46f, 636.0f },
    { -172.96f, 227.52f, 668.0f },
};
Action gIg88Actions[] = {          /* 'IG88' */
    { IG88_ACTION_WALK, 'IWLK', 0.0f, 0.01f, 45.0f, 0.0f, 1.0f, IG88_ACTION_WALK, 0 },
    { IG88_ACTION_STAND, 'ISTD', 0.0f, 0.01f, 35.0f, 0.0f, 1.0f, IG88_ACTION_STAND, 0 },
    { IG88_ACTION_SHOOT, 'ISHT', 0.0f, 0.01f, 35.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { IG88_ACTION_PULSE, 'IFLM', 0.0f, 0.01f, 35.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { IG88_ACTION_LIFT_OFF, 'IOFF', 0.0f, 0.01f, 25.0f, 0.0f, 0.5f, IG88_ACTION_RISE, 0 },
    { IG88_ACTION_RISE, 'IRSE', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { IG88_ACTION_LAND, 'ILND', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { IG88_ACTION_FALL, 'IFAL', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { IG88_ACTION_AIM, 'IAIM', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, ACTION_NONE, 0 },
    { IG88_ACTION_HIT, 'IHIT', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, ACTION_NONE, 1 },
    { IG88_ACTION_DIE, 'IDIE', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, ACTION_NONE, 2 },
    { ACTION_NONE }
};
/* where the shots of 'IG88' start */
Vec3 gIg88BlasterMuzzle = { 1.25f, 3.5f, 3.75f };
Vec3 gIg88PulseMuzzle = { -2.37f, 4.6f, 4.82f };    /* the pulse cannon */
/* times between the shots of the blaster */
float gIg88ShotTimes[] = { 0.2f, 0.2f, 0.3f, 0.1f, 0.4f, 0.2f, 0.75f, 0.34f, 0.1f };
/* scratch vector: cleared to 0 before shots, overwritten as base by areaPutOnFloor */
Vec3 gBossScratchVec = { 0.0f, 0.0f, 0.0f };
float gBossHitSoundTime = 0.0f;     /* time until the next sound of a hit, runs only while hits come */
float gLastGroundDrop = 0.0f;       /* how far pointDropToGround last lowered a place */
float gCutsceneTime = -1.0f;        /* seconds left of a camera path, boss view or race finish, negative before */
int gSlaveOneOffTargetFrames = 0;   /* frames for which the target was not straight ahead */
float gSlaveOneLastPitch = 0.0f;    /* angles and height in the last frame */
float gSlaveOneLastHeading = 0.0f;
float gSlaveOneLastHeight = 0.0f;
int gIg88RunawayWaypoint = -1;      /* where 'IG88' runs to, less than 0 while it does not */
int gLoaderDroidPushStage = -1;     /* the stage last handled by MESSAGE_PUSH */
int gLoaderDroidLiftFrames = 15;    /* frames for which the upper part of 'load' still rises or sinks */
float D_800DF708 = 0.0f;            /* guess: float, only ever set, from D_800DE6BC */
float gLoaderDroidLiftStep = 0.06f; /* height per frame, below 0 on the way down */
int D_800DF710 = 0;                 /* guess: int, only ever set to 0 */
int gLoaderDroidArmIndex = 0;       /* place in gLoaderDroidArmOrder */

Waypoint gGladiatorWaypoints[GLAD_WAYPOINT_COUNT];

/* Floor point, room geometry, jump parameters and path search workspace.
 * guess: 150 records of 12 bytes fill the range between the two search buffers. */
Vec3 gBossFloorPoint;
float gBossCenterDistance;
float gBossCenterFacing;
float gBossCenterSide;
Vec3 gBossOldPosition;
Vec3 gBossGoalDirection;
float gBossJumpRise;           /* start vertical speed of the jump */
float gBossJumpGravity;
float gBossJumpStartHeight;
float gBossJumpTime;           /* time since the start of a jump */
float gBossJumpPeak;           /* height of the highest point of the jump */
int gBossHasNewGoal;
float gBossJumpDuration;       /* duration of the jump */
Vec3 gBossJumpEnd;             /* its end */
Vec3 gBossJumpDirection;
Step gBossPathSteps[150];
Nearest gBossNearestWaypoints;

float (*gCutsceneViewTarget)[4];
Vec3 gCutsceneViewOffset;
Vec3 gCutsceneViewPosition;
Boss *gCutsceneViewBoss;    /* the boss that the camera shows: its area counts, and the player crouches meanwhile */
Vec3 gCutscenePlayerPosition;   /* where the player is meanwhile */
float gCutscenePlayerHeading;   /* and the direction */
Boss *gBobaFett;
Boss *gSlaveOne;
float gGladiatorBeamTime;       /* time left */
float gGladiatorBeamAngle;      /* heading now, up to 30 degrees beside the center */
float gGladiatorBeamSpeed;      /* degrees per second */
float gGladiatorBeamCenter;
Vec3 gGladiatorBeamStart;
float gGladiatorBeamTiltError;  /* error of the height angle */
/* Two random values and their negated fifths, set when 'slav' is about to die and never read */
float D_8018F318;
float D_8018F31C;
float D_8018F320;
float D_8018F324;

/* Turns the heading a little to the middle of the target, or back to row 1 of m, and gives m this direction. */
void bossTurnToTarget(Boss *boss, Mat4 m)
{
    Vec3 targetPosition;
    Vec3 position;
    Vec3 forward;
    Vec3 direction;
    /* guess: row pointers and the time limit account for the original stack slots. */
    float *rightRow, *headingRow, *upRow;
    Vec3 up;
    Vec3 side;
    float turn;
    float rise;
    float maxTime;
    float time;
    Vec3 origin;

    time = gFrameSeconds;
    maxTime = 0.1f;
    if (time > maxTime) {
        time = maxTime;
    }
    mat4GetRowVec3(m, 3, position);
    mat4GetRowVec3(m, 1, forward);
    vec3Copy(origin, position);
    if (boss->aim.target != 0) {
        mat4GetRowVec3(boss->aim.target->matrix, 3, targetPosition);
        targetPosition[2] += boss->aim.target->bottom + (boss->aim.target->top - boss->aim.target->bottom) / 2;
        direction[0] = targetPosition[0] - origin[0];
        direction[1] = targetPosition[1] - origin[1];
        direction[2] = targetPosition[2] - origin[2];
        vec3Normalize(direction);
    }
    vec3Set(side, boss->heading[1], -boss->heading[0], 0.0f);
    vec3Cross(up, side, boss->heading);
    vec3Normalize(up);
    vec3Normalize(side);
    vec3Scale(up, boss->turnSpeed * time, up);
    vec3Scale(side, boss->turnSpeed * time, side);
    if (boss->aim.target == 0) {
        vec3Copy(direction, forward);
    }
    rise = direction[2] - boss->heading[2];
    turn = boss->heading[0] * direction[1] - boss->heading[1] * direction[0];
    vec3Scale(up, rise, up);
    vec3Scale(side, turn, side);
    boss->heading[0] = boss->heading[0] + up[0];
    boss->heading[1] = boss->heading[1] + up[1];
    boss->heading[2] = boss->heading[2] + up[2];
    boss->heading[0] -= side[0];
    boss->heading[1] -= side[1];
    boss->heading[2] -= side[2];
    vec3Normalize(boss->heading);
    vec3Set(side, boss->heading[1], -boss->heading[0], 0.0f);
    vec3Cross(up, side, boss->heading);
    vec3Normalize(up);
    vec3Normalize(side);
    rightRow = m[0];
    headingRow = m[1];
    upRow = m[2];
    rightRow[0] = side[0];
    rightRow[1] = side[1];
    rightRow[2] = side[2];
    headingRow[0] = boss->heading[0];
    headingRow[1] = boss->heading[1];
    headingRow[2] = boss->heading[2];
    upRow[0] = up[0];
    upRow[1] = up[1];
    upRow[2] = up[2];
    upRow[3] = headingRow[3] = 0.0f;
    rightRow[3] = 0.0f;
    m[3][3] = 1.0f;
}

/* An empty routine that nothing calls. */
void func_8003DDF4(void)
{
}

/* Shoots, up to 3 degrees beside the direction of m, less on higher difficulties. */
void bossShoot(Mat4 m, const Vec3 offset, Area *area, float time, float speed, float length,
               float strength, unsigned int flags, Actor *owner)
{
    Pose pose;
    float spread;

    spread = BY_DIFFICULTY(3.0f, 2.0f, 1.0f);
    mat4ToPose(m, &pose);
    pose.angles[0] += ((float)randomNumber() / 1073741824.0f - 1.0f) * spread;
    pose.angles[1] += ((float)randomNumber() / 1073741824.0f - 1.0f) * spread;
    pose.position[0] = m[3][0];
    pose.position[1] = m[3][1];
    pose.position[2] = m[3][2];
    mat4FromPose(m, &pose);
    shotFire(m, offset, area, time, speed, length, strength, flags, owner);
}

/* Finds the start speed and the gravity for a jump that takes this many seconds and just reaches the height top. */
void bossJumpSetArc(float duration, float from, float to, float top)
{
    float height;
    float slope;
    float root;

    height = from - top;
    slope = duration * duration / (4.0f * height);
    root = sqrtf(duration * duration - 4.0f * slope * (from - to));
    gBossJumpRise = (-duration - root) / (2 * slope);
    gBossJumpGravity = gBossJumpRise * gBossJumpRise / (2 * height);
}

/* Moves the boss through its jump. At the end it stands at the goal. */
void bossJumpStep(Boss *boss)
{
    if (boss->state == BOSS_LIFTOFF || boss->state == BOSS_LANDING || boss->state == BOSS_DYING) {
        gBossJumpTime += gFrameSeconds;
        if (gBossJumpTime < gBossJumpDuration) {
            if (boss->moveSpeed > 0.0f) {
                boss->matrix[3][2] = gBossJumpRise * gBossJumpTime + gBossJumpStartHeight
                    + gBossJumpGravity * gBossJumpTime * gBossJumpTime / 2;
                vec3AddScaled(boss->matrix[3], boss->matrix[3], boss->moveSpeed * gFrameSeconds, gBossJumpDirection);
                if (boss->matrix[3][2] < gBossFloorPoint[2]) {
                    boss->matrix[3][2] = gBossFloorPoint[2];
                }
            }
        } else if (boss->moveSpeed > 0.0f) {
            vec3Copy(boss->matrix[3], gBossJumpEnd);
            vec3Copy(boss->pose.position, gBossJumpEnd);
            boss->moveSpeed = 0.0f;
        }
        boss->pose.position[2] = boss->matrix[3][2];
    }
}

/* Test the boss's view of its target. Some bosses can see past an obstruction of kind other. */
int bossSeesTarget(Boss *boss, int other)
{
    Actor *actor;
    float distance;
    Area *area;
    float lowDistance;
    float highDistance;
    Vec3 from;
    Vec3 to;
    Vec3 start;

    if (boss->aim.target == 0) {
        return 0;
    }
    if (boss->name != BOSS_GLADIATOR && boss->aim.flatFacing < 0) {
        return 0;
    }
    /* Pick where the sight line starts on this boss, then place that point in the world. */
    switch (boss->name) {
    case BOSS_BOBA_FETT:
        vec3Set(from, 0.0f, 0.0f, 6.0f);
        break;
    case BOSS_IG88:
        if (boss->shots.gun == IG88_GUN_BLASTER) {
            vec3Copy(from, gIg88BlasterMuzzle);
            from[1] -= 1.0f;
        } else {
            vec3Copy(from, gIg88PulseMuzzle);
            from[1] -= 3.0f;
        }
        break;
    case BOSS_ATST:
        vec3Set(from, 0.0f, 0.0f, 15.0f);
        break;
    case BOSS_SLAVE_ONE:
        vec3Set(from, 0.0f, 0.0f, 0.0f);
        break;
    case BOSS_LOADER:
        vec3Set(from, 0.0f, 0.0f, 6.0f);
        break;
    case BOSS_GLADIATOR:
        switch (boss->stage) {
        case GLADIATOR_STAGE_WALK:
            vec3Set(from, 0.0f, 0.0f, 20.0f);
            break;
        case GLADIATOR_STAGE_HOVER:
            vec3Set(from, 0.0f, 0.0f, 15.0f);
            break;
        case GLADIATOR_STAGE_HEAD:
            vec3Set(from, 0.0f, 0.0f, 20.0f);
            break;
        }
        break;
    default:
        vec3Set(from, 0.0f, 0.0f, 0.0f);
        break;
    }
    mat4TransformPoint(from, from, boss->matrix);
    vec3Copy(start, from);
    vec3Copy(to, boss->aim.target->matrix[3]);
    switch (boss->name) {
    case BOSS_ATST:
    case BOSS_LOADER:
    case BOSS_SLAVE_ONE:
        /* Check the top and bottom of the target. One clear line in view suffices. The AT-ST also accepts a box hit. */
        actor = 0;
        to[2] += boss->aim.target->bottom;
        lowDistance = lineTrace(to, from, boss->area, &actor, &area, 0.0f, 0);
        vec3Copy(to, boss->aim.target->matrix[3]);
        to[2] += boss->aim.target->top;
        highDistance = lineTrace(to, start, boss->area, &actor, &area, 0.0f, 0);
        if (highDistance >= 0.0f) {
            /* guess: a separate upper-ray test before checking the lower ray.
             * Only the paired result and the actor check affect visibility. */
        }
        if (lowDistance >= 0.0f && actor != 0 && actor != boss->aim.target) {
            debugPrintTag(actor->kind);
            if (other != actor->kind) {
                return 0;
            }
            return 1;
        }
        if ((lowDistance >= 0 && highDistance >= 0) || boss->aim.flatFacing < boss->minFacing) {
            return 0;
        }
        return 1;
    case BOSS_GLADIATOR:
        /* Only the walking gladiator needs to face the target as well as have a clear line of sight. */
        actor = 0;
        to[2] += boss->aim.target->bottom;
        to[2] += boss->aim.target->top;
        distance = lineTrace(to, from, boss->area, &actor, &area, 0.0f, 0);
        if (distance >= 0.0f && actor != 0 && actor != boss->aim.target) {
            debugPrintTag(actor->kind);
            if (other != actor->kind) {
                return 0;
            }
            return 1;
        }
        switch (boss->stage) {
        case GLADIATOR_STAGE_WALK:
            if (distance >= 0 || boss->aim.flatFacing < boss->minFacing) {
                return 0;
            }
            return 1;
        case GLADIATOR_STAGE_HOVER:
        case GLADIATOR_STAGE_HEAD:
            if (distance >= 0) {
                return 0;
            }
            return 1;
        }
        break;
    case BOSS_BOBA_FETT:
        actor = 0;
        to[2] += boss->aim.target->bottom + (boss->aim.target->top - boss->aim.target->bottom) / 2;
        distance = lineTrace(to, from, boss->area, &actor, &area, 0.0f, 0);
        if (distance >= 0.0f && actor != 0 && actor != boss->aim.target) {
            debugPrintTag(actor->kind);
            if (other != actor->kind) {
                return 0;
            }
            return 1;
        }
        if (distance >= 0 || boss->aim.flatFacing < boss->minFacing) {
            return 0;
        }
        return 1;
    case BOSS_IG88:
        actor = 0;
        to[2] += boss->aim.target->bottom + boss->aim.target->top;
        distance = lineTrace(to, from, boss->area, &actor, &area, 0.0f, 0);
        if (distance >= 0.0f && actor != 0 && actor != boss->aim.target) {
            debugPrintTag(actor->kind);
            if (other != actor->kind) {
                return 0;
            }
            return 1;
        }
        if (distance >= 0 || boss->aim.flatFacing < boss->minFacing) {
            return 0;
        }
        return 1;
    }
}

/* Puts point on the ground, at most 100 below, and gives how far it went down. */
void pointDropToGround(Vec3 point, float *drop, float height)
{
    Vec3 top;
    Vec3 bottom;
    float before;
    Area *area;
    float distance;
    Actor *actor;
    Area *hitArea;
    Vec3 hit;
    Vec3 normal;

    vec3Copy(top, point);
    before = top[2];
    top[2] += height;
    vec3Set(gBossScratchVec, 0.0f, 0.0f, 0.0f);
    area = areaPutOnFloor(0, top, gBossScratchVec, 0, 0);
    vec3Copy(top, point);
    top[2] += height;
    vec3Copy(bottom, top);
    bottom[2] -= 100.0f;
    distance = lineTracePoint(bottom, top, area, &actor, &hitArea, 0.0f, 0, hit, normal);
    if (distance >= 0) {
        vec3Copy(top, hit);
        *drop = before - top[2];
        vec3Copy(point, top);
    }
}

/* guess: both turn paths read the pose, then rebuild the matrix and refresh the aim.
 * The macro arguments and the named angle calculations give PAL's 0x88-byte frame. */
#define READ_BOSS_POSE(b) { \
    Boss *actor = (b); \
    mat4ToPose(actor->matrix, &actor->pose); \
}

#define APPLY_BOSS_POSE(b) { \
    Boss *actor = (b); \
    Vec4 *matrix = actor->matrix; \
    Pose *pose = &actor->pose; \
    Aim *aim = &actor->aim; \
    mat4FromPose(matrix, pose); \
    aimUpdate(aim, matrix); \
}

/* Turns the boss to its target by a fixed angle, or exactly to it once that is less than 2 degrees away. */
int bossTaskTurn(Boss *boss, const Task *task)
{
    const float alignCosine = 0.99939f;
    const float maxHeading = 180.0f;
    const float minHeading = -180.0f;
    const float fullCircle = 360.0f;
    const float *direction;
    const float *forward;
    const float *finalDirection;
    float side, turn;
    float sinHeading, cosHeading, heading;

    if (task->values[0] == 0.0f) {
        return 0;
    }
    if (boss != 0 && boss->aim.target != 0 && boss->state != BOSS_TURNING) {
        aimUpdate(&boss->aim, boss->matrix);
        READ_BOSS_POSE(boss);
        direction = boss->aim.flatDirection;
        forward = boss->matrix[1];
        side = direction[0] * forward[1] - direction[1] * forward[0];
        if (boss->aim.flatFacing < alignCosine) {
            if (side < 0.0f) {
                turn = task->values[1];
            } else {
                turn = -task->values[1];
            }
            boss->pose.angles[0] += turn;
            if (boss->pose.angles[0] > maxHeading) {
                boss->pose.angles[0] -= fullCircle;
            } else if (boss->pose.angles[0] < minHeading) {
                boss->pose.angles[0] += fullCircle;
            }
            APPLY_BOSS_POSE(boss);
            return ACTION_DONE;
        }
        READ_BOSS_POSE(boss);
        finalDirection = boss->aim.flatDirection;
        sinHeading = -finalDirection[0];
        cosHeading = finalDirection[1];
        heading = atan2Degrees(sinHeading, cosHeading);
        boss->pose.angles[0] = heading;
        APPLY_BOSS_POSE(boss);
    }
    return ACTION_DONE;
}

#undef READ_BOSS_POSE
#undef APPLY_BOSS_POSE

/* Does nothing, and no boss has it. */
int bossTaskUnused(Boss *boss, const Task *task)
{
    return 0;
}

/* Makes the place of the target the goal. */
int bossTaskChase(Boss *boss, const Task *task)
{
    if (boss != 0 && boss->flags & ACTOR_IGNORED) {
        return 0;
    }
    if (boss != 0 && boss->aim.target != 0) {
        vec3Copy(boss->tasks.goal, boss->aim.target->matrix[3]);
    }
    return ACTION_DONE;
}

/* Only reports work while the boss is alive. */
int bossTaskWhileAlive(Boss *boss, const Task *task)
{
    if (boss != 0 && boss->flags & ACTOR_IGNORED) {
        return 0;
    }
    return ACTION_DONE;
}

/* Goes round between three points. This routine is absent from the six-entry table.
 * guess: the same arguments as the adjacent handlers. */
int bossTaskPatrol(Boss *boss, const Task *task)
{
    int index;
    Vec3 offset;
    float distance;
    const float *point;

    if (boss != 0 && boss->flags & ACTOR_IGNORED) {
        return 0;
    }
    index = boss->patrolIndex;
    point = boss->patrol[index];
    offset[0] = point[0] - boss->pose.position[0];
    offset[1] = point[1] - boss->pose.position[1];
    offset[2] = point[2] - boss->pose.position[2];
    distance = vec3Length(offset);
    if (distance < boss->patrolRadius) {
        index++;
        if (index >= 3) {
            index = 0;
        }
        boss->patrolIndex = index;
        vec3Copy(boss->tasks.goal, boss->patrol[index]);
    }
    return ACTION_DONE;
}

/* Does nothing. Four bosses have it besides their other task. */
int bossTaskIdle(Boss *boss, const Task *task)
{
    return 0;
}

/* Puts both arms of 'load' back to their first pose, level and drawn back. */
void loaderDroidResetArms(Boss *boss)
{
    Pose pose;
    int i;

    boss->firstArmStep = 0;
    boss->secondArmStep = 0;
    boss->firstArmPart = 0;
    boss->secondArmPart = 0;
    boss->firstArmTurn = 0.0f;
    boss->secondArmTurn = 0.0f;
    boss->firstArmSpeed = 0.0f;
    boss->secondArmSpeed = 0.0f;
    mat4ToPose(boss->parts[LOADER_PART_FIRST_ARM], &pose);
    pose.angles[1] = 0.0f;
    mat4FromPose(boss->parts[LOADER_PART_FIRST_ARM], &pose);
    mat4ToPose(boss->parts[LOADER_PART_SECOND_ARM], &pose);
    pose.angles[1] = 0.0f;
    mat4FromPose(boss->parts[LOADER_PART_SECOND_ARM], &pose);
    /* the four sections of each arm */
    boss->parts[3][3][1] = -1.5f;
    boss->parts[4][3][1] = -1.5f;
    boss->parts[5][3][1] = -1.5f;
    boss->parts[6][3][1] = -1.5f;
    boss->parts[8][3][1] = -1.5f;
    boss->parts[9][3][1] = -1.5f;
    boss->parts[10][3][1] = -1.5f;
    boss->parts[11][3][1] = -1.5f;
    for (i = 0; i < PART_COUNT; i++) {
        if (boss->nodes[i] != 0) {
            nodeSetMatrix(boss->nodes[i], boss->parts[i]);
        }
    }
}

/* The two arms of 'load'. */

#define TURN_STEP 3.0f

/*
 * A blow, one step per frame. The four sections of the arm start together. Then every two steps one more of them stops,
 * and they come back in the other order.
 */
#define ARM_STEP_DRAW 0         /* draws back slowly */
#define ARM_STEP_THROW 8
#define ARM_STEP_OUT 10
#define ARM_STEP_BACK 16
#define ARM_STEP_END 23         /* the next blow, with the arm that gLoaderDroidArmOrder says */
#define REACH_START 6.25f
#define REACH_STEP 3.1f
#define ARM_HEIGHT -3.2f

/*
 * Turns the angle to the wanted one, 3 degrees at a time. From 1 to 3 degrees above it the two steps cancel out, and
 * it stays there.
 */
#define TURN_TO(current, wanted) \
    if (current > wanted) { \
        current -= TURN_STEP; \
    } \
    if (current < wanted) { \
        current += TURN_STEP; \
    } \
    if (current - wanted < 1.0 && current - wanted > -1.0) { \
        current = wanted; \
    }

#define PART_Y(index) boss->parts[index][3][1]

/* Each update with the arm extended fires four invisible shots along it. Each shot can push Dash back. */
#define FIRE_ARM_RAY(offset) \
    shotFire(aim, offset, 0, 0.01f, 0.0f, length, BY_DIFFICULTY(0.5, 1.25, 2.0), SHOT_PUSHES | SHOT_UNSEEN, \
             (Actor *)boss)

/* Moves an arm by a step of its blow and turns it to the target. It starts at parts[arm] and hits what is before it. */
void loaderDroidMoveArm(Boss *boss, int *step, int *part, float *speed, int arm, float angle)
{
    Mat4 aim;
    Mat4 place;
    Mat4 turned;
    Pose pose;
    float sine;
    float cosine;
    float length;
    float turn;
    float drop;
    float limit;
    float forwardReach;

    mat4ToPose(boss->parts[arm], &pose);
    if (boss->stage == LOADER_STAGE_FIRST_ARM) {
        TURN_TO(boss->firstArmTurn, angle)
        turn = boss->firstArmTurn;
    } else {
        TURN_TO(boss->secondArmTurn, angle)
        turn = boss->secondArmTurn;
    }
    pose.angles[1] = turn;
    mat4FromPose(boss->parts[arm], &pose);
    arm++;

    /* Choose which arm section moves and how fast at each step of the punch. */
    switch (*step) {
    case ARM_STEP_DRAW:
        *part = arm;
        *speed = 0.2f;
        PART_Y(*part) = -1.5f;
        PART_Y(*part + 1) = -1.5f;
        PART_Y(*part + 2) = -1.5f;
        PART_Y(*part + 3) = -1.5f;
        break;
    case ARM_STEP_THROW:
        *part = arm;
        *speed = -0.8f;
        break;
    case ARM_STEP_OUT:
        if (boss->state == BOSS_FIRING) {
            if (boss->stage == LOADER_STAGE_FIRST_ARM) {
                soundPlayAt(SOUND_STRIKE, 6, 0.25f, 32000, boss->matrix[3], 0);
            } else {
                soundPlayAt(SOUND_STRIKE, 6, 0.3f, 32000, boss->matrix[3], 0);
            }
        }
        *part = arm + 1;
        *speed = -3.1f;
        break;
    case ARM_STEP_OUT + 2:
        *part = arm + 2;
        *speed = -3.1f;
        break;
    case ARM_STEP_OUT + 4:
        *part = arm + 3;
        *speed = -3.1f;
        break;
    case ARM_STEP_BACK:
        *part = arm + 3;
        *speed = 3.1f;
        break;
    case ARM_STEP_BACK + 2:
        *part = arm + 2;
        *speed = 3.1f;
        break;
    case ARM_STEP_BACK + 4:
        *part = arm + 1;
        *speed = 3.1f;
        break;
    case ARM_STEP_BACK + 6:     /* the last step, only the table of PAL shows it */
        break;
    }

    /* Slide the arm sections until the punch ends, then choose the next arm in the sequence. */
    if (boss->state == BOSS_FIRING) {
        (*step)++;
    }
    if (*step < 12) {
        if (boss->stage == LOADER_STAGE_FIRST_ARM) {
            soundPlay(SOUND_SQUEAL, 5, *step / 5.0f * 0.25, 32000, 1);
        } else {
            soundPlay(SOUND_SQUEAL, 5, *step / 3 * 0.25, 32000, 1);
        }
    }
    if (*step >= ARM_STEP_END) {
        *step = 0;
        gLoaderDroidArmIndex++;
        if (gLoaderDroidArmIndex >= LOAD_ARM_SEQUENCE_LENGTH) {
            gLoaderDroidArmIndex = 0;
        }
        boss->stage = LOAD_ARM_WORD(gLoaderDroidArmIndex)->arm;
    } else {
        switch (*part) {
        case LOADER_PART_FIRST_ARM:
        case LOADER_PART_SECOND_ARM:
            PART_Y(*part) += *speed;
            break;
        case LOADER_PART_FIRST_ARM + 1:
        case LOADER_PART_SECOND_ARM + 1:
            PART_Y(*part) += *speed;
            PART_Y(*part + 1) += *speed;
            PART_Y(*part + 2) += *speed;
            PART_Y(*part + 3) += *speed;
            break;
        case LOADER_PART_FIRST_ARM + 2:
        case LOADER_PART_SECOND_ARM + 2:
            PART_Y(*part) += *speed;
            PART_Y(*part + 1) += *speed;
            PART_Y(*part + 2) += *speed;
            break;
        case LOADER_PART_FIRST_ARM + 3:
        case LOADER_PART_SECOND_ARM + 3:
            PART_Y(*part) += *speed;
            PART_Y(*part + 1) += *speed;
            break;
        case LOADER_PART_FIRST_ARM + 4:
        case LOADER_PART_SECOND_ARM + 4:
            PART_Y(*part) += *speed;
            break;
        }
    }

    /* Measure current reach, and reverse a downward punch early if it drops past its clearance limit. */
    if (*step < ARM_STEP_BACK) {
        length = (*step - ARM_STEP_OUT) * REACH_STEP + REACH_START;
    } else {
        length = (ARM_STEP_BACK - ARM_STEP_OUT) * REACH_STEP + REACH_START - (*step - ARM_STEP_BACK) * REACH_STEP;
    }
    sinCosDegrees(90.0f - angle, &sine, &cosine);
    if (angle > 0.0f && *step >= ARM_STEP_OUT && *step < ARM_STEP_BACK) {
        drop = length * cosine;
        limit = ARM_HEIGHT * sine + 12.0f;
        if (drop > limit) {
            *step = 2 * ARM_STEP_BACK - *step;
            *speed = -*speed;
            length = (ARM_STEP_BACK - ARM_STEP_OUT) * REACH_STEP + REACH_START - (*step - ARM_STEP_BACK) * REACH_STEP;
        }
    }

    /* The arm can still hit Dash as it retracts. */
    forwardReach = length * sine;
    if (forwardReach > 0.0f) {
        mat4Identity(turned);
        if (angle > 0.0f) {
            turned[3][1] = sine * ARM_HEIGHT;
            turned[3][2] = cosine * ARM_HEIGHT;
        } else {
            turned[3][1] = sine * ARM_HEIGHT;
            turned[3][2] = -(cosine * ARM_HEIGHT);
        }
        mat4Identity(place);
        place[3][1] += 4.0f;
        place[3][2] += 2.5;
        if (boss->stage == LOADER_STAGE_FIRST_ARM) {
            place[3][0] -= 3.5;
        } else {
            place[3][0] += 3.5;
        }
        mat4PostMultiply(place, turned);
        mat4PostMultiply(place, boss->parts[LOADER_PART_SHOULDERS]);
        mat4Copy(aim, boss->matrix);
        mat4PreMultiply(aim, place);
        mat4ToPose(aim, &pose);
        pose.angles[1] = -angle;
        mat4FromPose(aim, &pose);
        length -= 2.0f;
        if (boss->stage == LOADER_STAGE_FIRST_ARM) {
            FIRE_ARM_RAY(gLoaderDroidArmShotOffsets[0][0]);
            FIRE_ARM_RAY(gLoaderDroidArmShotOffsets[0][1]);
            FIRE_ARM_RAY(gLoaderDroidArmShotOffsets[0][2]);
            FIRE_ARM_RAY(gLoaderDroidArmShotOffsets[0][3]);
        } else {
            FIRE_ARM_RAY(gLoaderDroidArmShotOffsets[1][0]);
            FIRE_ARM_RAY(gLoaderDroidArmShotOffsets[1][1]);
            FIRE_ARM_RAY(gLoaderDroidArmShotOffsets[1][2]);
            FIRE_ARM_RAY(gLoaderDroidArmShotOffsets[1][3]);
        }
    }
}

#define MAX_RISE 2.5f

/* Turns the head of 'ATST' to the target, or straight ahead while the target is not in front of it. */
void atstBossTurnTurret(Boss *boss)
{
    AimPositions aim;
    TurretVectors turret;
    Vec3 up;
    Vec3 side;
    /* guess: the same turn calculations and pointers as in atstAimTurret. */
    float *heading;
    Vec4 *gun;
    float *turretPos;
    float turn;
    float rise;
    float *forward;
    StepMatrices turnMats;

    forward = boss->turret[1];
    COPY3(aim.forward, forward);
    vec3Normalize(boss->heading);
    mat4GetRowVec3(boss->turret, 3, aim.start);
    aimUpdate(&boss->aim, boss->turret);
    if (boss != 0 && boss->flags & ACTOR_IGNORED) {
        vec3Set(boss->aim.direction, 0.0f, 1.0f, 0.0f);
        vec3Set(boss->aim.flatDirection, 0.0f, 1.0f, 0.0f);
        boss->aim.flatFacing = boss->aim.facing = 1;
    }
    heading = boss->heading;
    vec3Set(side, heading[1], -heading[0], 0.0f);
    vec3Cross(up, side, heading);
    vec3Normalize(up);
    vec3Normalize(side);
    vec3Scale(up, boss->turnSpeed * gFrameSeconds, up);
    vec3Scale(side, boss->turnSpeed * gFrameSeconds, side);
    vec3Copy(aim.toTarget, boss->aim.direction);
    if (boss->aim.flatFacing < boss->minFacing) {
        vec3Copy(aim.toTarget, aim.forward);
    }
    rise = aim.toTarget[2] - boss->heading[2];
    if (rise > MAX_RISE) {
        rise = MAX_RISE;
    }
    if (rise < -MAX_RISE) {
        rise = -MAX_RISE;
    }
    turn = boss->heading[0] * aim.toTarget[1] - boss->heading[1] * aim.toTarget[0];
    vec3Scale(up, rise, up);
    vec3Scale(side, turn, side);
    boss->heading[0] = boss->heading[0] + up[0];
    boss->heading[1] = boss->heading[1] + up[1];
    boss->heading[2] = boss->heading[2] + up[2];
    boss->heading[0] -= side[0];
    boss->heading[1] -= side[1];
    boss->heading[2] -= side[2];
    vec3Normalize(boss->heading);
    heading = boss->heading;
    vec3Set(side, heading[1], -heading[0], 0.0f);
    vec3Cross(up, side, heading);
    vec3Normalize(up);
    vec3Normalize(side);
    turretPos = boss->turret[3];
    COPY3(turret.center, turretPos);
    COPY3(turnMats.gun[0], side);
    COPY3(turnMats.gun[1], boss->heading);
    COPY3(turnMats.gun[2], up);
    COPY3(turnMats.gun[3], turretPos);
    turnMats.gun[2][3] = 0;
    turnMats.gun[1][3] = 0;
    turnMats.gun[0][3] = 0;
    turnMats.gun[3][3] = 1.0f;
    gun = boss->turret;
    mat4InverseRigid(turnMats.aim, gun);
    mat4Multiply(turnMats.aim, turnMats.aim, turnMats.gun);
    mat4Multiply(gun, gun, turnMats.aim);
    mat4Copy(boss->parts[ATST_BOSS_PART_TURRET], gun);
}

/* Of the eight nearest waypoints the first from which nothing is in the way to a point, or else the nearest. */
int waypointFindVisible(const Waypoint *points, const Vec3 to, Area *area, const Nearest *nearest)
{
    int i;
    Actor *actor;
    Area *hitArea;
    float distance;
    int index;
    Vec3 from;
    Vec3 end;

    for (i = 0; i < 8; i++) {
        vec3Copy(from, points[nearest->indices[i]].position);
        from[2] += 3.0f;
        gRaysHitBacks = 1;
        vec3Copy(end, to);
        distance = lineTrace(end, from, area, &actor, &hitArea, 0.0f, 0);
        gRaysHitBacks = 0;
        if (distance < 0.0f) {
            index = nearest->indices[i];
            return index;
        }
    }
    index = nearest->indices[0];
    return index;
}

/* Next waypoint on the way to the target. Without a target the boss stays at the nearest one. */
int bossNextWaypoint(Boss *boss, const Waypoint *points, int count, int *flag)
{
    int start;
    int goal;
    /* guess: the order of the locals. The target area is read again after the copy. */
    int next;
    Target *target;
    Vec3 middle;
    const float *origin;
    Area *targetArea;
    const float *position;

    origin = boss->matrix[3];
    start = waypointFindNearest(points, count, origin, boss->area, &gBossNearestWaypoints);
    target = boss->aim.target;
    if (target == 0) {
        return start;
    }
    targetArea = TARGET_AREA(target);
    position = target->matrix[3];
    waypointFindNearest(points, count, position, targetArea, &gBossNearestWaypoints);
    vec3Copy(middle, position);
    middle[2] += target->bottom + (target->top - target->bottom) / 2;
    goal = waypointFindVisible(points, middle, TARGET_AREA(target), &gBossNearestWaypoints);
    next = waypointFindNext(points, gBossPathSteps, flag, count, start, goal);
    return next;
}

/* guess: this macro. The order of the saved registers in PAL needs a one-pass block for each pointer. */
#define RETURN_IF_NULL(pointer) do { if ((pointer) == 0) { return; } } while (0)

/* Builds the waypoints from the level data. Element 0 of places is not used. */
void waypointsFromLevel(Waypoint *points, const WaypointPlace *places, int count)
{
    int i, j;
    int link;
    Vec3 offset;
    float distance;

    RETURN_IF_NULL(points);
    RETURN_IF_NULL(places);
    for (i = 1; i < count; i++) {
        vec3Copy(points[i - 1].position, places[i].position);
        pointDropToGround(points[i - 1].position, &gLastGroundDrop, 8.5f);
    }
    for (i = 1; i < count; i++) {
        for (j = 0; j < LINK_COUNT; j++) {
            link = places[i].links[j];
            if (link != NO_LINK) {
                points[i - 1].flags[j] = 0;
                if (link < 0) {
                    link = -link;
                    MARK_JUMP(points[i - 1].flags[j]);
                }
                points[i - 1].links[j] = link - 1;
                vec3Subtract(offset, points[i - 1].position, points[link - 1].position);
                distance = vec3Length(offset);
                points[i - 1].lengths[j] = distance;
            } else {
                points[i - 1].links[j] = NO_LINK;
            }
        }
    }
}

/* Next waypoint from the current one to the target, or to the goal that is set. */
int bossNextWaypointFromCurrent(Boss *boss, int *flag)
{
    int start;
    int goal;
    /* guess: the order of the locals. The target area is read again after the copy. */
    int next;
    Target *target;

    start = boss->waypoint;
    if (gIg88RunawayWaypoint < 0) {
        target = boss->aim.target;
        goal = waypointFindNearest(boss->waypoints, boss->waypointCount, target->matrix[3], TARGET_AREA(target),
                                   &gBossNearestWaypoints);
        next = waypointFindNext(boss->waypoints, gBossPathSteps, flag, boss->waypointCount, start, goal);
    } else {
        next = waypointFindNext(boss->waypoints, gBossPathSteps, flag, boss->waypointCount, start,
                                gIg88RunawayWaypoint);
    }
    return next;
}

/* Puts the camera beside the player, above the ground, and lets it look at the player. */
void cutsceneAimAtPlayer(void)
{
    Actor *player;
    Vec3 eye;
    Vec3 ground;

    player = actorFind(KIND_HUMAN, 0);
    gCutsceneViewTarget = player->matrix;
    vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 3.0f);
    vec3Set(eye, 1.0f, 3.0f, 1.0f);
    mat4TransformPoint(eye, eye, player->matrix);
    vec3Copy(ground, eye);
    pointDropToGround(ground, &gLastGroundDrop, 8.5f);
    if (eye[2] < ground[2]) {
        eye[2] = ground[2] + 1.0f;
    }
    gCutsceneViewPosition[0] = eye[0];
    gCutsceneViewPosition[1] = eye[1];
    gCutsceneViewPosition[2] = eye[2];
    gCutsceneViewBoss = 0;
    cameraSwitch(CAMERA_FREE);
}

/* Task 0 turns the boss, task 1 lets 'slav' follow its target. See bossSetup. */
#define START_TASK(n) do { Task *task = &tasks->tasks[n]; task->flags |= TASK_ACTIVE; } while (0)
#define STOP_TASK(n) do { Task *task = &tasks->tasks[n]; task->flags &= TASK_STOP_MASK; } while (0)
#define PLAY(id, list) actionStartIndexed(id, ACTION_AGAIN, &boss->action, &boss->motion, list)

#define ALLOW_TARGET(b) if ((b) != 0) { (b)->flags &= ~ACTOR_IGNORED; }
#define IGNORE_TARGET(b) if ((b) != 0) { (b)->flags |= ACTOR_IGNORED; }
#define SEND_DEATH(b) \
    if ((b)->home->target != 0) { \
        message[0] = MESSAGE_DEATH; \
        actorSend((b)->home->target, message); \
    }
#define START_SPARKS(b) sparksStart((b)->sparks, (b)->sparkVelocities, 4, 4, (b)->timer, 30.0f)
#define EXPLOSION_SOUND() soundPlay(SOUND_EXPLOSION, 6, PITCH(0.5, 1.5, 0.25), 32000, 0)
#define DISABLE_PARTS(b) \
    for (i = 0; i < PART_COUNT; i++) { \
        MAKE_UNTOUCHABLE((Actor *)(b)->partActors[i]); \
    }

/* The next waypoint becomes the goal. */
#define SET_WAYPOINT(boss, tasks, next, link) { \
    vec3Copy(tasks->goal, boss->waypoints[next].position); \
    gBossHasNewGoal = 1; \
    boss->waypoint = boss->nextWaypoint; \
    boss->nextWaypoint = next; \
    boss->linkFlag = link; \
    pointRayUpdate((PointRay *)tasks->goal, POSITION(boss)); \
}

/* How far the boss has to turn to look at its goal. */
#define FIND_TURN(boss, tasks, heading, turn) { \
    vec3Copy(gBossGoalDirection, tasks->toGoal); \
    gBossGoalDirection[2] = 0.0f; \
    vec3Normalize(gBossGoalDirection); \
    heading = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]); \
    mat4ToPose(boss->matrix, &boss->pose); \
    /* PAL calculates this difference twice. */ \
    turn = heading - boss->pose.angles[0]; \
    turn = heading - boss->pose.angles[0]; \
    WRAP_ANGLE(turn); \
}

/* The speed of a jump to the goal, and the higher one of its two ends. */
#define PLAN_JUMP(boss, tasks) { \
    boss->moveSpeed = tasks->flatDistance / gBossJumpDuration; \
    if (POSITION(boss)[2] > tasks->goal[2]) { \
        gBossJumpPeak = POSITION(boss)[2]; \
    } else { \
        gBossJumpPeak = tasks->goal[2]; \
    } \
}

#define START_JUMP(boss, tasks) { \
    gBossJumpTime = 0.0f; \
    gBossJumpStartHeight = POSITION(boss)[2]; \
    vec3Copy(gBossJumpEnd, tasks->goal); \
    SUBTRACT3(gBossJumpDirection, tasks->goal, POSITION(boss)); \
    gBossJumpDirection[2] = 0.0f; \
    vec3Normalize(gBossJumpDirection); \
    bossJumpSetArc(gBossJumpDuration, POSITION(boss)[2], tasks->goal[2], gBossJumpPeak); \
}

/* The camera looks at the head from some place beside the boss, for 9 seconds. */
#define ATST_BOSS_DEATH_VIEW(boss, point, cameraX, cameraY) { \
    vec3Set(gCutscenePlayerPosition, 0.0f, 0.0f, -1000.0f); \
    gCutsceneViewTarget = boss->turret; \
    vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 0.0f); \
    cameraY = RANDOM_SIGNED() * 10.0f; \
    cameraY += cameraY > 0.0f ? 10 : -10; \
    cameraX = RANDOM_RANGE(10.0f, 20.0f); \
    vec3Set(point, cameraX, cameraY, RANDOM_RANGE(0.0f, 10.0f) + 10.0f); \
    mat4TransformPoint(point, point, boss->matrix); \
    vec3Copy(gCutsceneViewPosition, point); \
    gCutsceneViewBoss = boss; \
    gCutsceneTime = 9.0f; \
    cameraSwitch(CAMERA_FREE); \
}

/*
 * Enter a new state. Some transitions immediately select another one.
 * pointRayUpdate uses the end of TaskList as a PointRay. In particular
 * flatDistance holds the horizontal distance to the goal, used for flight time.
 * guess: the groups of task and camera operations, and the message types.
 * guess: the four unnamed regions have no identified use. Other layouts
 * with the same offsets also match. See the stack evidence in docs/facts.md.
 */
void bossSetState(Boss *boss, int state)
{
    int message[1];
    int i;
    int j;
    int previous;
    Vec3 point;
    Vec3 ground;
    Vec3 velocity;
    Vec3 endTarget;
    float facing;
    float height;               /* uninitialized when 'boba' enters BOSS_ABOUT_TO_DIE */
    Actor *target;
    unsigned char unused2C8[4];   /* guess: storage between target (0x2CC) and other (0x2C4) */
    Boss *other;
    int command[2];             /* guess: two-word message as in gladiatorDecide */
    unsigned char unused2B8[4];   /* guess: storage between command (0x2BC) and nearestDistance (0x2B4) */
    float nearestDistance, distance, range;
    int found;
    int next, link;             /* the path search may not set link, so an old value can reach linkFlag */
    unsigned char unused280[32];  /* guess: storage between link (0x2A0) and heading (0x27C) */
    float heading, turn;
    float cameraY, cameraX;
    Actor *player;
    TaskList *tasks;
    unsigned char unused264[4];   /* guess: storage between tasks (0x268) and node (0x260) */
    Node *node;
    /* PAL copies the labels at entry even though it never reads them here. */
    char stateNames[17][15] = {
        "ACTIVE", "ASLEEP", "CRASHING", "DYING", "DEAD", "FIRING", "HIT", "TURNING",
        "STANDING", "LIFTOFF", "STARTUP", "ABOUT_TO_DIE", "HOVER", "LANDING",
        "THINKING", "VISIBLE", "RUNAWAY"
    };

    previous = boss->state;
    debugPrintTag(boss->name);
    boss->state = state;
    tasks = &boss->tasks;

    switch (boss->name) {
    case BOSS_ATST:
        switch (state) {
        case BOSS_ACTIVE:
            MAKE_UNTOUCHABLE(boss);
            START_TASK(0);
            boss->timer = 20;
            PLAY(ATST_BOSS_ACTION_WALK, gAtstBossActions);
            break;
        case BOSS_ASLEEP:
            STOP_TASK(0);
            PLAY(ATST_BOSS_ACTION_IDLE, gAtstBossActions);
            boss->timer = 180;
            vec3Set(&boss->unk9C, 0.0f, 0.0f, 0.0f);
            break;
        case BOSS_CRASHING:
            STOP_TASK(0);
            break;
        case BOSS_DYING:
            /* Stop fighting, burst with blasts and sparks, and lower the fallen part hitboxes to the floor. */
            STOP_TASK(0);
            IGNORE_TARGET(boss);
            MAKE_UNTOUCHABLE(boss);
            DISABLE_PARTS(boss);
            HIDE_BOSS_NODE(boss->shadowNode);
            boss->aim.target = 0;
            boss->timer = 0;
            boss->firstArmPart = 50;
            for (i = 0; i < 1; i++) {
                COPY3(point, boss->turret[3]);
                point[0] = RANDOM_RANGE(-5.0f, 5.0f);
                point[1] = RANDOM_RANGE(-5.0f, 5.0f);
                point[2] = RANDOM_RANGE(0.0f, 15.0f);
                particleAdd(point, 0, PARTICLE_KIND_PUFF, RANDOM() * 10.0f + 10.0);
                EXPLOSION_SOUND();
            }
            START_SPARKS(boss);
            EXPLOSION_SOUND();
            soundPlay(SOUND_RUMBLE, 6, 0.25f, 32000, 0);
            PLAY(ATST_BOSS_ACTION_DIE, gAtstBossActions);

            /* PAL writes hitRadius on part zero all three times. The parts lie on the ground now. */
            boss->partActors[ATST_BOSS_PART_HEAD]->actor.radius = 3.0f;
            boss->partActors[ATST_BOSS_PART_HEAD]->actor.bottom = 0.0f;
            boss->partActors[ATST_BOSS_PART_HEAD]->actor.top = 6.0f;
            boss->partActors[ATST_BOSS_PART_HEAD]->actor.hitRadius = 4.0f;
            vec3Set(boss->partActors[ATST_BOSS_PART_HEAD]->offset, 7.0f, -2.0f, 0.0f);
            boss->partActors[ATST_BOSS_PART_HIP]->actor.radius = 8.0f;
            boss->partActors[ATST_BOSS_PART_HIP]->actor.bottom = 0.0f;
            boss->partActors[ATST_BOSS_PART_HIP]->actor.top = 8.0f;
            boss->partActors[ATST_BOSS_PART_HEAD]->actor.hitRadius = 4.0f;
            vec3Set(boss->partActors[ATST_BOSS_PART_HIP]->offset, 20.0f, -2.0f, 0.0f);
            boss->partActors[ATST_BOSS_PART_FRONT_GUN]->actor.radius = 6.0f;
            boss->partActors[ATST_BOSS_PART_FRONT_GUN]->actor.bottom = 0.0f;
            boss->partActors[ATST_BOSS_PART_FRONT_GUN]->actor.top = 6.0f;
            boss->partActors[ATST_BOSS_PART_HEAD]->actor.hitRadius = 4.0f;
            vec3Set(boss->partActors[ATST_BOSS_PART_FRONT_GUN]->offset, 15.0f, -2.0f, 0.0f);
            if (actorCount(KIND_BOSS) == 1) {
                if (POSITION(boss)[1] > -330.0f) {
                    POSITION(boss)[1] = -330.0f;
                    boss->pose.position[1] = -330.0f;
                    boss->turret[3][1] = -330.0f;
                }
            }
            break;
        case BOSS_DEAD:
            player = actorFind(KIND_HUMAN, 0);
            if (actorCount(KIND_BOSS) == 1) {
                cameraPathStart((Human *)player, CAMERA_PATH_ECHO_BASE_ATST, 1.5f, 0.1f);
            } else {
                cameraPathStart((Human *)player, CAMERA_PATH_GALL_ATST, 2.5f, 0.1f);
            }
            SEND_DEATH(boss);
            boss->timer = 0;
            IGNORE_TARGET(boss);
            MAKE_UNTOUCHABLE(boss);
            break;
        case BOSS_STANDING:
            STOP_TASK(0);
            boss->moveSpeed = 0.0f;
            break;
        case BOSS_FIRING:
            START_TASK(0);
            break;
        case BOSS_TURNING:
            STOP_TASK(0);
            break;
        case BOSS_THINKING:
            STOP_TASK(0);
            PLAY(ATST_BOSS_ACTION_IDLE, gAtstBossActions);
            boss->timer = RANDOM_RANGE(120.0f, 180.0f);
            break;
        case BOSS_STARTUP:
            /* Reset health and idle delay; for Echo Base's lone AT-ST, also start the 10-second intro view. */
            STOP_TASK(0);
            PLAY(ATST_BOSS_ACTION_IDLE, gAtstBossActions);
            boss->timer = 170;
            boss->timer = 180 - DIFFICULTY * 30;
            vec3Set(&boss->unk9C, 0.0f, 0.0f, 0.0f);
            boss->health = MAX_HEALTH;
            boss->turnSpeed = 3.0f;
            boss->minFacing = 0.258819f;
            boss->minFacing = 0.0f;
            if (actorCount(KIND_BOSS) == 1) {
                player = actorFind(KIND_HUMAN, 0);
                if (player) {
                    COPY3(gCutscenePlayerPosition, player->matrix[3]);
                    gCutscenePlayerHeading = 180.0f;
                    gCutsceneViewTarget = boss->matrix;
                    vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 16.0f);
                    vec3Set(point, 10.0f, 10.0f, 10.0f);
                    mat4TransformPoint(point, point, boss->matrix);
                    COPY3(gCutsceneViewPosition, point);
                    gCutsceneViewBoss = boss;
                    gCutsceneTime = 10.0f;
                    musicSelect((const unsigned char *)"Boss");
                    cameraSwitch(CAMERA_FREE);
                }
            }
            break;
        case BOSS_ABOUT_TO_DIE:
            STOP_TASK(0);
            bossSetState(boss, BOSS_DYING);
            player = actorFind(KIND_HUMAN, 0);
            /* Both branches set the same view in PAL. */
            if (actorCount(KIND_BOSS) == 1) {
                if (player) {
                    ATST_BOSS_DEATH_VIEW(boss, point, cameraX, cameraY);
                }
            } else {
                if (player) {
                    ATST_BOSS_DEATH_VIEW(boss, point, cameraX, cameraY);
                }
            }
            break;
        }
        break;

    case BOSS_SLAVE_ONE:
        switch (state) {
        case BOSS_ACTIVE:
            START_TASK(0);
            START_TASK(1);
            boss->moveSpeed = 5.0f;
            break;
        case BOSS_DYING:
            IGNORE_TARGET(boss);
            break;
        case BOSS_DEAD:
            IGNORE_TARGET(boss);
            SEND_DEATH(boss);
            break;
        case BOSS_LIFTOFF:
            /* Start Slave One at its home position and send it straight up before it begins the chase. */
            boss->moveSpeed = 20.0f;
            boss->moveSpeed = 15.0f;
            POSITION(boss)[2] += 30.0f;
            vec3Copy(boss->pose.position, boss->home->propPose.position);
            vec3Set(boss->pose.angles, 0.0f, 90.0f, 0.0f);
            mat4FromPose(boss->matrix, &boss->pose);
            vec3Copy(boss->patrol[0], POSITION(boss));
            vec3Copy(tasks->goal, POSITION(boss));
            tasks->goal[2] += 120.0f;
            tasks->goalRadius = 10.0f;
            STOP_TASK(0);
            STOP_TASK(1);
            boss->timer = 30;
            boss->turnSpeed = 2.0f;
            boss->minZ = 620.0f;
            boss->health = MAX_HEALTH;
            mat4FromPose(boss->matrix, &boss->pose);
            boss->shots.time = 5.0f;
            break;
        case BOSS_ABOUT_TO_DIE:
            /* Fly Slave One back to its starting spot in sparks and frame a 10-second death view. */
            STOP_TASK(0);
            STOP_TASK(1);
            IGNORE_TARGET(boss);
            boss->moveSpeed = 10.0f;
            vec3Copy(tasks->goal, boss->patrol[0]);
            boss->aim.target = 0;
            D_8018F318 = RANDOM_RANGE(-50.0f, 50.0f);
            D_8018F320 = -D_8018F318 / 5.0f;
            D_8018F31C = RANDOM_RANGE(-50.0f, 50.0f);
            D_8018F324 = -D_8018F31C / 5.0f;
            SEND_DEATH(boss);
            START_SPARKS(boss);
            EXPLOSION_SOUND();
            player = actorFind(KIND_HUMAN, 0);
            if (player) {
                vec3Copy(gCutscenePlayerPosition, gBobaFettCutscenePlayerPlace);
                gCutscenePlayerHeading = 90.0f;
                gCutsceneViewTarget = boss->matrix;
                vec3Copy(gCutsceneViewPosition, gBobaFettCutscenePlayerPlace);
                gCutsceneViewPosition[0] += 6.0f;
                gCutsceneViewPosition[2] += 10.0f;
                gCutsceneViewBoss = boss;
                gCutsceneTime = 10.0f;
                cameraSwitch(CAMERA_FREE);
            }
            boss->timer = 0;
            break;
        case BOSS_VISIBLE:
            vec3Copy(boss->pose.position, boss->home->propPose.position);
            vec3Set(boss->pose.angles, 0.0f, 90.0f, 0.0f);
            mat4FromPose(boss->matrix, &boss->pose);
            break;
        }
        break;

    case BOSS_BOBA_FETT:
        switch (state) {
        case BOSS_ACTIVE:
            boss->timer = RANDOM_RANGE(10.0f, 30.0f);
            break;
        case BOSS_DYING:
            IGNORE_TARGET(boss);
            break;
        case BOSS_DEAD:
            /* Move Boba Fett out of the level, wake Slave One, and point the camera at the ship for 10 seconds. */
            IGNORE_TARGET(boss);
            command[0] = MESSAGE_APPEAR;
            actorSend((Actor *)gSlaveOne, command);
            MAKE_UNTOUCHABLE(boss);
            vec3Set(POSITION(boss), -5000.0f, -5000.0f, -5000.0f);
            vec3Set(boss->pose.position, -5000.0f, -5000.0f, -5000.0f);
            player = actorFind(KIND_HUMAN, 0);
            if (player) {
                vec3Copy(gCutscenePlayerPosition, gBobaFettCutscenePlayerPlace);
                gCutscenePlayerHeading = 90.0f;
                gCutsceneViewTarget = gSlaveOne->matrix;
                vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 16.0f);
                vec3Copy(gCutsceneViewPosition, gBobaFettCutscenePlayerPlace);
                gCutsceneViewPosition[0] += 6.0f;
                gCutsceneViewPosition[2] += 10.0f;
                gCutsceneViewBoss = gSlaveOne;
                gCutsceneTime = 10.0f;
                cameraSwitch(CAMERA_FREE);
            }
            break;
        case BOSS_FIRING:
            /* Choose a weapon by range. A hit or flight favors the blaster, and a cutscene forces a missile. */
            if (boss->aim.distance >= 50.0f && RANDOM() > 0.2) {
                boss->shots.gun = BOBA_GUN_MISSILE;
            } else if (boss->aim.distance >= 20.0f) {
                boss->shots.gun = BOBA_GUN_BLASTER;
            } else {
                boss->shots.gun = BOBA_GUN_FLAME;
            }
            if (previous == BOSS_HIT || boss->floorHeight > 0.5f) {
                boss->shots.gun = BOBA_GUN_BLASTER;
            }
            if (gCutsceneTime > 0.0f) {
                boss->shots.gun = BOBA_GUN_MISSILE;
            }
            switch (boss->shots.gun) {
            case BOBA_GUN_BLASTER:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                if (boss->floorHeight < 2.5) {
                    PLAY(BOBA_ACTION_SHOOT, gBobaFettActions);
                } else if (boss->action.index != BOBA_ACTION_HOVER) {
                    PLAY(BOBA_ACTION_HOVER, gBobaFettActions);
                }
                break;
            case BOBA_GUN_FLAME:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                PLAY(BOBA_ACTION_FLAME, gBobaFettActions);
                break;
            case BOBA_GUN_MISSILE:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                PLAY(BOBA_ACTION_MISSILE, gBobaFettActions);
                break;
            }
            break;
        case BOSS_HIT:
            if (boss->health > 0.0f) {
                boss->flinchTime = 2.0f + (DIFFICULTY - 1) * 2.0f;
                if (boss->floorHeight < 2.5) {
                    PLAY(BOBA_ACTION_HIT, gBobaFettActions);
                } else {
                    PLAY(BOBA_ACTION_HIT_IN_AIR, gBobaFettActions);
                }
                soundPlay(SOUND_MAN_DIES, 4, 0.25f, 32000, 0);
            }
            break;
        case BOSS_STANDING:
            boss->moveSpeed = 0.0f;
            boss->timer = RANDOM_RANGE(30.0f, 60.0f);
            if (gCutsceneTime > 0.0f) {
                command[0] = MESSAGE_HIDE_BOSS;
                actorSend((Actor *)gSlaveOne, command);
                boss->timer = 60;
            }
            break;
        case BOSS_LIFTOFF:
            /* Try a landing spot near the player or pick one at random in the room. */
            /* PAL resets the new-goal flag and immediately sets it. */
            gBossHasNewGoal = 0;
            gBossHasNewGoal = 1;
            found = 0;
            tasks->flatDistance = 0.0f;
            target = boss->aim.target;
            height = POSITION(boss)[2] - POSITION(target)[2];
            if (height < 0.0f) {
                height = -height;
            }
            if (RANDOM() > 0.1) {
                tasks->goal[0] = POSITION(target)[0] + RANDOM_SIGNED() * 10.0f;
                tasks->goal[1] = POSITION(target)[1] + RANDOM_SIGNED() * 10.0f;
                tasks->goal[2] = POSITION(target)[2] + RANDOM_SIGNED() * 10.0f;
                pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                if (tasks->goal[0] < boss->minX) {
                    tasks->goal[0] = boss->minX + RANDOM_RANGE(-5.0f, 5.0f);
                }
                if (tasks->goal[0] > boss->maxX) {
                    tasks->goal[0] = boss->maxX - RANDOM_RANGE(-5.0f, 5.0f);
                }
                if (tasks->goal[1] < boss->minY) {
                    tasks->goal[1] = boss->minY + RANDOM_RANGE(-5.0f, 5.0f);
                }
                if (tasks->goal[1] > boss->maxY) {
                    tasks->goal[1] = boss->maxY - RANDOM_RANGE(-5.0f, 5.0f);
                }
                if (tasks->goal[2] < boss->minZ || POSITION(target)[2] - boss->minZ < 15.0f) {
                    tasks->goal[2] = boss->minZ;
                }
                if (tasks->goal[2] > boss->maxZ) {
                    tasks->goal[2] = boss->maxZ - RANDOM_SIGNED() * 10.0f;
                }
                pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                if (tasks->flatDistance > 30.0f) {
                    found = 1;
                } else {
                    found = 0;
                }
            } else {
                facing = 0.0f;
                tasks->flatDistance = 0.0f;
                i = 0;
                while (tasks->flatDistance < 30.0f && i++ < 5 && !found) {
                    tasks->goal[0] = RANDOM_RANGE(boss->minX, boss->maxX);
                    tasks->goal[1] = RANDOM_RANGE(boss->minY, boss->maxY);
                    if (POSITION(boss->aim.target)[2] - boss->minZ > 20.0f) {
                        tasks->goal[2] = POSITION(boss->aim.target)[2] + RANDOM_SIGNED() * 20.0f;
                    } else {
                        tasks->goal[2] = boss->minZ;
                    }
                    pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                    vec3Copy(gBossGoalDirection, tasks->toGoal);
                    gBossGoalDirection[2] = 0.0f;
                    vec3Normalize(gBossGoalDirection);
                    facing = vec3Dot(boss->matrix[1], gBossGoalDirection);
                    if (facing > 0.0f) {
                        found = 1;
                    }
                }
            }

            /* Prefer a place near the target, but fly at least 20 units. */
            j = -1;
            nearestDistance = 1000.0f;
            range = RANDOM_RANGE(10.0f, 20.0f);
            for (i = 0; i < BOBA_PLACE_COUNT; i++) {
                vec3Subtract(point, gBobaFettLandingPlaces[i], POSITION(boss->aim.target));
                distance = vec3Length(point);
                if (distance < 0.0f) {
                    distance = -distance;
                }
                if (distance < range && distance < nearestDistance) {
                    nearestDistance = distance;
                    j = i;
                }
            }
            if (j < 0 && RANDOM() > 0.95 && !found) {
                j = RANDOM_RANGE(0, BOBA_PLACE_COUNT);
                found = 1;
            }
            if (j > 0) {
                vec3Subtract(point, gBobaFettLandingPlaces[j], POSITION(boss));
                distance = vec3Length(point);
                if (distance < 0.0f) {
                    distance = -distance;
                }
                if (distance > 20.0f) {
                    vec3Copy(tasks->goal, gBobaFettLandingPlaces[j]);
                    found = 1;
                    gBossHasNewGoal = 1;
                }
            }
            if (!found) {
                distance = 0.0f;
                while (distance < 40.0f) {
                    j = RANDOM_RANGE(0, BOBA_PLACE_COUNT);
                    vec3Subtract(point, gBobaFettLandingPlaces[j], POSITION(boss));
                    point[2] = 0.0f;
                    distance = vec3Length(point);
                }
                vec3Copy(tasks->goal, gBobaFettLandingPlaces[j]);
                found = 1;
                gBossHasNewGoal = 1;
            }

            /* Snap the chosen spot to the floor, plot a 2 to 6 second jump arc, and play lift-off or hover. */
            pointDropToGround(tasks->goal, &gLastGroundDrop, 8.5f);
            pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
            height = tasks->goal[2] - POSITION(boss)[2];
            if (height < 0.0f) {
                height = -height;
            }
            tasks->goalRadius = 2.0f;
            boss->timer = RANDOM_RANGE(60.0f, 120.0f);
            gBossJumpDuration = tasks->flatDistance / 10.0f;
            if (gBossJumpDuration < 2.0f) {
                gBossJumpDuration = 2.0f;
            }
            if (gBossJumpDuration > 6.0f) {
                gBossJumpDuration = 6.0f;
            }
            PLAN_JUMP(boss, tasks);
            gBossJumpPeak += RANDOM_BETWEEN(10.0f, 30.0f);
            START_JUMP(boss, tasks);
            if (gBossJumpPeak - gBossJumpStartHeight > 20.0f && boss->action.index != BOBA_ACTION_HOVER) {
                PLAY(BOBA_ACTION_LIFT_OFF, gBobaFettActions);
            } else {
                PLAY(BOBA_ACTION_HOVER, gBobaFettActions);
            }
            break;
        case BOSS_HOVER:
            boss->moveSpeed = 0.0f;
            boss->timer = RANDOM_RANGE(45.0f, 90.0f);
            PLAY(BOBA_ACTION_HOVER, gBobaFettActions);
            break;
        case BOSS_LANDING:
            boss->timer = 120;
            if (boss->action.index != BOBA_ACTION_HOVER) {
                PLAY(BOBA_ACTION_FALL, gBobaFettActions);
            }
            break;
        case BOSS_STARTUP:
            /* Show Slave One waiting, plot Boba Fett's opening jump, and start the 16-second intro view. */
            command[0] = MESSAGE_SHOW_BOSS;
            for (i = 0; i < gBossList.count; i++) {
                other = (Boss *)actorGet(KIND_BOSS, i);
                if (other->name == BOSS_SLAVE_ONE) {
                    gSlaveOne = other;
                    actorSend((Actor *)other, command);
                    break;
                }
            }
            nodeGetMatrix(boss->node, boss->matrix);
            vec3Copy(boss->patrol[0], POSITION(boss));
            PLAY(BOBA_ACTION_STAND, gBobaFettActions);
            boss->timer = 120;
            gBobaFett = boss;
            vec3Copy(tasks->goal, gBobaFettFirstGoal);
            vec3Subtract(point, POSITION(boss), tasks->goal);
            point[2] = 0.0f;
            vec3Normalize(point);
            vec3Copy(boss->matrix[1], point);
            mat4ToPose(boss->matrix, &boss->pose);
            pointDropToGround(tasks->goal, &gLastGroundDrop, 8.5f);
            pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
            gBossJumpDuration = 4.0f;
            PLAN_JUMP(boss, tasks);
            gBossJumpPeak += RANDOM_BETWEEN(20.0f, 30.0f) + tasks->flatDistance / 10.0f;
            START_JUMP(boss, tasks);
            gBossHasNewGoal = 1;
            gScreenBlackFrames = 2;
            player = actorFind(KIND_HUMAN, 0);
            if (player) {
                gCutsceneViewTarget = boss->matrix;
                vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 5.0f);
                gCutsceneViewBoss = boss;
                gCutsceneTime = 16.0f;
                vec3Copy(gCutscenePlayerPosition, gBobaFettCutscenePlayerPlace);
                gCutscenePlayerHeading = 45.0f;
                vec3Copy(gCutsceneViewPosition, gBobaFettCutscenePlayerPlace);
                gCutsceneViewPosition[0] += 6.0f;
                gCutsceneViewPosition[2] += 10.0f;
                musicSelect((const unsigned char *)"Boss");
                cameraSwitch(CAMERA_FREE);
            }
            boss->health = MAX_HEALTH;
            break;
        case BOSS_ABOUT_TO_DIE:
            /* Plot a crash jump to the center below the arena, enter dying, and watch the fall. */
            SEND_DEATH(boss);
            vec3Copy(tasks->goal, boss->patrol[0]);
            tasks->goal[0] = boss->minX + (boss->maxX - boss->minX) / 2.0f;
            tasks->goal[1] = boss->minY + (boss->maxY - boss->minY) / 2.0f;
            tasks->goal[2] = boss->minZ - 20.0f;
            tasks->goalRadius = 6.0f;
            gBossHasNewGoal = 1;
            pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
            gBossJumpDuration = tasks->flatDistance / 10.0f;
            if (gBossJumpDuration < 2.0f) {
                gBossJumpDuration = 2.0f;
            }
            if (gBossJumpDuration > 4.0f) {
                gBossJumpDuration = 4.0f;
            }
            PLAN_JUMP(boss, tasks);
            gBossJumpPeak += RANDOM_BETWEEN(20.0f, 30.0f);
            /* PAL reads the same height slot set only in LIFTOFF. */
            if (height > 30.0f) {
                gBossJumpPeak += tasks->flatDistance / 10.0f > 20.0f ? tasks->flatDistance / 10.0f : 20.0f;
            }
            gBossJumpTime = 0.0f;
            gBossJumpStartHeight = POSITION(boss)[2];
            gBossHasNewGoal = 1;
            vec3Copy(gBossJumpEnd, tasks->goal);
            SUBTRACT3(gBossJumpDirection, tasks->goal, POSITION(boss));
            gBossJumpDirection[2] = 0.0f;
            vec3Normalize(gBossJumpDirection);
            bossJumpSetArc(gBossJumpDuration, POSITION(boss)[2], tasks->goal[2], gBossJumpPeak);
            bossSetState(boss, BOSS_DYING);
            player = actorFind(KIND_HUMAN, 0);
            if (player) {
                gCutsceneViewTarget = boss->matrix;
                vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 5.0f);
                vec3Copy(gCutsceneViewPosition, gBobaFettCutscenePlayerPlace);
                gCutsceneViewPosition[0] += 6.0f;
                gCutsceneViewPosition[2] += 10.0f;
                gCutsceneViewBoss = boss;
                gCutsceneTime = gBossJumpDuration - 0.1;
                vec3Copy(gCutscenePlayerPosition, gBobaFettCutscenePlayerPlace);
                gCutscenePlayerHeading = 90.0f;
                cameraSwitch(CAMERA_FREE);
            }
            break;
        }
        break;

    case BOSS_IG88:
        switch (state) {
        case BOSS_ACTIVE:
            /* Walk toward the current waypoint, or switch to jump, flee, fire, or turn on the spot first. */
            if (tasks->distance > tasks->goalRadius && (boss->linkFlag & LINK_JUMP)) {
                bossSetState(boss, BOSS_LIFTOFF);
                break;
            }
            if (gIg88RunawayWaypoint >= 0) {
                bossSetState(boss, BOSS_RUNAWAY);
                break;
            }
            if (boss->aim.distance < 10.0f) {
                bossSetState(boss, BOSS_FIRING);
                break;
            }
            boss->timer = RANDOM_RANGE(30.0f, 60.0f);
            PLAY(IG88_ACTION_WALK, gIg88Actions);
            boss->moveSpeed = 12.0f;
            STOP_TASK(0);
            if (tasks->distance > tasks->goalRadius) {
                break;
            }
            next = bossNextWaypoint(boss, boss->waypoints, boss->waypointCount, &link);
            if (boss->nextWaypoint != next) {
                SET_WAYPOINT(boss, tasks, next, link);
                FIND_TURN(boss, tasks, heading, turn);
                if (ABS(turn) >= 12.0f) {
                    bossSetState(boss, BOSS_TURNING);
                } else if (boss->linkFlag & LINK_JUMP) {
                    bossSetState(boss, BOSS_LIFTOFF);
                }
            }
            pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
            break;
        case BOSS_DYING:
            IGNORE_TARGET(boss);
            PLAY(IG88_ACTION_DIE, gIg88Actions);
            boss->timer = 120;
            boss->moveSpeed = 0.0f;
            MAKE_UNTOUCHABLE(boss);
            player = actorFind(KIND_HUMAN, 0);
            if (player) {
                vec3Copy(point, POSITION(player));
                point[2] += 6.0f;
                pointDropToGround(point, &gLastGroundDrop, 0.0f);
                COPY3(gCutscenePlayerPosition, point);
                gCutscenePlayerHeading = player->pose.angles[0];
                gCutsceneViewTarget = boss->matrix;
                vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 4.0f);
                vec3Set(point, 1.0f, 6.0f, 1.0f);
                mat4TransformPoint(point, point, boss->matrix);
                vec3Copy(ground, point);
                pointDropToGround(ground, &gLastGroundDrop, 6.0f);
                if (ground[2] > point[2]) {
                    point[2] = ground[2];
                }
                COPY3(gCutsceneViewPosition, point);
                gCutsceneViewBoss = boss;
                gCutsceneTime = 8.0f;
                cameraSwitch(CAMERA_FREE);
            }
            break;
        case BOSS_DEAD:
            IGNORE_TARGET(boss);
            SEND_DEATH(boss);
            break;
        case BOSS_FIRING:
            START_TASK(0);
            boss->timer = RANDOM_RANGE(30.0f, 60.0f);
            if (boss->aim.distance >= 20.0f) {
                boss->shots.gun = IG88_GUN_BLASTER;
            } else {
                boss->shots.gun = IG88_GUN_PULSE;
            }
            switch (boss->shots.gun) {
            case IG88_GUN_BLASTER:
                boss->timer = RANDOM_RANGE(30.0f, 60.0f);
                PLAY(IG88_ACTION_SHOOT, gIg88Actions);
                break;
            case IG88_GUN_PULSE:
                boss->timer = RANDOM_RANGE(30.0f, 60.0f);
                PLAY(IG88_ACTION_PULSE, gIg88Actions);
                break;
            }
            break;
        case BOSS_HIT:
            if (boss->health > 0.0f) {
                boss->flinchTime = 2.0f + (DIFFICULTY - 1) * 1.0f;
                PLAY(IG88_ACTION_HIT, gIg88Actions);
            }
            break;
        case BOSS_TURNING:
            STOP_TASK(0);
            PLAY(IG88_ACTION_AIM, gIg88Actions);
            boss->timer = 540;
            break;
        case BOSS_STANDING:
            /* Stand and pick the next waypoint toward the player, or follow the escape route. */
            boss->timer = RANDOM_RANGE(10.0f, 40.0f);
            if (gIg88RunawayWaypoint < 0) {
                START_TASK(0);
                boss->moveSpeed = 0.0f;
                PLAY(IG88_ACTION_STAND, gIg88Actions);
                next = bossNextWaypoint(boss, boss->waypoints, boss->waypointCount, &link);
                if (boss->nextWaypoint != next) {
                    SET_WAYPOINT(boss, tasks, next, link);
                }
                pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                break;
            }
            next = waypointFindNearest(boss->waypoints, boss->waypointCount, POSITION(boss), boss->area,
                                       &gBossNearestWaypoints);
            next = waypointFindNext(boss->waypoints, gBossPathSteps, &link, boss->waypointCount, next,
                                    gIg88RunawayWaypoint);
            if (boss->nextWaypoint != next) {
                SET_WAYPOINT(boss, tasks, next, link);
                FIND_TURN(boss, tasks, heading, turn);
                if (ABS(turn) > 12.0f) {
                    bossSetState(boss, BOSS_TURNING);
                } else if (boss->linkFlag & LINK_JUMP) {
                    bossSetState(boss, BOSS_LIFTOFF);
                } else {
                    bossSetState(boss, BOSS_RUNAWAY);
                }
            } else {
                boss->waypoint = boss->nextWaypoint;
                boss->nextWaypoint = next;
                boss->linkFlag = link;
                gIg88RunawayWaypoint = -1;
                bossSetState(boss, BOSS_ACTIVE);
            }
            break;
        case BOSS_LIFTOFF:
            /* Fire if the goal is the nearest waypoint. Otherwise turn as needed before jumping. */
            next = waypointFindNearest(boss->waypoints, boss->waypointCount, POSITION(boss), boss->area,
                                       &gBossNearestWaypoints);
            if (boss->nextWaypoint == next) {
                bossSetState(boss, BOSS_FIRING);
                break;
            }
            FIND_TURN(boss, tasks, heading, turn);
            if (ABS(turn) >= 12.0f) {
                bossSetState(boss, BOSS_TURNING);
                break;
            }
            STOP_TASK(0);
            gBossHasNewGoal = 1;
            pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
            gBossJumpDuration = tasks->flatDistance / 10.0f;
            if (gBossJumpDuration < 0.5) {
                gBossJumpDuration = 0.5f;
            }
            if (gBossJumpDuration > 4.0f) {
                gBossJumpDuration = 4.0f;
            }
            PLAN_JUMP(boss, tasks);
            gBossJumpPeak += 4.0f;
            START_JUMP(boss, tasks);
            PLAY(IG88_ACTION_LIFT_OFF, gIg88Actions);
            boss->timer = 10;
            break;
        case BOSS_LANDING:
            boss->timer = 120;
            PLAY(IG88_ACTION_FALL, gIg88Actions);
            break;
        case BOSS_STARTUP:
            STOP_TASK(0);
            boss->minZ = -7.9f;
            vec3Set(boss->pose.position, -62.65f, 13.77f, 17.58f);
            vec3Copy(POSITION(boss), boss->pose.position);
            boss->nextWaypoint = waypointFindNearest(boss->waypoints, boss->waypointCount, POSITION(boss), boss->area,
                                                     &gBossNearestWaypoints);
            vec3Copy(POSITION(boss), boss->waypoints[boss->nextWaypoint].position);
            mat4ToPose(boss->matrix, &boss->pose);
            nodeSetMatrix(boss->node, boss->matrix);
            next = bossNextWaypoint(boss, boss->waypoints, boss->waypointCount, &boss->linkFlag);
            vec3Copy(tasks->goal, boss->waypoints[next].position);
            gBossHasNewGoal = 1;
            boss->waypoint = boss->nextWaypoint;
            boss->nextWaypoint = next;
            pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
            boss->shots.introTime = 0.0f;
            boss->tasks.goalRadius = 1.0f;
            boss->health = MAX_HEALTH;
            gIg88RunawayWaypoint = -1;
            PLAY(IG88_ACTION_STAND, gIg88Actions);
            break;
        case BOSS_ABOUT_TO_DIE:
            bossSetState(boss, BOSS_DYING);
            break;
        case BOSS_RUNAWAY:
            /* Run at double speed toward a random waypoint at least 40 units away, turning or jumping as needed. */
            if (tasks->distance > tasks->goalRadius && (boss->linkFlag & LINK_JUMP)) {
                bossSetState(boss, BOSS_LIFTOFF);
                break;
            }
            boss->timer = RANDOM_RANGE(180.0f, 360.0f);
            PLAY(IG88_ACTION_WALK, gIg88Actions);
            boss->moveSpeed = 24.0f;
            STOP_TASK(0);
            if (gIg88RunawayWaypoint < 0) {
                distance = 0.0f;
                while (distance < 40.0f) {
                    gIg88RunawayWaypoint = RANDOM_RANGE(0, boss->waypointCount - 1);
                    vec3Subtract(point, boss->waypoints[gIg88RunawayWaypoint].position, POSITION(boss));
                    distance = vec3Length(point);
                }
            }
            if (tasks->distance > tasks->goalRadius) {
                break;
            }
            next = waypointFindNearest(boss->waypoints, boss->waypointCount, POSITION(boss), boss->area,
                                       &gBossNearestWaypoints);
            next = waypointFindNext(boss->waypoints, gBossPathSteps, &link, boss->waypointCount, next,
                                    gIg88RunawayWaypoint);
            if (boss->nextWaypoint != next) {
                SET_WAYPOINT(boss, tasks, next, link);
                FIND_TURN(boss, tasks, heading, turn);
                if (ABS(turn) > 12.0f) {
                    bossSetState(boss, BOSS_TURNING);
                } else if (boss->linkFlag & LINK_JUMP) {
                    bossSetState(boss, BOSS_LIFTOFF);
                }
            } else {
                boss->waypoint = boss->nextWaypoint;
                boss->nextWaypoint = next;
                pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
                gIg88RunawayWaypoint = -1;
                bossSetState(boss, BOSS_STANDING);
            }
            pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
            break;
        }
        break;

    case BOSS_GLADIATOR:
        switch (state) {
        case BOSS_ACTIVE:
            command[0] = MESSAGE_MOVE_START;
            actorSendAll(KIND_HUMAN, command);
            boss->timer = RANDOM_RANGE(30.0f, 60.0f);
            switch (boss->stage) {
            case GLADIATOR_STAGE_WALK:
                START_TASK(0);
                vec3Copy(boss->heading, boss->matrix[1]);
                boss->turnSpeed = 1.0f;
                PLAY(GLADIATOR_ACTION_WALK, gGladiatorActions);
                break;
            case GLADIATOR_STAGE_HOVER:
                STOP_TASK(0);
                if (SEES_PLAYER(boss)) {
                    vec3Copy(tasks->goal, POSITION(boss->aim.target));
                    tasks->goal[2] = POSITION(boss)[2];
                    pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
                }
                boss->turnSpeed = 3.0f;
                break;
            case GLADIATOR_STAGE_HEAD:
                STOP_TASK(0);
                vec3Copy(boss->heading, boss->matrix[1]);
                boss->turnSpeed = 6.0f;
                break;
            }
            break;
        case BOSS_CRASHING:
            STOP_TASK(0);
            break;
        case BOSS_DYING:
            STOP_TASK(0);
            switch (boss->stage) {
            case GLADIATOR_STAGE_WALK:
                boss->timer = 60;
                break;
            case GLADIATOR_STAGE_HOVER:
                boss->timer = 60;
                break;
            case GLADIATOR_STAGE_HEAD:
                boss->timer = 60;
                START_SPARKS(boss);
                break;
            case GLADIATOR_STAGE_GONE:
                boss->timer = 60;
                EXPLOSION_SOUND();
                MAKE_UNTOUCHABLE(boss);
                break;
            }
            boss->sparkTime = 0;
            START_SPARKS(boss);
            break;
        case BOSS_DEAD:
            SEND_DEATH(boss);
            IGNORE_TARGET(boss);
            break;
        case BOSS_STANDING:
        case BOSS_FIRING:
            /* Hold fire while cooling down, else pick a weapon by range and stage and raise the arms. */
            vec3Copy(boss->heading, boss->matrix[1]);
            if (gGladiatorHoldFireTime > 0.0f) {
                bossSetState(boss, BOSS_ACTIVE);
                break;
            }
            if (boss->stage != GLADIATOR_STAGE_HEAD) {
                STOP_TASK(0);
            }
            gGladiatorBeamTime = 0.0f;
            gGladiatorBeamAngle = 0.0f;
            if (RANDOM() < 0.5) {
                boss->shots.gun = GLADIATOR_GUN_BEAM;
            } else if (boss->aim.distance >= 30.0f) {
                if (RANDOM() > 0.6) {
                    boss->shots.gun = GLADIATOR_GUN_MISSILES;
                } else {
                    boss->shots.gun = GLADIATOR_GUN_FLAME;
                }
            } else if (boss->aim.distance >= 20.0f) {
                if (RANDOM() > 0.3) {
                    boss->shots.gun = GLADIATOR_GUN_BEAM;
                } else {
                    boss->shots.gun = GLADIATOR_GUN_PULSE;
                }
            } else {
                if (RANDOM() > 0.6) {
                    boss->shots.gun = GLADIATOR_GUN_FLAME;
                } else {
                    boss->shots.gun = GLADIATOR_GUN_PULSE;
                }
            }
            if (boss->stage == GLADIATOR_STAGE_HEAD) {
                boss->shots.gun = GLADIATOR_GUN_BEAM;
            }
            switch (boss->shots.gun) {
            case GLADIATOR_GUN_BEAM:
                boss->timer = RANDOM_RANGE(60.0f, 120.0f);
                if (boss->stage == GLADIATOR_STAGE_HEAD) {
                    boss->timer = RANDOM_RANGE(120.0f, 300.0f);
                }
                break;
            case GLADIATOR_GUN_FLAME:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                boss->timer *= 0.5;
                break;
            case GLADIATOR_GUN_MISSILES:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                boss->timer *= 0.5;
                break;
            case GLADIATOR_GUN_PULSE:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                boss->timer *= 0.5;
                break;
            }
            if (previous != BOSS_FIRING) {
                PLAY(GLADIATOR_ACTION_RAISE, gGladiatorActions);
            }
            boss->moveSpeed = 0.0f;
            if (boss->stage == GLADIATOR_STAGE_HOVER) {
                vec3Copy(tasks->goal, POSITION(boss->aim.target));
                tasks->goal[2] = POSITION(boss)[2];
                pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
            }
            break;
        case BOSS_TURNING:
            if (boss->stage == GLADIATOR_STAGE_HEAD && SEES_PLAYER(boss)) {
                bossSetState(boss, BOSS_FIRING);
                break;
            }
            STOP_TASK(0);
            break;
        case BOSS_STARTUP:
            command[0] = MESSAGE_MOVE_START;
            actorSendAll(KIND_HUMAN, command);
            vec3Copy(tasks->goal, gGladiatorRoomCenter);
            ALLOW_TARGET(boss);
            MAKE_UNTOUCHABLE(boss);
            STOP_TASK(0);
            player = actorFind(KIND_HUMAN, 0);
            switch (boss->stage) {
            case GLADIATOR_STAGE_WALK:
                /* Place the player at the room center and start the 16-second opening view and boss music. */
                gScreenBlackFrames = 2;
                if (player) {
                    COPY3(gCutscenePlayerPosition, gGladiatorRoomCenter);
                    vec3Subtract(point, POSITION(boss), gCutscenePlayerPosition);
                    gCutscenePlayerHeading = atan2Degrees(-point[0], point[1]);
                    gCutsceneViewTarget = boss->matrix;
                    COPY3(gCutsceneViewPosition, gGladiatorRoomCenter);
                    /* PAL uses the place of ground for this offset too. */
                    vec3Set(ground, 10.0f, -20.0f, 6.0f);
                    vec3Add(gCutsceneViewPosition, gCutsceneViewPosition, ground);
                    vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 0.0f);
                    gCutsceneViewBoss = boss;
                    gCutsceneTime = 16.0f;
                    musicSelect((const unsigned char *)"Boss");
                    cameraSwitch(CAMERA_FREE);
                }
                boss->pose.position[2] = boss->patrol[0][2];
                mat4FromPose(boss->matrix, &boss->pose);
                break;
            case GLADIATOR_STAGE_HOVER:
                /* Refill health, rise into the hover stage, hold fire for 10 seconds, and sweep the camera up.
                 * bossTakeDamage caps the refill at MAX_HEALTH and uses the same limit for the health display. */
                STOP_TASK(0);
                boss->timer = 60;
                boss->health = MAX_HEALTH;
                soundPlay(SOUND_RUMBLE, 6, 0.1625f, 32700, 0);
                soundPlay(SOUND_RUMBLE, 6, 0.0875f, 32700, 0);
                soundPlay(SOUND_RUMBLE, 6, 0.0375f, 32700, 0);
                soundPlay(SOUND_RUMBLE, 6, 0.0125f, 32700, 0);
                vec3AddScaled(POSITION(boss), POSITION(boss), 21.3256f, boss->matrix[1]);
                gGladiatorDescent.descent = 0.0f;
                PLAY(GLADIATOR_ACTION_RISE, gGladiatorActions);
                gGladiatorHoldFireTime = 10.0f;
                gScreenBlackFrames = 2;
                tasks->goalRadius = 1.0f;
                if (player) {
                    Vec3 from, to, targetFrom;

                    vec3Copy(from, POSITION(boss));
                    from[2] += 1.0f;
                    vec3Copy(targetFrom, from);
                    vec3Copy(endTarget, from);
                    endTarget[2] += 15.0f;
                    from[0] += 15.0f;
                    vec3Copy(to, from);
                    to[2] += 20.0f;
                    cameraPathSet(player, CAMERA_PATH_OWN, from, to, targetFrom, endTarget);
                    cameraPathStart((Human *)player, CAMERA_PATH_OWN, 6.0f, 1.0f);
                }
                boss->minFacing = -1.0f;
                soundPlay(SOUND_RUMBLE, 7, 0.2f, 32000, 0);
                break;
            case GLADIATOR_STAGE_HEAD:
                /* Build 52 waypoints for the head, hide the arms and most of the body, refill health and pan up. */
                boss->waypoints = gGladiatorWaypoints;
                waypointBuild(boss->waypoints, gGladiatorWaypointPlaces, gGladiatorWaypointLinks, GLAD_WAYPOINT_COUNT);
                boss->waypointCount = GLAD_WAYPOINT_COUNT;
                gGladiatorDescent.descent = 0.0f;
                gGladiatorHoldFireTime = 9.0f;
                PLAY(GLADIATOR_ACTION_RAISE, gGladiatorActions);

                /* The arms and most of the body go. */
                HIDE_NODE(boss->nodes[GLADIATOR_PART_ARM_1]);
                boss->nodes[GLADIATOR_PART_ARM_1] = 0;
                MAKE_UNTOUCHABLE((Actor *)boss->partActors[GLADIATOR_PART_ARM_1]);
                HIDE_NODE(boss->nodes[GLADIATOR_PART_ARM_2]);
                boss->nodes[GLADIATOR_PART_ARM_2] = 0;
                MAKE_UNTOUCHABLE((Actor *)boss->partActors[GLADIATOR_PART_ARM_2]);
                HIDE_NODE(boss->nodes[GLADIATOR_PART_BODY]);
                node = nodeGetChild(boss->nodes[GLADIATOR_PART_BODY], 0);
                HIDE_NODE(node);
                node = nodeGetChild(boss->nodes[GLADIATOR_PART_BODY], 1);
                HIDE_NODE(node);
                node = nodeGetChild(boss->nodes[GLADIATOR_PART_BODY], 2);
                SHOW_NODE(node);
                node = nodeGetChild(boss->nodes[GLADIATOR_PART_BODY], 3);
                HIDE_NODE(node);
                node = nodeGetChild(boss->nodes[GLADIATOR_PART_PELVIS], 3);
                HIDE_NODE(node);
                MAKE_UNTOUCHABLE((Actor *)boss->partActors[GLADIATOR_PART_BODY]);

                boss->health = MAX_HEALTH;
                boss->timer = 60;
                next = bossNextWaypoint(boss, boss->waypoints, GLAD_WAYPOINT_COUNT, &boss->linkFlag);
                vec3Copy(tasks->goal, boss->waypoints[next].position);
                pointDropToGround(tasks->goal, &gLastGroundDrop, 30.0f);
                gBossHasNewGoal = 1;
                boss->waypoint = next;
                boss->nextWaypoint = next;
                pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
                gScreenBlackFrames = 2;
                tasks->goalRadius = 1.0f;
                if (player) {
                    Vec3 from, to, targetFrom, targetTo;

                    vec3Copy(from, POSITION(boss));
                    from[2] += 5.0f;
                    vec3Copy(targetFrom, from);
                    targetFrom[2] += 1.0f;
                    vec3Copy(targetTo, targetFrom);
                    targetTo[2] += 10.0f;
                    from[0] += 15.0f;
                    vec3Copy(to, from);
                    to[2] += 20.0f;
                    cameraPathSet(player, CAMERA_PATH_OWN, from, to, targetFrom, targetTo);
                    cameraPathStart((Human *)player, CAMERA_PATH_OWN, 6.0f, 1.0f);
                }
                break;
            case GLADIATOR_STAGE_GONE:
                /* Hide the ruined head, trigger the final blasts and sounds, and pan the camera over them. */
                IGNORE_TARGET(boss);
                boss->timer = 60;
                HIDE_BOSS_NODE(boss->node);
                boss->node = 0;
                vec3Set(velocity, 0.0f, 0.0f, 0.0f);
                vec3Copy(point, POSITION(boss));
                point[2] += 20.0f;
                particleAddType(PARTICLE_TYPE_GLADIATOR_END_1, point, 0, velocity, 0, boss->area, boss);
                particleAddType(PARTICLE_TYPE_GLADIATOR_END_2, point, 0, velocity, 0, boss->area, boss);
                soundPlay(SOUND_DISRUPTOR, 7, 0.05f, 32000, 0);
                soundPlay(SOUND_DISRUPTOR, 7, 0.15f, 32000, 0);
                soundPlay(SOUND_DISRUPTOR, 7, 0.25f, 32000, 0);
                soundPlay(SOUND_DISRUPTOR, 7, 0.35f, 32000, 0);
                gScreenBlackFrames = 2;
                if (player) {
                    Vec3 from, to, targetFrom, targetTo;

                    vec3Copy(from, POSITION(boss));
                    from[2] += 20.0f;
                    vec3Copy(targetFrom, from);
                    targetFrom[2] += 1.0f;
                    vec3Copy(targetTo, targetFrom);
                    targetTo[2] += 10.0f;
                    from[0] += 15.0f;
                    vec3Copy(to, from);
                    to[2] += 20.0f;
                    cameraPathSet(player, CAMERA_PATH_OWN, from, to, targetFrom, targetTo);
                    cameraPathStart((Human *)player, CAMERA_PATH_OWN, 6.0f, 1.0f);
                }
                break;
            }
            if (boss->stage != GLADIATOR_STAGE_GONE) {
                boss->health = MAX_HEALTH;
            }
            break;
        case BOSS_ABOUT_TO_DIE:
            /* Stop and hide the shadow. The walking gladiator faces the center for the four-second fall scene. */
            STOP_TASK(0);
            boss->moveSpeed = 0.0f;
            IGNORE_TARGET(boss);
            switch (boss->stage) {
            case GLADIATOR_STAGE_WALK:
                PLAY(GLADIATOR_ACTION_DIE, gGladiatorActions);
                boss->timer = 120;
                vec3Subtract(point, gGladiatorRoomCenter, POSITION(boss));
                point[2] = 0.0f;
                vec3Normalize(point);
                boss->pose.angles[0] = atan2Degrees(-point[0], point[1]);
                mat4FromPose(boss->matrix, &boss->pose);
                gScreenBlackFrames = 2;
                player = boss->aim.target;
                if (player) {
                    gCutsceneViewTarget = boss->matrix;
                    vec3Set(gCutsceneViewOffset, 0.0f, 5.0f, 0.0f);
                    vec3Set(point, 10.0f, 50.0f, 5.0f);
                    mat4TransformPoint(gCutsceneViewPosition, point, boss->matrix);
                    vec3Set(point, 10.0f, 40.0f, 0.0f);
                    mat4TransformPoint(gCutscenePlayerPosition, point, boss->matrix);
                    point[2] = POSITION(player)[2];
                    gCutscenePlayerHeading = 180.0f - boss->pose.angles[0];
                    gCutsceneViewBoss = boss;
                    gCutsceneTime = 4.0f;
                    cameraSwitch(CAMERA_FREE);
                }
                break;
            case GLADIATOR_STAGE_HOVER:
                boss->timer = 60;
                break;
            case GLADIATOR_STAGE_HEAD:
                boss->sparkTime = 0;
                sparksStart(boss->sparks, boss->sparkVelocities, 4, 4, boss->sparkTime, 30.0f);
                boss->timer = 60;
                break;
            }
            if (boss->shadowNode) {
                HIDE_NODE(boss->shadowNode);
                boss->shadowNode = 0;
            }
            break;
        }
        break;

    case BOSS_LOADER:
        switch (state) {
        case BOSS_ACTIVE:
            boss->moveSpeed = 10.0f + DIFFICULTY * 2;
            if (gLoaderDroidLiftFrames == 0) {
                gLoaderDroidLiftFrames = 15;
            }
            gLoaderDroidLiftStep = -0.06f;
            break;
        case BOSS_ASLEEP:
            STOP_TASK(0);
            nodeGetMatrix(boss->node, boss->matrix);
            POSITION(boss)[2] = boss->minZ + 3.485f;
            nodeSetMatrix(boss->node, boss->matrix);
            ALLOW_TARGET(boss);
            break;
        case BOSS_DYING:
            STOP_TASK(0);
            IGNORE_TARGET(boss);
            break;
        case BOSS_DEAD:
            STOP_TASK(0);
            IGNORE_TARGET(boss);
            MAKE_UNTOUCHABLE(boss);
            DISABLE_PARTS(boss);
            HIDE_BOSS_NODE(boss->shadowNode);
            SEND_DEATH(boss);
            message[0] = MESSAGE_DIE;
            actorSendAll(KIND_TROOPER, message);
            gCutsceneTime = 0.0f;
            player = actorFind(KIND_HUMAN, 0);
            if (player) {
                cameraPathStart((Human *)player, CAMERA_PATH_LOADER_DEAD, 5.0f, 2.0f);
            }
            break;
        case BOSS_FIRING:
            boss->moveSpeed = 0.0f;
            boss->timer = 60;
            if (gLoaderDroidLiftFrames == 0) {
                gLoaderDroidLiftFrames = 15;
            }
            gLoaderDroidLiftStep = 0.06f;
            break;
        case BOSS_STARTUP:
            /* Reset health and lowered torso height, then start boss music and the 6-second intro view. */
            nodeGetMatrix(boss->node, boss->matrix);
            mat4ToPose(boss->matrix, &boss->pose);
            vec3Copy(boss->heading, boss->matrix[1]);
            boss->timer = 120;
            boss->shots.introTime = 0.0f;
            boss->moveSpeed = 0.0f;
            ALLOW_TARGET(boss);
            START_TASK(0);
            player = actorFind(KIND_HUMAN, 0);
            if (player) {
                vec3Set(gCutscenePlayerPosition, 150.0f, 8.0f, 0.2f);
                gCutscenePlayerHeading = 90.0f;
                gCutsceneViewTarget = boss->matrix;
                vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 10.0f);
                gCutsceneViewBoss = boss;
                gCutsceneTime = 6.0f;
                musicSelect((const unsigned char *)"Boss");
                cameraSwitch(CAMERA_FREE);
            }
            boss->health = MAX_HEALTH;
            boss->turnSpeed = 0.75f;
            gLoaderDroidArmIndex = 0;
            D_800DF710 = 0;
            nodeGetMatrix(boss->nodes[LOADER_PART_LIFT], boss->parts[LOADER_PART_LIFT]);
            boss->parts[LOADER_PART_LIFT][3][2] = 6.5f;
            nodeSetMatrix(boss->nodes[LOADER_PART_LIFT], boss->parts[LOADER_PART_LIFT]);
            nodeGetMatrix(boss->nodes[LOADER_PART_WEAK_SPOT], boss->parts[LOADER_PART_WEAK_SPOT]);
            boss->parts[LOADER_PART_WEAK_SPOT][3][2] = 2.0f;
            nodeSetMatrix(boss->nodes[LOADER_PART_WEAK_SPOT], boss->parts[LOADER_PART_WEAK_SPOT]);
            break;
        case BOSS_ABOUT_TO_DIE:
            STOP_TASK(0);
            boss->timer = 0;
            START_SPARKS(boss);
            vec3Set(gCutscenePlayerPosition, 0.0f, 0.0f, -1000.0f);
            gCutsceneViewTarget = boss->matrix;
            vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 10.0f);
            cameraY = RANDOM_SIGNED() * 5.0f;
            cameraY += cameraY > 0.0f ? 5 : -5;
            cameraX = RANDOM_RANGE(10.0f, 15.0f);
            vec3Set(point, cameraX, cameraY, RANDOM_RANGE(0.0f, 10.0f) + 10.0f);
            mat4TransformPoint(point, point, boss->matrix);
            vec3Copy(gCutsceneViewPosition, point);
            gCutsceneViewBoss = boss;
            gCutsceneTime = 5.0f;
            cameraSwitch(CAMERA_FREE);
            break;
        }
        break;
    }
}

/* Bosses at the start, the damage they take, and hits with the body. */

#define FRAME_TIME (1.0f / 30.0f)

/* Sets up a boss's tasks, actions and part health, then puts it to sleep. Unused in PAL (levels arrive set up). */
void bossSetup(Boss *boss)
{
    TaskList *tasks = &boss->tasks;
    int i;
    Mat4 turn;

    taskListReset(tasks);
    boss->tasks.limit = 100;
    boss->tasks.minPriority = LOWEST_PRIORITY;
    boss->tasks.mask = TASK_MASK_ALL;
    boss->aim.target = actorGet(KIND_HUMAN, 0);
    boss->radius = 0.01f;
    boss->hitRadius = 0.01f;
    boss->bottom = 0.0f;
    boss->top = 0.0f;

    /* Set up each boss's tasks and the clips, part health or body hitbox it needs. */
    switch (boss->name) {
    case BOSS_ATST:
        boss->strideLength = 18.0f;
        actionStartIndexed(ATST_BOSS_ACTION_WALK, 0, &boss->action, &boss->motion, gAtstBossActions);
        tasks->tasks[0].values[0] = 1.0f;
        tasks->tasks[0].values[1] = 2.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = TASK_TURN;
        boss->moveSpeed = 0.0f;
        for (i = 0; i < 7; i++) {
            boss->partHealth[i] = 100.0f;
        }
        vec3Copy(tasks->goal, boss->home->propPose.position);
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].values[1] = 5.0f;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = FRAME_TIME;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = TASK_IDLE;
        break;
    case BOSS_GLADIATOR:
        boss->strideLength = 5.0f;
        tasks->tasks[0].values[0] = 1.0f;
        tasks->tasks[0].values[1] = 6.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = TASK_TURN;
        boss->moveSpeed = 0.0f;
        for (i = 0; i < 9; i++) {
            boss->partHealth[i] = 100.0f;
        }
        vec3Copy(tasks->goal, boss->home->propPose.position);
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].values[1] = 5.0f;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = FRAME_TIME;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = TASK_IDLE;
        actionStartIndexed(GLADIATOR_ACTION_WALK, 0, &boss->action, &boss->motion, gGladiatorActions);
        boss->stage = GLADIATOR_STAGE_WALK;
        break;
    case BOSS_IG88:
        /* Give IG-88 a body hitbox and hide its shadow. Its active turn task skips the turn. */
        boss->strideLength = 5.0f;
        tasks->tasks[0].values[0] = 0;
        tasks->tasks[0].values[1] = 12.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = TASK_TURN;
        for (i = 0; i < 1; i++) {
            boss->partHealth[i] = 100.0f;
        }
        vec3Copy(tasks->goal, boss->home->propPose.position);
        gBossHasNewGoal = 1;
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].values[1] = 5.0f;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = FRAME_TIME;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = TASK_IDLE;
        actionStartIndexed(IG88_ACTION_WALK, 0, &boss->action, &boss->motion, gIg88Actions);
        boss->radius = 2.5f;
        boss->hitRadius = 2.5f;
        boss->moveSpeed = 4.0f;
        boss->bottom = 0.0f;
        boss->top = 8.0f;
        if (boss->shadowNode != 0) {
            HIDE_NODE(boss->shadowNode);
        }
        boss->shadowNode = 0;
        break;
    case BOSS_LOADER:
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = 0.2f;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = TASK_CHASE;
        tasks->tasks[3].values[0] = 0;
        tasks->tasks[3].values[1] = 5.0f;
        tasks->tasks[3].priority = 0;
        tasks->tasks[3].unk1C = 0;
        tasks->tasks[3].last = tasks->time;
        tasks->tasks[3].interval = FRAME_TIME;
        tasks->tasks[3].flags = TASK_ACTIVE;
        tasks->tasks[3].kind = TASK_IDLE;
        boss->moveSpeed = 3.0f;
        for (i = 0; i < PART_COUNT; i++) {
            boss->partHealth[i] = 100.0f;
        }
        tasks->goalRadius = 6.0f;
        break;
    case BOSS_BOBA_FETT:
        /* Turn Boba Fett around by 180 degrees and give him a direct body hitbox and 2-degree turn. */
        actionStartIndexed(BOBA_ACTION_STAND, 0, &boss->action, &boss->motion, gBobaFettActions);
        boss->moveSpeed = 8.0f;
        tasks->tasks[0].values[0] = 1.0f;
        tasks->tasks[0].values[1] = 2.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = TASK_TURN;
        mat4FromAngles(turn, 180.0f, 0, 0);
        nodeGetMatrix(boss->node, boss->matrix);
        mat4PreMultiply(boss->matrix, turn);
        nodeSetMatrix(boss->node, boss->matrix);
        boss->radius = 2.5f;
        boss->hitRadius = 2.5f;
        boss->bottom = 0.0f;
        boss->top = 6.0f;
        break;
    case BOSS_SLAVE_ONE:
        /* Pitch Slave One 90 degrees upright, chase every 0.2 seconds, and give 12 parts 100 health. */
        tasks->tasks[0].values[0] = 0;
        tasks->tasks[0].values[1] = 1.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = TASK_TURN;
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = 0.2f;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = TASK_CHASE;
        boss->moveSpeed = 0.0f;
        vec3Copy(tasks->goal, boss->home->propPose.position);
        tasks->goal[2] += 20.0f;
        vec3Set(tasks->toGoal, 0, 0, 0);
        tasks->goalRadius = 0.1f;
        for (i = 0; i < 12; i++) {
            boss->partHealth[i] = 100.0f;
        }
        mat4FromAngles(turn, 0, 90.0f, 0);
        nodeGetMatrix(boss->node, boss->matrix);
        mat4PreMultiply(boss->matrix, turn);
        nodeSetMatrix(boss->node, boss->matrix);
        break;
    default:
        boss->moveSpeed = 0.0f;
        break;
    }
    bossSetState(boss, BOSS_ASLEEP);
}

/* An empty routine that nothing calls. */
void func_80046CE4(void)
{
}

#define MAX_DAMAGE BY_DIFFICULTY(40, 35, 30)

/* Takes the damage of this frame off the health and tells the player's display. */
void bossTakeDamage(Boss *boss)
{
    HealthMessage message;
    float before;
    Actor *player;              /* guess: this and pitch, the frame has room for them */
    float pitch;

    if (boss->health > MAX_HEALTH) {
        boss->health = MAX_HEALTH;
    }
    before = boss->health;
    if (boss->damage <= 0.0f) {
        return;
    }
    if (boss->damage > MAX_DAMAGE) {
        boss->damage = MAX_DAMAGE;
    }
    if (boss->name == BOSS_GLADIATOR && boss->damage > MAX_DAMAGE * 0.15f) {
        boss->damage = MAX_DAMAGE * 0.15f;
    }
    if (boss->name == BOSS_LOADER && boss->damage > MAX_DAMAGE * 0.5f) {
        boss->damage = MAX_DAMAGE * 0.5f;
    }
    boss->health -= boss->damage;
    boss->damage = 0.0f;
    if (before != boss->health && before >= 0.0f) {
        message.kind = MESSAGE_BOSS_HEALTH;
        message.name = boss->name;
        message.part = boss->health >= 1.0f ? boss->health / MAX_HEALTH : 0.0f;
        player = actorGet(KIND_HUMAN, 0);
        actorSend(player, &message);
    }
    if (gBossHitSoundTime <= 0.0f) {
        pitch = PITCH(0.75, 1.25, 0.25);
        soundPlayAt(SOUND_HIT, 6, pitch, 24000, boss->matrix[3], 0);
        gBossHitSoundTime = 0.2f;
    } else {
        gBossHitSoundTime -= gFrameSeconds;
    }
}

/*
 * Hurts the target while it touches the boss. Returns 1 if it did. 'boba' flies off then.
 * guess: the names position, target and strength. The instructions are the same without them, but the original's frame
 * has room for two locals above the message besides tasks and for two or three below it. Without reached IDO drops the
 * comparison at the end of the first case.
 */
int bossHurtTargetOnTouch(Boss *boss)
{
    TaskList *tasks = &boss->tasks;
    int reached;
    Actor *target;
    DirectedShot message;
    float *position;
    float strength;

    if (boss != 0 && (boss->flags & ACTOR_IGNORED)) {
        return 0;
    }

    /* Four bosses deal damage on contact. The AT-ST and Slave One skip this check. */
    switch (boss->name) {
    case BOSS_IG88:
        /* Hurt the target within 6 units and turn non-solid until it moves back outside that range. */
        if (boss->aim.distance < 6.0f) {
            MAKE_UNTOUCHABLE(boss);
            position = boss->matrix[3];
            strength = 0.5f;
            message.hit.kind = MESSAGE_SHOT;
            message.hit.sender = (Actor *)boss;
            message.hit.flags = SHOT_BY_ENEMY;
            message.hit.position = position;
            message.hit.normal = 0;
            message.hit.strength = strength;
            message.hit.part = 0;
            message.direction = position;
            target = boss->aim.target;
            actorSend(target, &message);
            reached = tasks->distance < tasks->goalRadius;
            if (reached) { /* guess: empty. The original compares, branches and does nothing. */
            }
            return 1;
        }
        MAKE_SOLID(boss);
        return 0;
    case BOSS_BOBA_FETT:
        if (boss->aim.distance < 5.0f) {
            bossSetState(boss, BOSS_LIFTOFF);
            position = boss->matrix[3];
            strength = 0.5f;
            message.hit.kind = MESSAGE_SHOT;
            message.hit.sender = (Actor *)boss;
            message.hit.flags = SHOT_BY_ENEMY;
            message.hit.position = position;
            message.hit.normal = 0;
            message.hit.strength = strength;
            message.hit.part = 0;
            message.direction = position;
            target = boss->aim.target;
            actorSend(target, &message);
            return 1;
        }
        return 0;
    case BOSS_LOADER:
        if (boss->aim.distance < 8.0f) {
            position = boss->matrix[3];
            strength = 0.5f;
            message.hit.kind = MESSAGE_SHOT;
            message.hit.sender = (Actor *)boss;
            message.hit.flags = SHOT_BY_ENEMY;
            message.hit.position = position;
            message.hit.normal = 0;
            message.hit.strength = strength;
            message.hit.part = 0;
            message.direction = position;
            target = boss->aim.target;
            actorSend(target, &message);
            return 1;
        }
        return 0;
    case BOSS_GLADIATOR:
        if (boss->stage == GLADIATOR_STAGE_WALK && boss->aim.distance < 5.0f) {
            position = boss->matrix[3];
            strength = 0.5f;
            message.hit.kind = MESSAGE_SHOT;
            message.hit.sender = (Actor *)boss;
            message.hit.flags = SHOT_BY_ENEMY;
            message.hit.position = position;
            message.hit.normal = 0;
            message.hit.strength = strength;
            message.hit.part = 0;
            message.direction = position;
            target = boss->aim.target;
            actorSend(target, &message);
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}

/* An empty routine that nothing calls. */
void func_80047364(void)
{
}

#undef PLAY
#undef FIRE_ARM_RAY

/* What each boss decides in its present state. */

/* guess: both effects scatter particles around the turret translation. */
#define SCATTER_AT_TURRET(b) { \
    turret = (b)->turret[3]; \
    COPY3(place, turret); \
    place[0] += (RANDOM() - 0.5) * scatter; \
    place[1] += (RANDOM() - 0.5) * scatter; \
    place[2] += (RANDOM() - 0.5) * scatter; \
}

/* 'ATST' may only stop in two places of its walk, when both feet are down. guess: the feet */
#define ATST_BOSS_MAY_STOP(b) \
    (DISTANCE((b)->clipTime, firstStep) <= stepTolerance || DISTANCE((b)->clipTime, secondStep) <= stepTolerance)

/* Decisions of 'ATST': walks to the player, stops when close ahead, turns back at the edge of its room. */
void atstBossDecide(Boss *boss)
{
    float pitch;
    float smokeSize;
    float roll;
    Vec3 place;
    const float *turret;
    int bossCount;
    int seen;
    float x;
    float y;
    Vec3 center;
    Vec3 forward;
    Vec3 toCenter;
    Vec3 position;

    /* guess: local limits for facing, distance and stopping within the step. */
    const float rearFacing = -0.866f;
    const double frontFacing = 0.087155;
    const float centerFacing = 0.7071f;
    const float thinkThreshold = 0.98f;

    const float firstStep = 18.0f;
    const float secondStep = 36.0f;
    const double stepTolerance = 0.5;

    const double scatter = 5.0;
    const double minSmokeSize = 6.0;

    const float standRange = 40.0f;
    const float sightRange = 400.0f;
    const float wakeRange = 80.0f;

    switch (boss->state) {
    case BOSS_ACTIVE:
        /* Stop in stride when the player is ahead, or rarely pause to think if they slip behind. */
        boss->timer--;
        if (gCutsceneTime <= 0.0f) {
            if (boss->timer == 0) {
                if (boss->aim.flatFacing < rearFacing && RANDOM() > thinkThreshold && !SEES(boss, KIND_BOX)) {
                    bossSetState(boss, BOSS_THINKING);
                } else {
                    boss->timer = 20;
                }
            } else if (boss->aim.flatFacing > frontFacing) {
                if (ATST_BOSS_MAY_STOP(boss)) {
                    bossSetState(boss, BOSS_STANDING);
                }
            } else if (boss->aim.flatFacing < rearFacing) {
                roll = RANDOM();
                if (roll > thinkThreshold) {
                    bossSetState(boss, BOSS_THINKING);
                }
            }
        }

        /* Turn back toward the center if walking carried the AT-ST past its room bounds. */
        if (boss->state != BOSS_STANDING) {
            x = boss->matrix[3][0];
            if (x > boss->maxX) {
                bossSetState(boss, BOSS_TURNING);
            }
            if (x < boss->minX) {
                bossSetState(boss, BOSS_TURNING);
            }
            y = boss->matrix[3][1];
            if (y > boss->maxY) {
                bossSetState(boss, BOSS_TURNING);
            }
            if (y < boss->minY) {
                bossSetState(boss, BOSS_TURNING);
            }
        }
        /* and on */
    case BOSS_FIRING:
        boss->timer--;
        soundPlayAt(SOUND_ATST, 5, 0.375f, 32000, POSITION(boss), 1);
        break;
    case BOSS_STANDING:
        if (boss->aim.flatFacing < rearFacing && RANDOM() > thinkThreshold) {
            bossSetState(boss, BOSS_THINKING);
        } else if (boss->aim.flatFacing < frontFacing) {
            bossSetState(boss, BOSS_ACTIVE);
        } else if (boss->aim.distance > standRange || !SEES(boss, KIND_BOX)) {
            bossSetState(boss, BOSS_ACTIVE);
        }
        break;
    case BOSS_TURNING:
        /* Turn 2 degrees a frame toward the room center while outside bounds, or stop if facing the player.
         * bossTaskTurn normally turns the walker toward its target and skips this state. */
        boss->timer--;
        soundPlayAt(SOUND_ATST, 5, 0.375f, 32000, POSITION(boss), 1);
        mat4GetRowVec3(boss->matrix, 1, forward);
        mat4GetRowVec3(boss->matrix, 3, position);
        center[0] = boss->minX + (boss->maxX - boss->minX) / 2;
        center[1] = boss->minY + (boss->maxY - boss->minY) / 2;
        center[2] = 0.0f;
        toCenter[0] = center[0] - position[0];
        toCenter[1] = center[1] - position[1];
        toCenter[2] = center[2] - position[2];
        gBossCenterDistance = vec3Length(toCenter);
        vec3Normalize(toCenter);
        gBossCenterFacing = vec3Dot(forward, toCenter);
        gBossCenterSide = toCenter[0] * forward[1] - toCenter[1] * forward[0];
        x = boss->matrix[3][0];
        y = boss->matrix[3][1];
        if (gBossCenterFacing < centerFacing
            && (x > boss->maxX || x < boss->minX || y > boss->maxY || y < boss->minY)) {
            boss->pose.angles[0] += gBossCenterSide < 0.0f ? 2.0f : -2.0f;
            if (boss->pose.angles[0] > 180.0f) {
                boss->pose.angles[0] -= 360.0f;
            } else if (boss->pose.angles[0] < -180.0f) {
                boss->pose.angles[0] += 360.0f;
            }
            mat4FromPose(boss->matrix, &boss->pose);
        } else if (x < boss->maxX && x > boss->minX && y < boss->maxY && y > boss->minY) {
            if (boss->state != BOSS_ABOUT_TO_DIE) {
                bossSetState(boss, BOSS_ACTIVE);
            }
        }
        if (boss->state == BOSS_ABOUT_TO_DIE) {
            bossSetState(boss, BOSS_DYING);
        }
        if (boss->aim.flatFacing > frontFacing) {
            if (ATST_BOSS_MAY_STOP(boss)) {
                bossSetState(boss, BOSS_STANDING);
            }
        }
        break;
    case BOSS_THINKING:
        boss->timer--;
        if (boss->timer <= 0 || (boss->aim.flatFacing > frontFacing && SEES(boss, KIND_BOX))) {
            bossSetState(boss, BOSS_ACTIVE);
        }
        break;
    case BOSS_STARTUP:
        /* The Echo Base AT-ST waits for its timer. The one on Gall wakes at close range or on seeing the player. */
        boss->timer--;
        bossCount = actorCount(KIND_BOSS);
        if (bossCount == 1) {
            if (boss->timer <= 0) {
                bossSetState(boss, BOSS_ACTIVE);
            }
        } else {
            seen = SEES(boss, KIND_BOX);
            if ((seen && boss->aim.distance < sightRange) || boss->aim.distance < wakeRange) {
                bossSetState(boss, BOSS_ACTIVE);
            }
        }
        break;
    case BOSS_DYING:
        /* Scatter blasts and dark smoke around the head until the death cutscene nearly ends. */
        boss->timer++;
        if (gCutsceneTime > 0.0f && gCutsceneTime < 1.0f) {
            bossSetState(boss, BOSS_DEAD);
        }
        if (!(randomNumber() & 3)) {
            SCATTER_AT_TURRET(boss);
            smokeSize = RANDOM() * 8.0f + minSmokeSize;
            particleAdd(place, 0, PARTICLE_KIND_FLAME, smokeSize);
            pitch = PITCH(1.0, 1.5, 0.25);
            soundPlayAt(SOUND_EXPLOSION, 6, pitch, 32000, POSITION(boss), 0);
        }
        if (randomNumber() & 4) {
            SCATTER_AT_TURRET(boss);
            smokeSize = RANDOM() * 6.0f + minSmokeSize;
            particleAddColored(place, 0, PARTICLE_KIND_FLAME, smokeSize, 0.5f, 10, 10, 10, 100, 1);
        }
        soundPlayAt(SOUND_BOSS_DIES, 5, 0.2f, 32000, POSITION(boss), 1);
        break;
    case BOSS_DEAD:
        boss->timer++;
        if (boss->timer == 120) {
            sparksStart(boss->sparks, boss->sparkVelocities, 4, 4, boss->timer, 30.0f);
            pitch = PITCH(0.5, 1.5, 0.25);
            soundPlay(SOUND_EXPLOSION, 6, pitch, 32000, 0);
        }
        break;
    }
}

#undef ATST_BOSS_MAY_STOP
#undef SCATTER_AT_TURRET

#define PLAY(id) actionStartIndexed(id, ACTION_AGAIN, &boss->action, &boss->motion, gIg88Actions)

/* Decisions of 'IG88': runs along the waypoints to the player, fires, jumps, and runs away when it is hurt. */
void ig88Decide(Boss *boss)
{
    TaskList *tasks = &boss->tasks;
    float pitch;
    float roll;

    /* guess: range and timing limits for the attack and jump decisions. */
    const float closeRange = 10.0f;
    const float fireRange = 30.0f;
    const float probeHeight = 8.5f;
    const double liftTolerance = 0.5;
    const double landingHeight = 2.5;
    const int decisionTime = 40;
    const int pathCheckMask = 0xF;

    Vec3 position;

    /* The hit response uses a health fraction adjusted for difficulty. */
    const float overHealthFraction = 0.9f;
    const double fullHealthFraction = 1.0;
    const double healthScale = 1.25;
    const double stopThreshold = 0.9;
    const double fireThreshold = 0.8;

    const float deathSeconds = 3.0f;
    const float playerViewSeconds = 4.0f;
    const float walkPitch = 0.25f;
    const float runPitch = 0.375f;
    const float landPitch = 0.25f;
    const float deathPitch = 0.2f;
    const int motorVolume = 27000;

    int next;
    int flag;
    float angle;
    float turn;
    float side;
    float distance;
    float before;
    float part;
    Vec3 oldGoal;
    Vec3 place;

    const float turnThreshold = 12.0f;
    const float holdRange = 20.0f;
    const float minFacing = 0.5f;

    pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
    mat4GetRowVec3(boss->matrix, 3, position);
    switch (boss->state) {
    case BOSS_FIRING:
        /* Keep firing while close and in sight; resume pursuit if sight breaks or the player moves on. */
        boss->timer--;
        if (boss->timer <= decisionTime) {
            if (!SEES_PLAYER(boss)) {
                bossSetState(boss, BOSS_ACTIVE);
            } else if (boss->timer <= 0) {
                if (boss->aim.distance > holdRange) {
                    bossSetState(boss, BOSS_ACTIVE);
                } else {
                    bossSetState(boss, BOSS_FIRING);
                }
            } else if (!(boss->timer & pathCheckMask)) {
                next = bossNextWaypointFromCurrent(boss, &flag);
                if (boss->aim.distance > holdRange && next != boss->nextWaypoint) {
                    bossSetState(boss, BOSS_ACTIVE);
                }
            }
        }
        break;
    case BOSS_ACTIVE:
        /* Fire at close range. When time runs out, stand unless the player is in sight and in range. */
        soundPlayAt(SOUND_IG88_STEPS, 5, walkPitch, motorVolume, POSITION(boss), 1);
        boss->timer--;
        if (boss->timer <= decisionTime) {
            if (boss->aim.distance < closeRange) {
                bossSetState(boss, BOSS_FIRING);
            } else if (boss->timer <= 0) {
                if (boss->aim.flatFacing >= minFacing && boss->aim.distance <= fireRange && SEES_PLAYER(boss)) {
                    bossSetState(boss, BOSS_FIRING);
                } else {
                    PLAY(IG88_ACTION_STAND);
                    bossSetState(boss, BOSS_STANDING);
                }
            } else {
                distance = tasks->distance;
                vec3Copy(oldGoal, tasks->goal);
                if (distance <= tasks->goalRadius) {
                    /* At a waypoint, pick the next step to the player and turn, jump, or fire there. */
                    next = bossNextWaypoint(boss, boss->waypoints, boss->waypointCount, &flag);
                    if (next != boss->nextWaypoint) {
                        vec3Copy(tasks->goal, boss->waypoints[next].position);
                        gBossHasNewGoal = 1;
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        boss->linkFlag = flag;
                        pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                        vec3Copy(gBossGoalDirection, tasks->toGoal);
                        gBossGoalDirection[2] = 0.0f;
                        vec3Normalize(gBossGoalDirection);
                        angle = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]);
                        mat4ToPose(boss->matrix, &boss->pose);
                        turn = angle - boss->pose.angles[0];
                        if (turn > 180.0f) {
                            turn -= 360.0f;
                        }
                        if (turn < -180.0f) {
                            turn += 360.0f;
                        }
                        if (ABS(turn) > turnThreshold) {
                            if (!SEES_PLAYER(boss) && RANDOM() > stopThreshold) {
                                bossSetState(boss, BOSS_STANDING);
                            } else {
                                bossSetState(boss, BOSS_TURNING);
                            }
                        } else if (boss->linkFlag & LINK_JUMP) {
                            bossSetState(boss, BOSS_LIFTOFF);
                        }
                    } else {
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        bossSetState(boss, BOSS_FIRING);
                    }
                }
            }
        }
        break;
    case BOSS_RUNAWAY:
        /* Follow the escape route. When time runs out, choose whether to stand or fire. */
        soundPlayAt(SOUND_IG88_STEPS, 5, runPitch, motorVolume, POSITION(boss), 1);
        boss->timer--;
        if (boss->timer <= 0) {
            if (boss->aim.flatFacing >= minFacing && boss->aim.distance <= fireRange && SEES_PLAYER(boss)
                && RANDOM() > fireThreshold) {
                bossSetState(boss, BOSS_FIRING);
            } else {
                PLAY(IG88_ACTION_STAND);
                bossSetState(boss, BOSS_STANDING);
            }
        } else {
            distance = tasks->distance;
            vec3Copy(oldGoal, tasks->goal);
            if (distance <= tasks->goalRadius) {
                next = waypointFindNext(boss->waypoints, gBossPathSteps, &boss->linkFlag, boss->waypointCount,
                                        boss->nextWaypoint, gIg88RunawayWaypoint);
                if (next != boss->nextWaypoint) {
                    vec3Copy(tasks->goal, boss->waypoints[next].position);
                    gBossHasNewGoal = 1;
                    boss->waypoint = boss->nextWaypoint;
                    boss->nextWaypoint = next;
                    pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                    vec3Copy(gBossGoalDirection, tasks->toGoal);
                    gBossGoalDirection[2] = 0.0f;
                    vec3Normalize(gBossGoalDirection);
                    angle = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]);
                    mat4ToPose(boss->matrix, &boss->pose);
                    turn = angle - boss->pose.angles[0];
                    if (turn > 180.0f) {
                        turn -= 360.0f;
                    }
                    if (turn < -180.0f) {
                        turn += 360.0f;
                    }
                    if (ABS(turn) > turnThreshold) {
                        bossSetState(boss, BOSS_TURNING);
                    } else if (boss->linkFlag & LINK_JUMP) {
                        bossSetState(boss, BOSS_LIFTOFF);
                    }
                } else {
                    boss->waypoint = boss->nextWaypoint;
                    boss->nextWaypoint = next;
                    gIg88RunawayWaypoint = -1;
                    bossSetState(boss, BOSS_ACTIVE);
                }
            }
        }
        break;
    case BOSS_LIFTOFF:
        if (gBossJumpPeak - boss->matrix[3][2] < liftTolerance) {
            bossSetState(boss, BOSS_LANDING);
        }
        break;
    case BOSS_LANDING:
        /* Play the landing clip near the floor; once the jump ends, snap down and fire or stand. */
        vec3Copy(place, POSITION(boss));
        pointDropToGround(place, &boss->floorHeight, probeHeight);
        if (gBossJumpDuration < gBossJumpTime) {
            boss->floorHeight = 0.0f;
            vec3Copy(POSITION(boss), gBossJumpEnd);
            vec3Copy(boss->pose.position, gBossJumpEnd);
            PLAY(IG88_ACTION_LAND);
            soundPlay(SOUND_CLANG, 5, landPitch, 32000, 1);
            if (boss->aim.distance < closeRange) {
                bossSetState(boss, BOSS_FIRING);
            } else {
                bossSetState(boss, BOSS_STANDING);
            }
        } else if (boss->floorHeight < landingHeight) {
            PLAY(IG88_ACTION_LAND);
            soundPlayAt(SOUND_CLANG, 5, landPitch, 32000, POSITION(boss), 1);
        }
        break;
    case BOSS_STANDING:
        /* After a pause, fire if the player is in view or choose a waypoint for the chase. */
        if (boss->action.index != IG88_ACTION_STAND) {
            PLAY(IG88_ACTION_STAND);
        } else {
            if (boss->timer < 30) {
                pitch = PITCH(0.5, 1.5, 0.25);
                soundPlayAt(SOUND_IG88_STANDS, 5, pitch, motorVolume, POSITION(boss), 1);
            }
            boss->timer--;
            if (boss->timer <= 0) {
                if (boss->aim.flatFacing >= minFacing && SEES_PLAYER(boss)) {
                    bossSetState(boss, BOSS_FIRING);
                } else {
                    next = bossNextWaypoint(boss, boss->waypoints, boss->waypointCount, &flag);
                    if (next != boss->nextWaypoint) {
                        vec3Copy(tasks->goal, boss->waypoints[next].position);
                        gBossHasNewGoal = 1;
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        boss->linkFlag = flag;
                        pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                        vec3Copy(gBossGoalDirection, tasks->toGoal);
                        gBossGoalDirection[2] = 0.0f;
                        vec3Normalize(gBossGoalDirection);
                        angle = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]);
                        mat4ToPose(boss->matrix, &boss->pose);
                        turn = angle - boss->pose.angles[0];
                        if (turn > 180.0f) {
                            turn -= 360.0f;
                        }
                        if (turn < -180.0f) {
                            turn += 360.0f;
                        }
                        if (ABS(turn) >= turnThreshold) {
                            bossSetState(boss, BOSS_TURNING);
                        } else if (boss->linkFlag & LINK_JUMP) {
                            bossSetState(boss, BOSS_LIFTOFF);
                        } else {
                            bossSetState(boss, BOSS_ACTIVE);
                        }
                    } else {
                        bossSetState(boss, BOSS_FIRING);
                    }
                    pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                }
            }
        }
        break;
    case BOSS_TURNING:
        /* Turn 12 degrees a frame toward the next waypoint, then snap on target and jump or walk. */
        boss->timer--;
        soundPlayAt(SOUND_SQUEAL, 5, 0.5f, 22000, POSITION(boss), 1);
        vec3Copy(gBossGoalDirection, tasks->toGoal);
        gBossGoalDirection[2] = 0.0f;
        vec3Normalize(gBossGoalDirection);
        angle = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]);
        mat4ToPose(boss->matrix, &boss->pose);
        before = angle - boss->pose.angles[0];
        if (before > 180.0f) {
            before -= 360.0f;
        }
        if (before < -180.0f) {
            before += 360.0f;
        }
        if (ABS(before) <= turnThreshold || boss->timer <= 0) {
            boss->pose.angles[0] = angle;
            mat4FromPose(boss->matrix, &boss->pose);
            if (boss->linkFlag & LINK_JUMP) {
                bossSetState(boss, BOSS_LIFTOFF);
            } else {
                bossSetState(boss, BOSS_ACTIVE);
            }
        } else {
            vec3Copy(gBossGoalDirection, tasks->toGoal);
            gBossGoalDirection[2] = 0.0f;
            vec3Normalize(gBossGoalDirection);
            side = gBossGoalDirection[0] * boss->matrix[1][1] - gBossGoalDirection[1] * boss->matrix[1][0];
            boss->pose.angles[0] += side < 0.0f ? 12.0f : -12.0f;
            if (boss->pose.angles[0] > 180.0f) {
                boss->pose.angles[0] -= 360.0f;
            } else if (boss->pose.angles[0] < -180.0f) {
                boss->pose.angles[0] += 360.0f;
            }
            turn = angle - boss->pose.angles[0];
            if (turn > 180.0f) {
                turn -= 360.0f;
            }
            if (turn < -180.0f) {
                turn += 360.0f;
            }
            mat4FromPose(boss->matrix, &boss->pose);
            if ((before < 0.0f && turn >= 0.0f) || (before >= 0.0f && turn < 0.0f)) {
                boss->pose.angles[0] = angle;
                if (boss->linkFlag & LINK_JUMP) {
                    bossSetState(boss, BOSS_LIFTOFF);
                } else {
                    bossSetState(boss, BOSS_ACTIVE);
                }
            }
            mat4FromPose(boss->matrix, &boss->pose);
        }
        pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
        break;
    case BOSS_DYING:
        if (boss->timer == 110) {
            soundPlayAt(SOUND_BOSS_DIES, 5, deathPitch, 32000, POSITION(boss), 0);
            soundPlayAt(SOUND_BOSS_DIES, 5, deathPitch, 32000, POSITION(boss), 0);
        }
        boss->timer--;
        if (gCutsceneTime <= deathSeconds) {
            bossSetState(boss, BOSS_DEAD);
        } else if (gCutsceneTime < playerViewSeconds) {
            cutsceneAimAtPlayer();
        }
        break;
    case BOSS_HIT:
        /* After a brief flinch, flee more often at low health, else fire back or resume chasing. */
        soundPlayAt(SOUND_STRIKE, 5, 0.25f, 32000, POSITION(boss), 1);
        if (boss->flinchTime < 2.0f + (3.0f - 2.0f) * (DIFFICULTY - 1) - 0.3f) {
            if (DIFFICULTY == 0) {
                part = boss->health / MAX_HEALTH;
            } else {
                part = boss->health * healthScale / MAX_HEALTH;
            }
            if (part > fullHealthFraction) {
                part = overHealthFraction;
            }
            /* PAL compares in double and reloads the floor in single precision. */
            if (part < 0.3) {
                part = 0.3;
            }
            roll = RANDOM();
            if (roll > part) {
                bossSetState(boss, BOSS_RUNAWAY);
            } else if (boss->aim.flatFacing >= minFacing && SEES_PLAYER(boss)) {
                bossSetState(boss, BOSS_FIRING);
            } else {
                bossSetState(boss, BOSS_ACTIVE);
            }
        }
        break;
    case BOSS_STARTUP:
        pitch = PITCH(0.5, 1.5, 0.25);
        soundPlayAt(SOUND_IG88_STANDS, 5, pitch, motorVolume, POSITION(boss), 1);
        if (gCutsceneTime <= 0.0f) {
            if (boss->linkFlag & LINK_JUMP) {
                bossSetState(boss, BOSS_LIFTOFF);
            } else {
                bossSetState(boss, BOSS_ACTIVE);
            }
        }
        break;
    }
}

#undef PLAY
#define PLAY(id) actionStartIndexed(id, ACTION_AGAIN, &boss->action, &boss->motion, gBobaFettActions)

/* Decisions of 'boba': flies from place to place, lands or hovers, and fires. */
void bobaFettDecide(Boss *boss)
{
    TaskList *tasks = &boss->tasks;
    Vec3 place;
    float part;
    Clip *clip;
    /* guess: separate ranges for pursuit, weapon selection and engagement. */
    float pursuitRange;
    float weaponRange;
    float engageRange;
    float roll;
    float endTime;
    Task *primary;

    primary = &tasks->tasks[0];
    switch (boss->state) {
    case BOSS_STARTUP:
        primary->flags &= TASK_STOP_MASK;
        boss->timer--;
        if (boss->timer == 0) {
            PLAY(BOBA_ACTION_LIFT_OFF);
            boss->state = BOSS_LIFTOFF;
        }
        break;
    case BOSS_LIFTOFF:
        primary->flags &= TASK_STOP_MASK;
        if (gBossJumpPeak - boss->matrix[3][2] < 0.5) {
            bossSetState(boss, BOSS_LANDING);
        }
        soundPlayAt(SOUND_JET, 4, 0.3f, 15000, POSITION(boss), 1);
        break;
    case BOSS_HOVER:
        boss->timer--;
        if (boss->timer < 0) {
            bossSetState(boss, BOSS_ACTIVE);
        }
        soundPlayAt(SOUND_JET, 4, 0.25f, 15000, POSITION(boss), 1);
        break;
    case BOSS_LANDING:
        /* Turn toward the player on descent; once the flight ends, land and either stand or fire. */
        primary->flags |= TASK_ACTIVE;
        vec3Copy(place, POSITION(boss));
        pointDropToGround(place, &boss->floorHeight, 8.5f);
        if (gBossJumpDuration < gBossJumpTime) {
            boss->floorHeight = 0.0f;
            vec3Copy(POSITION(boss), gBossJumpEnd);
            vec3Copy(boss->pose.position, gBossJumpEnd);
            if (boss->action.index == BOBA_ACTION_HOVER) {
                PLAY(BOBA_ACTION_LAND_FROM_HOVER);
            } else {
                if (gCutsceneTime <= 0.0f) {
                    PLAY(BOBA_ACTION_LAND);
                } else {
                    PLAY(BOBA_ACTION_LAND_SLOWLY);
                }
                soundPlayAt(SOUND_CLANG, 5, 0.25f, 24000, POSITION(boss), 1);
                engageRange = 50.0f;
                if (boss->aim.distance > engageRange) {
                    bossSetState(boss, BOSS_STANDING);
                } else {
                    bossSetState(boss, BOSS_FIRING);
                }
            }
        }
        soundPlayAt(SOUND_JET, 4, 0.125f, 15000, POSITION(boss), 1);
        break;
    case BOSS_DYING:
        PLAY(BOBA_ACTION_CRASH);
        if (tasks->distance < tasks->goalRadius) {
            bossSetState(boss, BOSS_DEAD);
        }
        break;
    case BOSS_FIRING:
        /* Take off after a burst, on losing sight or beyond 100 units. Stop using flame beyond 15 units. */
        primary->flags |= TASK_ACTIVE;
        boss->timer--;
        if (gCutsceneTime < 0.0f) {
            pursuitRange = 100.0f;
            if (boss->timer <= 0 || !SEES_PLAYER(boss) || boss->aim.distance > pursuitRange) {
                bossSetState(boss, BOSS_LIFTOFF);
            }
        }
        if (!(boss->timer & 0xF)) {
            switch (boss->shots.gun) {
            case BOBA_GUN_BLASTER:
                break;
            case BOBA_GUN_FLAME:
                weaponRange = 15.0f;
                if (boss->aim.distance > weaponRange) {
                    bossSetState(boss, BOSS_ACTIVE);
                }
                break;
            case BOBA_GUN_MISSILE:
                break;
            }
        }
        if (boss->action.index == BOBA_ACTION_HOVER) {
            soundPlayAt(SOUND_JET, 4, 0.25f, 15000, POSITION(boss), 1);
        }
        break;
    case BOSS_ACTIVE:
        /* Stay on target briefly, then fire if close and in view or lift off to reposition. */
        primary->flags |= TASK_ACTIVE;
        boss->timer--;
        if (boss->timer <= 0) {
            if (boss->aim.flatFacing >= 0.5f && boss->aim.distance <= 30.0f && SEES_PLAYER(boss)) {
                bossSetState(boss, BOSS_FIRING);
            } else {
                bossSetState(boss, BOSS_LIFTOFF);
            }
        } else if (boss->aim.distance >= 60.0f) {
            bossSetState(boss, BOSS_LIFTOFF);
        }
        if (boss->action.index == BOBA_ACTION_HOVER) {
            soundPlayAt(SOUND_JET, 4, 0.25f, 15000, POSITION(boss), 1);
        }
        break;
    case BOSS_STANDING:
        /* Fire as the intro ends. Later, wait for a clear view, then fire if facing the player or take off. */
        endTime = gCutsceneTime;
        if (endTime > 0.0f && endTime < 1.0f) {
            bossSetState(boss, BOSS_FIRING);
        } else {
            primary->flags &= TASK_STOP_MASK;
            boss->timer--;
            if (boss->timer <= 0) {
                if (SEES_PLAYER(boss)) {
                    if (boss->aim.flatFacing >= 0.5f) {
                        bossSetState(boss, BOSS_FIRING);
                    } else {
                        bossSetState(boss, BOSS_LIFTOFF);
                    }
                } else {
                    if (CLIP_ENDS(boss->motion.current)) {
                        PLAY(BOBA_ACTION_STAND);
                    }
                    bossSetState(boss, BOSS_STANDING);
                }
            } else if (CLIP_ENDS(boss->motion.current)) {
                PLAY(BOBA_ACTION_STAND);
            }
        }
        break;
    case BOSS_HIT:
        /* When the flinch ends, lift off more often at low health, else resume firing or hovering. */
        primary->flags &= TASK_STOP_MASK;
        clip = boss->motion.current;
        if (CLIP_ENDS(clip)) {
            if (DIFFICULTY == 0) {
                part = boss->health / MAX_HEALTH;
            } else {
                part = boss->health / MAX_HEALTH * (DIFFICULTY / 3.0f);
            }
            roll = RANDOM();
            if (roll > part) {
                bossSetState(boss, BOSS_LIFTOFF);
            } else if (boss->floorHeight < 2.5) {
                bossSetState(boss, BOSS_FIRING);
            } else {
                bossSetState(boss, BOSS_HOVER);
            }
        }
        if (boss->action.index == BOBA_ACTION_HOVER) {
            soundPlayAt(SOUND_JET, 4, 0.25f, 15000, POSITION(boss), 1);
        }
        break;
    }
}

/* Decisions of 'slav', which aims to fly 25 units above the target within its height limits. */
void slaveOneDecide(Boss *boss)
{
    Actor *target;
    float up;
    float height;
    /* guess: the height limits, snap distance and sound pitch were separate locals. */
    float snapDistance;
    float pitch;
    float lower, upper;
    Vec3 place;

    switch (boss->state) {
    case BOSS_LIFTOFF:
        soundPlayAt(SOUND_FLAME, 5, 0.25f, 15000, POSITION(boss), 1);
        if (boss->tasks.distance < boss->tasks.goalRadius) {
            bossSetState(boss, BOSS_ACTIVE);
        }
        break;
    case BOSS_ACTIVE:
        soundPlayAt(SOUND_JET, 5, 0.25f, 15000, POSITION(boss), 1);
        target = boss->aim.target;
        if (target != 0) {
            up = target->matrix[3][2] + 25.0 - boss->matrix[3][2];
            height = boss->matrix[3][2] + up;
            snapDistance = 6.0f;
            if (ABS(up) < snapDistance) {
                height = target->matrix[3][2] + 25.0;
            }
            lower = boss->minZ;
            if (height < lower) {
                height = lower;
            }
            upper = boss->maxZ;
            if (height > upper) {
                height = upper;
            }
            boss->matrix[3][2] = height;
        }
        break;
    case BOSS_STARTUP:
        break;
    case BOSS_ABOUT_TO_DIE:
        boss->timer++;
        pitch = PITCH(0.2, 1.5, 0.25);
        soundPlayAt(SOUND_JET, 5, pitch, 15000, POSITION(boss), 1);
        if (boss->tasks.distance < boss->tasks.goalRadius) {
            bossSetState(boss, BOSS_DEAD);
        }
        break;
    }
    vec3Copy(place, POSITION(boss));
    place[2] += 10.0f;
    sparksShow(place, boss->sparks, boss->sparkVelocities, 4, boss->timer, SHOT_BY_ENEMY | SHOT_SILENT, boss,
               PARTICLE_TYPE_BOSS_SPARKS);
}

/* Decisions of 'load': drives to the player and hits with its arms when it is near. */
void loaderDroidDecide(Boss *boss)
{
    Vec3 place;
    float x;
    float y;
    int attacked;

    switch (boss->state) {
    case BOSS_STARTUP:
        if (gCutsceneTime <= 0.0f) {
            bossSetState(boss, BOSS_ACTIVE);
        }
        if (boss->stage == LOADER_STAGE_FIRST_ARM) {
            break;
        }
        break;
    case BOSS_ACTIVE:
        x = boss->aim.target->matrix[3][0];
        y = boss->aim.target->matrix[3][1];
        if (x >= boss->minX && x <= boss->maxX && y >= boss->minY && y <= boss->maxY) {
            break;
        }
        if (boss->aim.flatFacing >= 0.5f && boss->aim.distance <= 20.0f) {
            bossSetState(boss, BOSS_FIRING);
        }
        break;
    case BOSS_FIRING:
        boss->timer--;
        if (boss->stage == LOADER_STAGE_FIRST_ARM) {
            attacked = boss->firstArmStep;
        } else {
            attacked = boss->secondArmStep;
        }
        if (boss->timer <= 0) {
            if (boss->aim.flatFacing < 0.5f && attacked == 0) {
                bossSetState(boss, BOSS_ACTIVE);
            } else if (boss->aim.distance > 20.0f && attacked == 0) {
                bossSetState(boss, BOSS_ACTIVE);
            }
        }
        break;
    case BOSS_ABOUT_TO_DIE:
        boss->timer++;
        if (gCutsceneTime > 0.0f && gCutsceneTime < 1.0f) {
            bossSetState(boss, BOSS_DEAD);
        } else if (!(boss->timer & 1)) {
            place[0] = RANDOM_RANGE(-5.0f, 5.0f);
            place[1] = RANDOM_RANGE(-5.0f, 5.0f);
            place[2] = RANDOM() * 15.0f;
            mat4TransformPoint(place, place, boss->matrix);
            particleAdd(place, 0, PARTICLE_KIND_PUFF, RANDOM() * 10.0f + 10.0);
            soundPlay(SOUND_EXPLOSION, 6, PITCH(0.5, 1.5, 0.25), 24000, 0);
        }
        vec3Copy(place, POSITION(boss));
        place[2] += 10.0f;
        sparksShow(place, boss->sparks, boss->sparkVelocities, 4, boss->timer, SHOT_BY_ENEMY | SHOT_SILENT, boss,
                   PARTICLE_TYPE_BOSS_SPARKS);
        boss->moveSpeed = 0.0f;
        break;
    case BOSS_DEAD:             /* guess: empty, the original has a table here and not four comparisons */
        break;
    }
}

#undef PLAY
#define PLAY(id) actionStartIndexed(id, ACTION_AGAIN, &boss->action, &boss->motion, gGladiatorActions)

/* guess: 'glad' too may only stop in two places of its step. */
#define MAY_STOP(boss) (DISTANCE((boss)->clipTime, 0.0f) <= 0.5 || DISTANCE((boss)->clipTime, 22.0f) <= 0.5)

/* Decisions of 'glad', by stage: walks around the room, then flies after the player, then along the waypoints. */
void gladiatorDecide(Boss *boss)
{
    TaskList *tasks = &boss->tasks;
    float pitch;
    float smokeSize;
    Vec3 center;
    Vec3 forward;
    Vec3 toCenter;
    Vec3 position;
    Vec3 place;
    Vec3 camera;

    /* guess: range and facing limits for the three stages. */
    const float minFacing = 0.5f;
    const double fireThreshold = 0.25;
    const double stopThreshold = 0.9;
    const float stage0FireRange = 20.0f;
    const float stage1FireRange = 40.0f;
    const float standRange = 60.0f;
    const float disengageRange = 90.0f;

    const float centerFacing = 0.866f;
    const float centerRadius = 50.0f;
    const float turnThreshold = 18.0f;
    const float pathThreshold = 5.0f;

    const float stage0Speed = 3.0f;
    const float stage1Speed = 9.0f;
    const float stage2Speed = 18.0f;

    int next;
    float cameraFraction;
    float angle;
    Shield *leg;
    Clip *clip;
    float distance;
    float turn;
    Vec3 oldGoal;
    int mort;
    int message[2];
    Actor *player;
    float side;
    float rest;
    Vec3 way;
    float after;
    Shield *head;
    Vec3 spark;
    Vec3 flame;
    Vec3 smoke;

    pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
    SUBTRACT3(toCenter, gGladiatorRoomCenter, POSITION(boss));
    gBossCenterDistance = vec3Length(toCenter);
    vec3Normalize(toCenter);
    mat4GetRowVec3(boss->matrix, 1, forward);
    gBossCenterFacing = vec3Dot(forward, toCenter);
    gBossCenterSide = toCenter[0] * forward[1] - toCenter[1] * forward[0];
    mat4GetRowVec3(boss->matrix, 3, position);
    if (boss->state == BOSS_ASLEEP) {
        return;
    }
    head = boss->partActors[GLADIATOR_PART_HEAD];
    head->offset[2] = 20.0f;

    /* Set movement speed for the current stage and check where the room center lies. */
    switch (boss->stage) {
    case GLADIATOR_STAGE_WALK:
        if (boss->action.index == GLADIATOR_ACTION_RAISE || boss->action.index == GLADIATOR_ACTION_LOWER) {
            boss->moveSpeed = 0.0f;
        } else {
            boss->moveSpeed = stage0Speed;
            if (!IS_DEAD(boss)) {
                soundPlay(SOUND_ATAT, 5, 0.5f, 32700, 1);
            }
        }
        break;
    case GLADIATOR_STAGE_HOVER:
        boss->moveSpeed = stage1Speed;
        break;
    case GLADIATOR_STAGE_HEAD:
        boss->moveSpeed = stage2Speed;
        break;
    default:
        boss->moveSpeed = 0.0f;
    }
    mat4GetRowVec3(boss->matrix, 1, forward);
    mat4GetRowVec3(boss->matrix, 3, position);
    vec3Copy(center, gGladiatorRoomCenter);
    SUBTRACT3(toCenter, center, position);
    gBossCenterDistance = vec3Length(toCenter);
    vec3Normalize(toCenter);
    gBossCenterFacing = vec3Dot(forward, toCenter);
    gBossCenterSide = toCenter[0] * forward[1] - toCenter[1] * forward[0];
    switch (boss->state) {
    case BOSS_TURNING:
        if (boss->stage == GLADIATOR_STAGE_HEAD && SEES_PLAYER(boss)) {
            bossSetState(boss, BOSS_FIRING);
            break;
        }
        switch (boss->stage) {
        case GLADIATOR_STAGE_WALK:
            /* Lower the arms, turn toward the center in 6-degree steps and resume pursuit once back in range. */
            if (boss->action.index == GLADIATOR_ACTION_LOWER) {
                if (!CLIP_ENDS(boss->motion.current)) {
                    break;
                }
                PLAY(GLADIATOR_ACTION_WALK);
            } else if (gBossCenterFacing < centerFacing) {
                boss->pose.angles[0] += gBossCenterSide < 0.0f ? 6.0f : -6.0f;
                if (boss->pose.angles[0] > 180.0f) {
                    boss->pose.angles[0] -= 360.0f;
                } else if (boss->pose.angles[0] < -180.0f) {
                    boss->pose.angles[0] += 360.0f;
                }
                mat4FromPose(boss->matrix, &boss->pose);
            } else if (gBossCenterDistance <= centerRadius) {
                bossSetState(boss, BOSS_ACTIVE);
            }
            /* PAL still tests facing and the step at 0x8004A614 and 0x8004A62C. */
            if (boss->aim.flatFacing > minFacing && MAY_STOP(boss)) {
            }
            break;
        case GLADIATOR_STAGE_HOVER:
            /* Open fire if the player is seen, else turn 18 degrees a frame toward the goal and go on. */
            if (SEES_PLAYER(boss)) {
                vec3Copy(tasks->goal, boss->aim.target->matrix[3]);
                pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
            }
            /* and on */
        case GLADIATOR_STAGE_HEAD:
            if (SEES_PLAYER(boss)) {
                bossSetState(boss, BOSS_FIRING);
            } else {
                vec3Copy(gBossGoalDirection, boss->tasks.toGoal);
                gBossGoalDirection[2] = 0.0f;
                vec3Normalize(gBossGoalDirection);
                angle = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]);
                mat4ToPose(boss->matrix, &boss->pose);
                turn = angle - boss->pose.angles[0];
                WRAP_ANGLE(turn)
                if (ABS(turn) < turnThreshold) {
                    bossSetState(boss, BOSS_ACTIVE);
                } else {
                    vec3Copy(gBossGoalDirection, boss->tasks.toGoal);
                    gBossGoalDirection[2] = 0.0f;
                    vec3Normalize(gBossGoalDirection);
                    side = gBossGoalDirection[0] * boss->matrix[1][1] - gBossGoalDirection[1] * boss->matrix[1][0];
                    boss->pose.angles[0] += side < 0.0f ? 18.0f : -18.0f;
                    if (boss->pose.angles[0] > 180.0f) {
                        boss->pose.angles[0] -= 360.0f;
                    } else if (boss->pose.angles[0] < -180.0f) {
                        boss->pose.angles[0] += 360.0f;
                    }
                    after = angle - boss->pose.angles[0];
                    if (after > 180) {
                        after -= 360.0f;
                    }
                    if (after < -180) {
                        after += 360.0f;
                    }
                    if ((turn < 0.0f && after >= 0.0f) || (turn >= 0.0f && after < 0.0f)) {
                        boss->pose.angles[0] = angle;
                        bossSetState(boss, BOSS_ACTIVE);
                    }
                    mat4FromPose(boss->matrix, &boss->pose);
                }
            }
            break;
        }
        break;
    case BOSS_STANDING:
        if (boss->aim.flatFacing < minFacing || boss->aim.distance > disengageRange) {
            bossSetState(boss, BOSS_ACTIVE);
        } else {
            /* The gun comparison survives at 0x8004A9D0. */
            switch (boss->shots.gun) {
            case GLADIATOR_GUN_BEAM:
                break;
            case GLADIATOR_GUN_FLAME:
                break;
            case GLADIATOR_GUN_MISSILES:
                break;
            }
        }
        boss->timer--;
        if (boss->timer <= 0) {
            bossSetState(boss, BOSS_STANDING);
        }
        break;
    case BOSS_FIRING:
        if (!CLIP_ENDS(boss->motion.current)) {
            break;
        }
        boss->timer--;
        if (boss->timer <= 0) {
            bossSetState(boss, BOSS_FIRING);
        } else if (!SEES_PLAYER(boss)) {
            bossSetState(boss, BOSS_ACTIVE);
            PLAY(GLADIATOR_ACTION_LOWER);
        } else if (boss->aim.distance > disengageRange && boss->stage == GLADIATOR_STAGE_HOVER) {
            bossSetState(boss, BOSS_ACTIVE);
        }
        break;
    case BOSS_ACTIVE:
        if (boss->stage == GLADIATOR_STAGE_HEAD && SEES_PLAYER(boss)) {
            bossSetState(boss, BOSS_FIRING);
            break;
        }
        switch (boss->stage) {
        case GLADIATOR_STAGE_WALK:
            /* Stop in stride for a player ahead within 60 units. On timeout, fire at a visible player within 20. */
            if (boss->action.index == GLADIATOR_ACTION_LOWER && CLIP_ENDS(boss->motion.current)) {
                PLAY(GLADIATOR_ACTION_WALK);
            }
            boss->timer--;
            if (boss->timer <= 0) {
                if (boss->aim.flatFacing > minFacing && SEES_PLAYER(boss)) {
                    if (boss->aim.distance <= stage0FireRange) {
                        bossSetState(boss, BOSS_FIRING);
                    } else {
                        bossSetState(boss, BOSS_ACTIVE);
                    }
                }
            } else if (boss->aim.flatFacing > minFacing && boss->aim.distance < standRange && MAY_STOP(boss)) {
                bossSetState(boss, BOSS_STANDING);
                break;
            }
            break;
        case GLADIATOR_STAGE_HOVER:
            /* Hover toward the visible player at the current height and fire within 40 units. */
            if (SEES_PLAYER(boss)) {
                vec3Copy(tasks->goal, boss->aim.target->matrix[3]);
                tasks->goal[2] = boss->matrix[3][2];
                pointRayUpdate((PointRay *)boss->tasks.goal, POSITION(boss));
                if (boss->aim.distance <= stage1FireRange) {
                    bossSetState(boss, BOSS_FIRING);
                } else {
                    bossSetState(boss, BOSS_ACTIVE);
                }
            } else if (tasks->flatDistance <= tasks->goalRadius) {
                /* guess: stage 1 checks arrival at the last visible goal.
                 * The movement code tests the same distance. No action survives. */
            }
            break;
        case GLADIATOR_STAGE_HEAD:
            /* The head follows the waypoints and turns at bends over 5 degrees. After a while it may fire on sight. */
            boss->timer--;
            if (boss->timer <= 0) {
                if (boss->aim.flatFacing > minFacing && RANDOM() > fireThreshold && SEES_PLAYER(boss)) {
                    bossSetState(boss, BOSS_FIRING);
                } else {
                    bossSetState(boss, BOSS_ACTIVE);
                }
            } else {
                distance = tasks->flatDistance;
                vec3Copy(oldGoal, tasks->goal);
                if (distance <= tasks->goalRadius) {
                    next = bossNextWaypoint(boss, boss->waypoints, boss->waypointCount, &boss->linkFlag);
                    if (next != boss->nextWaypoint) {
                        vec3Copy(tasks->goal, boss->waypoints[next].position);
                        gBossHasNewGoal = 1;
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                        vec3Copy(gBossGoalDirection, tasks->toGoal);
                        gBossGoalDirection[2] = 0.0f;
                        vec3Normalize(gBossGoalDirection);
                        angle = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]);
                        mat4ToPose(boss->matrix, &boss->pose);
                        after = angle - boss->pose.angles[0];
                        WRAP_ANGLE(after)
                        if (ABS(after) > pathThreshold) {
                            if (!SEES_PLAYER(boss) && RANDOM() > stopThreshold) {
                                bossSetState(boss, BOSS_ACTIVE);
                            } else {
                                bossSetState(boss, BOSS_TURNING);
                            }
                        }
                    } else {
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        bossSetState(boss, BOSS_FIRING);
                    }
                }
            }
            break;
        }
        break;
    case BOSS_ABOUT_TO_DIE:
        boss->timer--;
        if (boss->stage == GLADIATOR_STAGE_WALK) {
            soundPlay(SOUND_BOSS_DIES, 7, 0.2f, 32000, 0);
        }
        clip = boss->motion.current;
        if (CLIP_ENDS(clip) || boss->timer <= 0) {
            bossSetState(boss, BOSS_DYING);
        }
        break;
    case BOSS_DYING:
        /* Scatter smoke and blasts until the cutscene ends, then start hovering and shed the legs. */
        switch (boss->stage) {
        case GLADIATOR_STAGE_WALK:
            if (!(randomNumber() & 3)) {
                spark[0] = (RANDOM() - 0.5) * 3.0;
                spark[1] = RANDOM() * 10.0f + 10.0f;
                spark[2] = RANDOM() * 6.0f;
                mat4TransformPoint(spark, spark, boss->matrix);
                smokeSize = RANDOM() * 10.0f + 10.0;
                particleAdd(spark, 0, PARTICLE_KIND_PUFF, smokeSize);
                pitch = PITCH(0.5, 1.5, 0.25);
                soundPlay(SOUND_EXPLOSION_2, 6, pitch, 24000, 0);
            }
            if (gCutsceneTime <= 0.0f) {
                boss->stage++;
                bossSetState(boss, BOSS_STARTUP);
                /* The legs go. */
                HIDE_NODE(boss->nodes[GLADIATOR_PART_LEG_1]);
                boss->nodes[GLADIATOR_PART_LEG_1] = 0;
                leg = boss->partActors[GLADIATOR_PART_LEG_1];
                MAKE_UNTOUCHABLE((Actor *)leg);
                HIDE_NODE(boss->nodes[GLADIATOR_PART_LEG_2]);
                boss->nodes[GLADIATOR_PART_LEG_2] = 0;
                leg = boss->partActors[GLADIATOR_PART_LEG_2];
                MAKE_UNTOUCHABLE((Actor *)leg);
            }
            break;
        case GLADIATOR_STAGE_HOVER:
            /* After 60 frames of smoke, start the head stage and slow the player's jetpack refueling to a trickle. */
            if (!(randomNumber() & 3)) {
                flame[0] = RANDOM_RANGE(-5.0f, 5.0f);
                flame[1] = RANDOM_RANGE(-5.0f, 5.0f);
                flame[2] = RANDOM() * 6.0f + 10.0f;
                mat4TransformPoint(flame, flame, boss->matrix);
                smokeSize = RANDOM() * 3.0f + 6.0;
                particleAdd(flame, 0, PARTICLE_KIND_PUFF, smokeSize);
                pitch = PITCH(0.5, 1.5, 0.25);
                soundPlay(SOUND_EXPLOSION_2, 6, pitch, 32000, 0);
            }
            boss->timer--;
            if (boss->timer <= 0) {
                boss->stage++;
                bossSetState(boss, BOSS_STARTUP);
                message[0] = MESSAGE_JETPACK_FAILS;
                actorSendAll(KIND_HUMAN, message);
                if (boss->home->target != 0) {
                    mort = MESSAGE_DEATH;
                    actorSend(boss->home->target, &mort);
                }
            }
            break;
        case GLADIATOR_STAGE_HEAD:
            if (!(randomNumber() & 3)) {
                smoke[0] = RANDOM_RANGE(-1.0f, 1.0f);
                smoke[1] = RANDOM_RANGE(-1.0f, 1.0f);
                smoke[2] = RANDOM_RANGE(18.0f, 19.0f);
                mat4TransformPoint(smoke, smoke, boss->matrix);
                smokeSize = RANDOM() * 3.0f + 6.0;
                particleAdd(smoke, 0, PARTICLE_KIND_PUFF, smokeSize);
                pitch = PITCH(0.5, 1.5, 0.25);
                soundPlay(SOUND_EXPLOSION_2, 6, pitch, 32000, 0);
            }
            boss->timer--;
            if (boss->timer <= 0) {
                boss->stage++;
                bossSetState(boss, BOSS_STARTUP);
            }
            vec3Copy(place, POSITION(boss));
            place[2] += 20.0f;
            boss->sparkTime++;
            sparksShow(place, boss->sparks, boss->sparkVelocities, 4, boss->sparkTime,
                       SHOT_BY_ENEMY | SHOT_SILENT, boss, PARTICLE_TYPE_BOSS_SPARKS);
            break;
        }
        break;
    case BOSS_STARTUP:
        player = actorFind(KIND_HUMAN, 0);
        switch (boss->stage) {
        case GLADIATOR_STAGE_WALK:
            /* Pan the opening camera up from the player, cut to a low view on the boss, then start fighting. */
            boss->timer--;
            rest = 16.0f - gCutsceneTime;
            if (gCutsceneTime > 14.0f) {
                vec3Copy(player->matrix[3], gGladiatorRoomCenter);
                vec3Set(place, 40.0f, -50.0f, 180.0f);
                vec3Copy(camera, player->matrix[3]);
                camera[0] += 10.0f;
                camera[1] -= 10.0f;
                camera[2] += 6.0f;
                vec3Subtract(way, place, camera);
                cameraFraction = rest / 6.0f;
                vec3AddScaled(gCutsceneViewPosition, camera, cameraFraction, way);
                vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 0.0f);
            } else if (gCutsceneTime > 12.0f) {
                vec3Set(place, -10.0f, 60.0f, 4.0f);
                mat4TransformPoint(place, place, player->matrix);
                COPY3(gCutsceneViewPosition, place);
                vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 16.0f);
            }
            gCutsceneViewTarget = boss->matrix;
            if (gCutsceneTime <= 0.0f) {
                bossSetState(boss, BOSS_ACTIVE);
            }
            break;
        case GLADIATOR_STAGE_HOVER:
            if (gCutsceneTime <= 0.0f) {
                if (boss->home->target != 0) {
                    mort = MESSAGE_DEATH;
                    actorSend(boss->home->target, &mort);
                }
                bossSetState(boss, BOSS_ACTIVE);
            }
            break;
        case GLADIATOR_STAGE_HEAD:
            if (gCutsceneTime <= 0.0f) {
                bossSetState(boss, BOSS_ACTIVE);
            }
            break;
        case GLADIATOR_STAGE_GONE:
            boss->timer--;
            if (boss->timer <= 0) {
                bossSetState(boss, BOSS_DEAD);
            }
            break;
        }
        break;
    default:
        break;
    }

    /* Turn the walking gladiator back whenever it strays over 50 units out facing away from center. */
    if (boss->stage == GLADIATOR_STAGE_WALK && boss->state != BOSS_STARTUP && boss->state != BOSS_TURNING
        && !IS_DEAD(boss) && gBossCenterFacing < 0 && boss->tasks.distance > centerRadius) {
        PLAY(GLADIATOR_ACTION_LOWER);
        bossSetState(boss, BOSS_TURNING);
    }
}

#define SHOT_STEPS 22

#define FIRE(offset, length) \
    shotFire(step.mats.aim, offset, boss->home->area, 1.0f, 125.0f, length, BY_DIFFICULTY(3, 5, 10), \
             SHOT_BY_BOSS, (Actor *)boss)

/* Turns the head of 'ATST', lets it shoot and leads the camera while it shows the one of Echo Base before the fight. */
void atstBossMove(Boss *boss)
{
    BossStep step;
    Vec3 near;
    Vec3 far;
    Vec3 place;
    Vec3 way;
    Vec3 angles;
    float part;
    float time;
    Actor *player;

    mat4ToPose(boss->turret, &step.pose);
    vec3Copy(angles, step.pose.angles);
    if (boss->state == BOSS_DYING || boss->state == BOSS_DEAD) {
        place[0] = boss->turret[3][0];
        place[1] = boss->turret[3][1];
        place[2] = boss->turret[3][2];
        sparksShow(place, boss->sparks, boss->sparkVelocities, 4, boss->timer, SHOT_BY_ENEMY | SHOT_SILENT, boss,
                   PARTICLE_TYPE_BOSS_SPARKS);
    }
    if (IS_DEAD(boss)) {
        return;
    }
    if (boss->state != BOSS_ABOUT_TO_DIE && boss->state != BOSS_ASLEEP) {
        if (boss->state != BOSS_THINKING && !IS_DEAD(boss)) {
            atstBossTurnTurret(boss);
        }

        /* Fire twin front lasers on a timed burst pattern, with a 40 percent chance to add side guns. */
        boss->shots.time -= gFrameSeconds;
        if (boss->shots.time <= 0 && boss->state != BOSS_THINKING && boss->state != BOSS_STARTUP) {
            boss->shots.step++;
            if (boss->shots.step >= SHOT_STEPS) {
                boss->shots.step = 0;
            }
            if (DIFFICULTY == 0) {
                boss->shots.time = gAtstBossShotTimes[0][boss->shots.step];
            } else {
                boss->shots.time = gAtstBossShotTimes[DIFFICULTY - 1][boss->shots.step];
            }
            if (boss->aim.flatFacing > 0 && SEES(boss, KIND_BOX)) {
                mat4Copy(step.mats.aim, boss->parts[ATST_BOSS_PART_TURRET]);
                if (RANDOM() > 0.6) {
                    soundPlayAt(SOUND_WALKER_LASER, 4, 0.25f, 20000, step.mats.aim[3], 0);
                    FIRE(gAtstBossMuzzles[2][3], 2.0f);
                    FIRE(gAtstBossMuzzles[3][3], 2.0f);
                }
                soundPlayAt(SOUND_WALKER_LASER, 4, 0.25f, 20000, step.mats.aim[3], 0);
                mat4ToPose(step.mats.aim, &step.pose);
                step.pose.angles[0] += RANDOM_SIGNED() * BY_DIFFICULTY(3.0f, 2.0f, 1.0f);
                step.pose.angles[1] += RANDOM_SIGNED() * BY_DIFFICULTY(3.0f, 2.0f, 1.0f);
                step.pose.position[0] = step.mats.aim[3][0];
                step.pose.position[1] = step.mats.aim[3][1];
                step.pose.position[2] = step.mats.aim[3][2];
                mat4FromPose(step.mats.aim, &step.pose);
                mat4Copy(step.mats.gun, step.mats.aim);
                FIRE(gAtstBossMuzzles[0][3], 10.0f);
                FIRE(gAtstBossMuzzles[1][3], 10.0f);
                mat4PostMultiply(step.mats.aim, gAtstBossMuzzles[0]);
                particleAddOptional(step.mats.aim[3], 0, PARTICLE_KIND_PUFF, 0.2f, 0.1f);
                mat4PostMultiply(step.mats.gun, gAtstBossMuzzles[1]);
                particleAddOptional(step.mats.gun[3], 0, PARTICLE_KIND_PUFF, 0.2f, 0.1f);
            }
        }

        /* In Echo Base's intro, hold fire, pull out from the player, pause, then sweep back on the AT-ST. */
        if (actorCount(KIND_BOSS) == 1 && !IS_DEAD(boss)) {
            player = actorFind(KIND_HUMAN, 0);
            if (player != 0 && gCutsceneTime > 0.0) {
                boss->shots.time = 5.0 - DIFFICULTY;
                vec3Set(near, -262.0f, -301.0f, 3.0f);
                vec3Set(far, -263.0f, -380.0f, 18.0f);
                way[0] = far[0] - near[0];
                way[1] = far[1] - near[1];
                way[2] = far[2] - near[2];
                time = 14.9 - gCutsceneTime;
                if (time < 6.0) {
                    part = gCutsceneTime + 6.0 - 14.9;
                    if (part < 0.0) {
                        part = 0.0f;
                    }
                    part = part / 6.0;
                    part = part * part;
                    part = 1.0 - part;
                    part = part * part;
                    gCutsceneViewTarget = player->matrix;
                    vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 3.0f);
                    vec3AddScaled(place, near, part, way);
                    gCutsceneViewPosition[0] = place[0];
                    gCutsceneViewPosition[1] = place[1];
                    gCutsceneViewPosition[2] = place[2];
                    humanPlaceFreeCamera(0, place, 40.0f, 1);
                } else if (time < 8.0f) {
                    /* the camera stays */
                } else if (time < 14.0) {
                    gCutsceneViewTarget = boss->matrix;
                    vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 16.0f);
                    vec3Set(gCutsceneViewPosition, -262.0f, -304.0f, 2.0f);
                    gCutsceneViewTarget = boss->matrix;
                    vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 16.0f);
                    vec3AddScaled(place, far, -(time - 8.0f) / 6.0f, way);
                    gCutsceneViewPosition[0] = place[0];
                    gCutsceneViewPosition[1] = place[1];
                    gCutsceneViewPosition[2] = place[2];
                    humanPlaceFreeCamera(0, place, 40.0f, 1);
                }
            }
        }
        mat4ToPose(boss->turret, &step.pose);
    }
}

#undef PLAY
#define PLAY(id) actionStartIndexed(id, ACTION_AGAIN, &boss->action, &boss->motion, gIg88Actions)

#define SHOT_STEPS_IG88 9

/*
 * Moves 'IG88' and lets it shoot with one of its two guns.
 * guess: the names from lift to maxTurn except tasks, and those from stride to heading. The instructions are the same
 * without them, but the original keeps eleven words between before and angle and three below angle. The values are
 * used, which one is where is not proven. height, part and i lie as in the function of 'boba' below.
 */
void ig88Move(Boss *boss)
{
    BossStep step;
    Vec3 way;
    Vec3 direction;
    float height;
    float part;
    int i;
    Vec3 before;
    float lift;                 /* of the aim above the position */
    TaskList *tasks = &boss->tasks;
    float lower;                /* limits of height */
    float upper;
    float minFacing;
    float *muzzle;
    Clip *clip;
    float floor;
    float snapDistance;
    float maxTurn;
    float turn;
    float angle;
    float stride;
    float pitch;                /* of the two shots */
    float *heading;

    /* Aim toward the target, turning IG-88's body to match only while firing. */
    mat4ToPose(boss->matrix, &boss->pose);
    vec3Copy(before, POSITION(boss));
    mat4Copy(step.mats.aim, boss->matrix);
    lift = 4.0f;
    step.mats.aim[3][2] += lift;
    bossTurnToTarget(boss, step.mats.aim);
    step.mats.aim[3][2] -= lift;
    mat4ToPose(step.mats.aim, &step.pose);
    step.pose.angles[1] = 0.0f;
    if (boss->state == BOSS_FIRING) {
        mat4FromPose(boss->matrix, &step.pose);
    }
    SUBTRACT3(way, tasks->goal, POSITION(boss));
    switch (boss->state) {
    case BOSS_FIRING:
        /* Stay level and skip shots over 50 units above or below, then fire blaster or pulse cannon. */
        if (boss->timer > 30) {
            soundPlayAt(SOUND_SQUEAL, 5, 0.5f, 22000, POSITION(boss), 1);
        }
        mat4ToPose(boss->matrix, &boss->pose);
        boss->pose.angles[1] = 0.0f;
        mat4FromPose(boss->matrix, &boss->pose);
        if (boss->shots.gun != 2) { /* always, 'IG88' has no such gun. 'boba' has the same line */
            height = boss->matrix[3][2] - boss->aim.target->matrix[3][2];
            lower = -50.0f;
            upper = 50.0f;
            if (height < lower || height > upper) {
                break;
            }
        }
        minFacing = 0.5f;
        pitch = 0.25f;
        switch (boss->shots.gun) {
        case IG88_GUN_BLASTER:
            if (boss->aim.flatFacing > minFacing) {
                boss->shots.time -= gFrameSeconds;
                if (boss->shots.time <= 0.0f) {
                    boss->shots.step++;
                    if (boss->shots.step >= SHOT_STEPS_IG88) {
                        boss->shots.step = 0;
                    }
                    boss->shots.time = gIg88ShotTimes[boss->shots.step];
                    if (CLIP_ENDS(boss->motion.current)) {
                        mat4Identity(step.mats.aim);
                        vec3Copy(step.mats.aim[3], gIg88BlasterMuzzle);
                        mat4PostMultiply(step.mats.aim, boss->matrix);
                        bossTurnToTarget(boss, step.mats.aim);
                        vec3Set(gBossScratchVec, 0.0f, 0.0f, 0.0f);
                        bossShoot(step.mats.aim, gBossScratchVec, boss->home->area, 2.0f, 150.0f, 3.0f,
                                  BY_DIFFICULTY(6, 9, 15), SHOT_BY_BOSS, (Actor *)boss);
                        muzzle = step.mats.aim[3];
                        particleAddOptional(muzzle, 0, PARTICLE_KIND_PUFF, 0.2f, 0.2f);
                        soundPlayAt(SOUND_WALKER_LASER, 4, pitch, 18000, muzzle, 0);
                    }
                }
            }
            break;
        case IG88_GUN_PULSE:
            if (boss->aim.flatFacing > minFacing && CLIP_ENDS(boss->motion.current)) {
                mat4Identity(step.mats.aim);
                vec3Copy(step.mats.aim[3], gIg88PulseMuzzle);
                mat4PostMultiply(step.mats.aim, boss->matrix);
                bossTurnToTarget(boss, step.mats.aim);
                direction[0] = step.mats.aim[1][0] * 40.0;
                direction[1] = step.mats.aim[1][1] * 40.0;
                direction[2] = step.mats.aim[1][2] * 40.0;
                for (i = 0; i < 3; i++) {
                    direction[i] *= RANDOM_BETWEEN(0.85, 1.15);
                }
                part = RANDOM_BETWEEN(0.95, 1.05);
                direction[0] *= part;
                direction[1] *= part;
                direction[2] *= part;
                muzzle = step.mats.aim[3];
                soundPlayAt(SOUND_PULSE_CANNON, 4, pitch, 28000, muzzle, 1);
                particleAddType(DIFFICULTY + PARTICLE_TYPE_IG88_PULSE, muzzle, 0, direction, SHOT_BY_BOSS, boss->area,
                                boss);
            }
            break;
        }
        break;
    case BOSS_LIFTOFF:
        /* guess: 0.2 and not 0.2f, the original does not share it with the scale in state 5 */
        soundPlayAt(SOUND_IG88_JUMPS, 5, 0.2, 32000, POSITION(boss), 1);
        boss->timer--;
        if (boss->timer > 0) {
            break;
        }
        mat4ToPose(boss->matrix, &boss->pose);
        boss->pose.angles[1] = 0.0f;
        mat4FromPose(boss->matrix, &boss->pose);
        bossJumpStep(boss);
        break;
    case BOSS_LANDING:
        mat4ToPose(boss->matrix, &boss->pose);
        boss->pose.angles[1] = 0.0f;
        mat4FromPose(boss->matrix, &boss->pose);
        bossJumpStep(boss);
        break;
    case BOSS_ACTIVE:
    case BOSS_RUNAWAY:
        /* Follow the floor toward the next waypoint in steps shorter than one unit. */
        floor = boss->minZ;
        if (boss->matrix[3][2] < floor) {
            boss->matrix[3][2] = floor;
        } else {
            snapDistance = 8.5f;
            pointDropToGround(POSITION(boss), &boss->floorHeight, snapDistance);
        }
        vec3Copy(gBossGoalDirection, tasks->toGoal);
        gBossGoalDirection[2] = 0.0f;
        vec3Normalize(gBossGoalDirection);
        angle = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]);
        mat4ToPose(boss->matrix, &boss->pose);
        turn = angle - boss->pose.angles[0];
        WRAP_ANGLE(turn)
        if (tasks->distance < tasks->goalRadius) {
            maxTurn = 12.0f;
            if (ABS(turn) > maxTurn) {
                bossSetState(boss, BOSS_FIRING);
            }
        } else {
            boss->pose.angles[0] = angle;
            mat4FromPose(boss->matrix, &boss->pose);
            stride = boss->moveSpeed * gFrameSeconds;
            if (stride >= 1.0f) {
                stride = 0.9f;
            }
            heading = boss->matrix[1];
            vec3AddScaled(POSITION(boss), POSITION(boss), stride, heading);
        }
        pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
        break;
    case BOSS_STARTUP:
        boss->shots.introTime += gFrameSeconds;
        clip = boss->motion.current;
        if (CLIP_ENDS(clip)) {
            PLAY(IG88_ACTION_STAND);
        }
        break;
    default:
        break;
    }
    pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));

    /* Outside jumps, snap up to a goal reached horizontally, or undo vertical jumps over 8.5 units. */
    if (boss->state != BOSS_LANDING && boss->state != BOSS_LIFTOFF) {
        if (tasks->goalRadius >= tasks->flatDistance) {
            if (tasks->goal[2] - boss->matrix[3][2] >= tasks->goalRadius) {
                vec3Copy(POSITION(boss), tasks->goal);
                vec3Copy(boss->pose.position, tasks->goal);
            }
        } else if (DISTANCE(boss->matrix[3][2], gBossOldPosition[2]) > 8.5) {
            boss->matrix[3][2] = gBossOldPosition[2];
            boss->pose.position[2] = gBossOldPosition[2];
        }
    }
}

#define SHOT_STEPS_BOBA 9

/* One shot of the blaster of 'boba', offset is where it starts. */
#define SHOOT(offset) \
    mat4Identity(step.mats.aim); \
    vec3Copy(step.mats.aim[3], offset); \
    SHOOT_FROM(step.mats.aim)

#define SHOOT_FROM(m) \
    mat4PostMultiply(m, boss->matrix); \
    bossTurnToTarget(boss, m); \
    vec3Set(gBossScratchVec, 0.0f, 0.0f, 0.0f); \
    bossShoot(m, gBossScratchVec, boss->home->area, 2.0f, 150.0f, 3.0f, BY_DIFFICULTY(3, 5, 9), SHOT_BY_BOSS, \
              (Actor *)boss); \
    particleAddOptional(m[3], 0, PARTICLE_KIND_PUFF, 1.0f, 0.2f); \
    soundPlayAt(SOUND_WALKER_LASER, 4, 0.25f, 18000, m[3], 0);

#define NEXT_SHOT_TIME(boss) \
    boss->shots.step++; \
    if (boss->shots.step >= SHOT_STEPS_BOBA) { \
        boss->shots.step = 0; \
    } \
    boss->shots.time = gBobaFettShotTimes[boss->shots.step];

#define SHOOT_AT_TIMES(boss) \
    boss->shots.time -= gFrameSeconds; \
    if (boss->shots.time <= 0.0f) { \
        NEXT_SHOT_TIME(boss) \
        boss->shots.gun = BOBA_GUN_BLASTER; \
        SHOOT(gBobaFettAirGun) \
    }

#define STAND_UPRIGHT(boss) \
    mat4ToPose(boss->matrix, &boss->pose); \
    boss->pose.angles[1] = 0.0f; \
    mat4FromPose(boss->matrix, &boss->pose);

/* Moves 'boba', lets it smoke when it is hurt, shoots with its three guns and places the camera. */
void bobaFettMove(Boss *boss)
{
    BossStep step;
    Vec3 direction;
    Vec3 place;
    Vec3 toGoal;
    float height;
    float part;
    int i;
    Vec3 way;
    /* guess: across, along, lift, chance and density. Five words of the original's frame show only their place. */
    float across;
    float along;
    float lift;
    float angle;
    float chance;
    float density;
    TaskList *tasks = &boss->tasks;
    short grey;
    Actor *target;
    float alpha;
    float ratio;

    /* Face the target. Tilting up or down by up to 30 degrees requires the hover clip and gBossHasNewGoal clear. */
    mat4ToPose(boss->matrix, &boss->pose);
    mat4Copy(step.mats.aim, boss->matrix);
    step.mats.aim[3][2] += 4.0f;
    bossTurnToTarget(boss, step.mats.aim);
    step.mats.aim[3][2] -= 4.0f;
    mat4ToPose(step.mats.aim, &step.pose);
    if (boss->action.index != BOBA_ACTION_HOVER || gBossHasNewGoal != 0) {
        step.pose.angles[1] = 0.0f;
    }
    if (step.pose.angles[1] > 30.0f) {
        step.pose.angles[1] = 30.0f;
    }
    if (step.pose.angles[1] < -30.0f) {
        step.pose.angles[1] = -30.0f;
    }
    mat4FromPose(boss->matrix, &step.pose);
    SUBTRACT3(toGoal, tasks->goal, POSITION(boss));

    /* Below half health, emit darker, more frequent smoke puffs, and heavy smoke under a quarter. */
    if (gFrameRate >= 15 && boss->health < MAX_HEALTH * 0.5) {
        ratio = boss->health <= 0.0f ? 0.0f : boss->health / MAX_HEALTH;
        chance = RANDOM();
        if (chance >= ratio) {
            alpha = 0.75f - ratio;
            if (ratio > 0.75f) {
                alpha = 0.0f;
            }
            mat4Identity(step.mats.aim);
            across = RANDOM_RANGE(-0.5, 0.5);
            step.mats.aim[3][0] = across;
            along = RANDOM_RANGE(-0.5, 0.5);
            step.mats.aim[3][1] = along;
            lift = RANDOM_RANGE(3.0f, 5.0f);
            step.mats.aim[3][2] = lift;
            mat4PostMultiply(step.mats.aim, boss->matrix);
            if (boss->health < MAX_HEALTH * 0.25 && RANDOM() > 0.7 && boss->state != BOSS_CRASHING) {
                particleAddType(PARTICLE_TYPE_SMOKE, step.mats.aim[3], gBossScratchVec, gBossScratchVec, SHOT_SILENT, 0,
                                boss);
            } else {
                grey = ratio * 10.0f;
                density = 255.0f * alpha;
                particleAddFading(step.mats.aim[3], step.mats.aim[1], PARTICLE_KIND_PUFF, RANDOM_RANGE(2.0f, 3.0f),
                                  RANDOM_RANGE(2.0, 3.0), grey, grey, grey, density);
            }
        }
    }
    switch (boss->state) {
    case BOSS_STARTUP:
        if (tasks->goalRadius < tasks->distance && boss->timer <= 0 && boss->moveSpeed > 0.0f
            && tasks->flatDistance > 0.1) {
            vec3AddScaled(POSITION(boss), POSITION(boss), boss->moveSpeed / tasks->distance * gFrameSeconds,
                          toGoal);
        }
        break;
    case BOSS_LIFTOFF:
        /* Wait for the lift-off clip to finish. Fett can fire his blaster in flight during the hover clip. */
        if (boss->action.index == BOBA_ACTION_LIFT_OFF) {
            break;
        }
        STAND_UPRIGHT(boss)
        bossJumpStep(boss);
        if (boss->aim.flatFacing > 0.5f && boss->action.index == BOBA_ACTION_HOVER) {
            SHOOT_AT_TIMES(boss)
        }
        break;
    case BOSS_LANDING:
        bossJumpStep(boss);
        if (boss->aim.flatFacing > 0.5f && boss->action.index == BOBA_ACTION_HOVER) {
            SHOOT_AT_TIMES(boss)
        }
        break;
    case BOSS_HOVER:
        if (boss->aim.flatFacing > 0.5f) {
            SHOOT_AT_TIMES(boss)
        }
        break;
    case BOSS_ACTIVE:
        STAND_UPRIGHT(boss)
        break;
    case BOSS_STANDING:
        mat4ToPose(boss->matrix, &boss->pose);
        if (tasks->goalRadius >= tasks->distance) {
            vec3Copy(boss->pose.position, tasks->goal);
        }
        boss->pose.angles[1] = 0.0f;
        mat4FromPose(boss->matrix, &boss->pose);
        break;
    case BOSS_FIRING:
        /* Stay level. Only missiles can fire when the target is more than 50 units above or below. */
        STAND_UPRIGHT(boss)
        if (boss->shots.gun != BOBA_GUN_MISSILE) {
            height = boss->matrix[3][2] - boss->aim.target->matrix[3][2];
            if (height < -50.0f || height > 50.0f) {
                break;
            }
        }
        switch (boss->shots.gun) {
        case BOBA_GUN_BLASTER:
            if (boss->aim.flatFacing > 0.5f) {
                boss->shots.time -= gFrameSeconds;
                if (boss->shots.time <= 0.0f) {
                    NEXT_SHOT_TIME(boss)
                    if (CLIP_ENDS(boss->motion.current)) {
                        mat4Identity(step.mats.aim);
                        if (boss->floorHeight < 2.5) {
                            vec3Copy(step.mats.aim[3], gBobaFettGroundGun);
                        } else {
                            vec3Copy(step.mats.aim[3], gBobaFettAirGun);
                        }
                        SHOOT_FROM(step.mats.aim)
                    }
                }
            }
            break;
        case BOBA_GUN_FLAME:
            if (boss->aim.flatFacing > 0.5f && CLIP_ENDS(boss->motion.current)) {
                mat4Identity(step.mats.aim);
                vec3Copy(step.mats.aim[3], gBobaFettFlameMuzzle);
                mat4PostMultiply(step.mats.aim, boss->matrix);
                bossTurnToTarget(boss, step.mats.aim);
                direction[0] = step.mats.aim[1][0] * 20.0;
                direction[1] = step.mats.aim[1][1] * 20.0;
                direction[2] = step.mats.aim[1][2] * 20.0;
                for (i = 0; i < 3; i++) {
                    direction[i] *= RANDOM_BETWEEN(0.85, 1.15);
                }
                part = RANDOM_BETWEEN(0.95, 1.05);
                direction[0] *= part;
                direction[1] *= part;
                direction[2] *= part;
                COPY3(place, step.mats.aim[3]);
                vec3AddScaled(place, place, 2.0f, step.mats.aim[1]);
                vec3AddScaled(place, place, 1.2f, step.mats.aim[0]);
                soundPlay(SOUND_FLAME, 4, 0.05f, 22000, 1);
                particleAddType(DIFFICULTY + PARTICLE_TYPE_BOBA_FLAME, place, 0, direction, SHOT_BY_ENEMY, boss->area,
                                boss);
            }
            break;
        case BOBA_GUN_MISSILE:
            /* Launch one homing missile past clip time 12, tilting for target height, then mark it spent. */
            if (boss->motion.current->time > 12.0f) {
                mat4Identity(step.mats.aim);
                vec3Copy(step.mats.aim[3], gBobaFettMissileMuzzle);
                mat4PostMultiply(step.mats.aim, boss->matrix);
                aimUpdate(&boss->aim, step.mats.aim);
                bossTurnToTarget(boss, step.mats.aim);
                mat4ToPose(boss->matrix, &boss->pose);
                angle = RANDOM_SIGNED() * 5.0f + 15.0f;
                height = boss->aim.target->matrix[3][2] - step.mats.aim[3][2];
                if (height > 20.0f) {
                    angle += 10.0f;
                }
                if (height < -20.0f) {
                    angle = 5.0f;
                }
                if (gCutsceneTime > 0.0f) {
                    mat4FromAngles(step.mats.gun, boss->pose.angles[0], 15.0f, 0.0f);
                } else {
                    mat4FromAngles(step.mats.gun, boss->pose.angles[0] + RANDOM_SIGNED() * 20.0f, angle, 0.0f);
                }
                vec3Copy(step.mats.gun[3], step.mats.aim[3]);
                vec3Set(gBossScratchVec, 0.0f, 0.0f, 0.0f);
                missileFire(step.mats.gun, gBossScratchVec, DIFFICULTY * 10 + 20, 3.0f, MISSILE_AT_DASH, boss);
                boss->shots.gun = BOBA_GUN_EMPTY;
            }
            break;
        }
        break;
    case BOSS_DYING:
        bossJumpStep(boss);
        break;
    default:
        break;
    }

    /* Move the cutscene camera through three shots during the intro, or to the crash site on death. */
    target = boss->aim.target;
    if (boss->health > 1.0f) {
        if (gCutsceneTime > 13.0) {
            vec3Copy(toGoal, target->matrix[3]);
            toGoal[2] += 10.0f;
            vec3Set(way, -137.0f, 265.0f, 637.0f);
            vec3Subtract(way, way, toGoal);
            vec3AddScaled(gCutsceneViewPosition, toGoal, (16.0 - gCutsceneTime) / 3.0, way);
        } else if (gCutsceneTime > 9.0) {
            COPY3(gCutsceneViewPosition, POSITION(boss));
            gCutsceneViewPosition[0] += 5.0f;
            gCutsceneViewPosition[1] += 5.0f;
            gCutsceneViewPosition[2] += 2.0f;
            vec3Set(gCutsceneViewPosition, -167.0f, 277.0f, 520.0f);
        } else if (gCutsceneTime < 7.0) {
            if (gCutsceneViewPosition[0] != -191.0f) {
                vec3Set(toGoal, -191.0f, 317.0f, 599.0f);
                cameraPathSet(target, CAMERA_PATH_OWN, toGoal, toGoal, target->matrix[3], target->matrix[3]);
                cameraPathStart((Human *)target, CAMERA_PATH_OWN, gCutsceneTime, 0.1f);
            }
        }
    } else if (boss->state == BOSS_DYING || boss->state == BOSS_ABOUT_TO_DIE) {
        if (gCutsceneTime < gBossJumpDuration / 2 && target != 0) {
            gCutsceneViewTarget = boss->matrix;
            vec3Set(gCutsceneViewOffset, 0.0f, 0.0f, 5.0f);
            COPY3(gCutsceneViewPosition, tasks->goal);
            gCutsceneViewBoss = boss;
            COPY3(gCutscenePlayerPosition, ((Boss *)target)->pose.position);
            gCutscenePlayerHeading = ((Boss *)target)->pose.angles[0];
        }
    }
}

#define SHOT_STEPS_SLAV 9

/* Brings an angle within 180 degrees of another one. */
#define NEAR_ANGLE_BELOW(angle, other, half, full) \
    while ((angle) < (other) - (half)) { \
        (angle) += (full); \
    }
#define NEAR_ANGLE_ABOVE(angle, other, half, full) \
    while ((angle) > (other) + (half)) { \
        (angle) -= (full); \
    }

#define WRAP_ANGLE_ONCE(angle) \
    if ((angle) > 180.0f) { \
        (angle) -= 360.0f; \
    } else if ((angle) < -180.0f) { \
        (angle) += 360.0f; \
    }

/* Lets a value change by at most a step since the last frame. */
#define LIMIT_CHANGE(value, last, step) \
    if ((value) > (last) + (step)) { \
        (value) = (last) + (step); \
    } \
    if ((value) < (last) - (step)) { \
        (value) = (last) - (step); \
    }

/* aim.c */

/*
 * Keeps 'slav' in its room, turns it and its gun to the target and lets it shoot.
 * guess: the names from tilt to seen. The instructions are the same without them, but the original keeps seven more
 * words below y, and seven values of this routine can have a name without a change.
 */
void slaveOneMove(Boss *boss)
{
    BossStep step;
    Vec3 turn;
    Vec3 before;
    float angle;
    float scaleX;
    float scaleY;
    float scaleZ;
    float facing;
    Mat4 camera;
    int i;
    float x;
    float y;
    float tilt;                 /* gun pitch offset relative to the ship */
    float elevation;            /* pitch of the two wings */
    float stretchX;             /* unused X and Z scales for step.mats.stretch */
    float stretchZ;
    int part;                   /* the engine that a flame moves with */
    float cosine;               /* of the angle to the target */
    int seen;

    if (boss->state == BOSS_ASLEEP) {
        return;
    }
    x = boss->matrix[3][0];
    if (x > boss->maxX) {
        x = boss->maxX;
    }
    if (x < boss->minX) {
        x = boss->minX;
    }
    boss->matrix[3][0] = x;
    y = boss->matrix[3][1];
    if (y > boss->maxY) {
        y = boss->maxY;
    }
    if (y < boss->minY) {
        y = boss->minY;
    }
    boss->matrix[3][1] = y;

    /* Track the player's bearing; active flight waits 15, 10 or 5 off-target frames before turning. */
    mat4ToPose(boss->matrix, &boss->pose);
    vec3Copy(before, boss->pose.angles);
    mat4FromPose(step.mats.aim, &boss->pose);
    if (boss->state != BOSS_VISIBLE && !IS_DEAD(boss)) {
        if (boss->state != BOSS_ACTIVE) {
            bossTurnToTarget(boss, step.mats.aim);
            mat4ToPose(step.mats.aim, &step.pose);
            vec3Subtract(turn, step.pose.angles, before);
            while (turn[0] < -180.0f) {
                turn[0] += 360.0f;
            }
            while (turn[0] > 180.0f) {
                turn[0] -= 360.0f;
            }
            vec3AddScaled(step.pose.angles, before, 0.5f, turn);
            mat4FromPose(boss->matrix, &step.pose);
            WRAP_ANGLE_ONCE(boss->pose.angles[0])
            mat4FromPose(boss->matrix, &boss->pose);
        } else {
            if (boss->aim.flatFacing > 0.99939) {
                gSlaveOneOffTargetFrames = 0;
            } else {
                gSlaveOneOffTargetFrames++;
            }
            bossTurnToTarget(boss, step.mats.aim);
            mat4ToPose(step.mats.aim, &step.pose);
            if (gSlaveOneOffTargetFrames >= BY_DIFFICULTY(15, 10, 5)) {
                NEAR_ANGLE_BELOW(step.pose.angles[0], before[0], 180.0f, 360.0f)
                NEAR_ANGLE_ABOVE(step.pose.angles[0], before[0], 180.0f, 360.0f)
                vec3Subtract(turn, step.pose.angles, before);
                vec3AddScaled(step.pose.angles, before, 0.5f, turn);
                mat4FromPose(boss->matrix, &step.pose);
                mat4ToPose(boss->matrix, &boss->pose);
                WRAP_ANGLE_ONCE(boss->pose.angles[0])
                mat4FromPose(boss->matrix, &boss->pose);
            }
        }
    }

    /* Ease toward a 20-degree combat pitch and limit how fast the ship turns, climbs and dives. */
    mat4ToPose(boss->matrix, &step.pose);
    if (boss->state != BOSS_STARTUP && boss->state != BOSS_LIFTOFF && !IS_DEAD(boss) && boss->state != BOSS_VISIBLE) {
        /* guess: 20 and 20.0f. The original keeps the constants of the two tests apart. */
        if (step.pose.angles[1] > 20) {
            step.pose.angles[1] = 20;
        }
        if (step.pose.angles[1] < 20.0f) {
            step.pose.angles[1] = 20.0f;
        }
        LIMIT_CHANGE(step.pose.angles[1], gSlaveOneLastPitch, 5.0 * gFrameSeconds)
        NEAR_ANGLE_ABOVE(step.pose.angles[0], gSlaveOneLastHeading, 180.0, 360.0)
        NEAR_ANGLE_BELOW(step.pose.angles[0], gSlaveOneLastHeading, 180.0, 360.0)
        LIMIT_CHANGE(step.pose.angles[0], gSlaveOneLastHeading, (20.0f + 5.0f * (DIFFICULTY - 1)) * gFrameSeconds)
        LIMIT_CHANGE(step.pose.position[2], gSlaveOneLastHeight, 4.0 * gFrameSeconds)
        gSlaveOneLastHeading = step.pose.angles[0];
        gSlaveOneLastPitch = step.pose.angles[1];
        gSlaveOneLastHeight = step.pose.position[2];
    } else {
        gSlaveOneLastHeading = step.pose.angles[0];
        gSlaveOneLastPitch = step.pose.angles[1];
        gSlaveOneLastHeight = step.pose.position[2];
    }
    mat4FromPose(boss->matrix, &step.pose);
    mat4ToPose(boss->matrix, &boss->pose);
    WRAP_ANGLE_ONCE(boss->pose.angles[0])
    mat4FromPose(boss->matrix, &boss->pose);
    gSlaveOneLastHeading = boss->pose.angles[0];

    /* Aim the gun at the target's height and turn both wings to compensate for the ship's pitch. */
    if (boss->aim.target != 0 && !IS_DEAD(boss)) {
        mat4Identity(step.mats.gun);
        vec3Set(step.mats.gun[3], 0.0f, 5.0f, -20.0f);
        mat4PostMultiply(step.mats.gun, boss->matrix);
        vec3Copy(turn, boss->aim.target->matrix[3]);
        turn[2] += boss->aim.target->bottom + (boss->aim.target->top - boss->aim.target->bottom) / 2;
        angle = planeSignedAngle(step.mats.gun[3], step.mats.gun[2], step.mats.gun[1], boss->matrix[0], turn);
        tilt = angle - 90.0f;
        boss->partAngles[SLAVE_ONE_PART_GUN][1] = step.pose.angles[1] + tilt;
        mat4Copy(step.mats.aim, boss->matrix);
        mat4ToPose(step.mats.aim, &step.pose);
        boss->partAngles[SLAVE_ONE_PART_GUN][1] -= step.pose.angles[1] - 180.0f;
        boss->partAngles[SLAVE_ONE_PART_GUN][0] = 0.0f;
        boss->partAngles[SLAVE_ONE_PART_GUN][2] = 0.0f;
        elevation = 90.0f - step.pose.angles[1];
        boss->partAngles[SLAVE_ONE_PART_BODY][1] = 0.0f;
        boss->partAngles[SLAVE_ONE_PART_LEFT_WING][1] = elevation;
        boss->partAngles[SLAVE_ONE_PART_RIGHT_WING][1] = elevation;
    }
    mat4FromAngles(step.mats.aim, boss->partAngles[SLAVE_ONE_PART_GUN][0], boss->partAngles[SLAVE_ONE_PART_GUN][1],
                   boss->partAngles[SLAVE_ONE_PART_GUN][2]);
    vec3Set(step.mats.aim[3], 0.0f, 5.0f, -20.0f);
    mat4Copy(boss->parts[SLAVE_ONE_PART_GUN], step.mats.aim);

    /* In combat, fire twin laser shots on schedule while the player is seen within 100 units. */
    switch (boss->state) {
    case BOSS_ACTIVE:
        cosine = boss->aim.flatFacing;
        if (ABS(cosine) > 0.866f || cosine + 1.0f > 0.866f) {
            boss->shots.time -= gFrameSeconds;
            if (boss->shots.time <= 0.0f) {
                boss->shots.step++;
                if (boss->shots.step >= SHOT_STEPS_SLAV) {
                    boss->shots.step = 0;
                }
                boss->shots.time = gSlaveOneShotTimes[boss->shots.step];
                seen = SEES_PLAYER(boss);
                if (seen && boss->aim.distance < 100.0f && gCutsceneTime <= 0.0f) {
                    mat4PostMultiply(step.mats.aim, boss->matrix);
                    bossShoot(step.mats.aim, gSlaveOneLeftGun[3], boss->home->area, 1.0f, 150.0f, 10.0f,
                              BY_DIFFICULTY(5, 9, 15), SHOT_BY_BOSS, (Actor *)boss);
                    bossShoot(step.mats.aim, gSlaveOneRightGun[3], boss->home->area, 1.0f, 150.0f, 10.0f,
                              BY_DIFFICULTY(5, 9, 15), SHOT_BY_BOSS, (Actor *)boss);
                    mat4Copy(step.mats.gun, step.mats.aim);
                    mat4PreMultiply(step.mats.aim, gSlaveOneLeftGun);
                    particleAddOptional(step.mats.aim[3], 0, PARTICLE_KIND_PUFF, 1.0f, 0.2f);
                    mat4PreMultiply(step.mats.gun, gSlaveOneRightGun);
                    particleAddOptional(step.mats.gun[3], 0, PARTICLE_KIND_PUFF, 1.0f, 0.2f);
                    soundPlayAt(SOUND_WALKER_LASER, 4, 0.25f, 18000, step.mats.aim[3], 0);
                }
            }
        }
        break;
    case BOSS_LIFTOFF:
        break;
    }

    /* Update wings and body, place the three engine flames behind the nozzles, and hide them on death. */
    mat4FromAngles(step.mats.aim, boss->partAngles[SLAVE_ONE_PART_LEFT_WING][0],
                   boss->partAngles[SLAVE_ONE_PART_LEFT_WING][1], boss->partAngles[SLAVE_ONE_PART_LEFT_WING][2]);
    vec3Set(step.mats.aim[3], 0.0f, -1.0f, 0.0f);
    mat4Copy(boss->parts[SLAVE_ONE_PART_LEFT_WING], step.mats.aim);
    mat4FromAngles(step.mats.aim, boss->partAngles[SLAVE_ONE_PART_RIGHT_WING][0],
                   boss->partAngles[SLAVE_ONE_PART_RIGHT_WING][1], boss->partAngles[SLAVE_ONE_PART_RIGHT_WING][2]);
    vec3Set(step.mats.aim[3], -0.0f, -1.0f, 0.0f);
    mat4Copy(boss->parts[SLAVE_ONE_PART_RIGHT_WING], step.mats.aim);
    mat4FromAngles(step.mats.aim, boss->partAngles[SLAVE_ONE_PART_BODY][0], boss->partAngles[SLAVE_ONE_PART_BODY][1],
                   boss->partAngles[SLAVE_ONE_PART_BODY][2]);
    mat4Copy(boss->parts[SLAVE_ONE_PART_BODY], step.mats.aim);
    scaleX = 1.0f;
    scaleY = 1.01f;
    scaleZ = 1;                 /* guess: not 1.0f, the original loads the two ones separately */
    cameraGetMatrix(camera);
    facing = boss->matrix[1][0] * camera[1][0] + boss->matrix[1][1] * camera[1][1]
             + boss->matrix[1][2] * camera[1][2];
    if (facing < 0.6) {
        scaleY = facing = 0.01f;
    }
    facing = facing * facing;
    stretchX = scaleX * facing;
    stretchZ = scaleZ * facing;
    mat4Scaling(step.mats.stretch, stretchX, scaleY, stretchZ);
    for (i = SLAVE_ONE_PART_FLAME_1; i <= SLAVE_ONE_PART_FLAME_3; i++) {
        part = i - (SLAVE_ONE_PART_FLAME_1 - SLAVE_ONE_PART_ENGINE_1);
        mat4Copy(step.mats.gun, boss->parts[part]);
        mat4Identity(step.mats.aim);
        step.mats.aim[3][1] -= 0.5;
        mat4PostMultiply(step.mats.gun, step.mats.aim);
        mat4Copy(boss->parts[i], step.mats.gun);
        mat4PostMultiply(step.mats.gun, boss->matrix);
        mat4Copy(boss->parts[i], step.mats.gun);
        if (boss->nodes[i] != 0) {
            nodeSetMatrix(boss->nodes[i], step.mats.gun);
        }
    }
    if (!IS_DEAD(boss)) {
        for (i = SLAVE_ONE_PART_FLAME_1; i <= SLAVE_ONE_PART_FLAME_3; i++) {
            if (boss->nodes[i] != 0) {
                SHOW_NODE(boss->nodes[i]);
            }
        }
    } else {
        for (i = SLAVE_ONE_PART_FLAME_1; i <= SLAVE_ONE_PART_FLAME_3; i++) {
            if (boss->nodes[i] != 0) {
                HIDE_NODE(boss->nodes[i]);
            }
            boss->nodes[i] = 0;
        }
    }
    vec3Copy(boss->heading, boss->matrix[1]);
}

/* Brings an angle back to 0 in steps of 3 degrees. One from 1 to 3 stays as it is: the two steps cancel out. */
#define TURN_BACK(angle) \
    if ((angle) > 0.0f) { \
        (angle) -= 3.0f; \
    } \
    if ((angle) < 0.0f) { \
        (angle) += 3.0f; \
    } \
    if ((angle) < 1.0 && (angle) > -1.0) { \
        (angle) = 0.0f; \
    }

/*
 * Keeps 'load' in its room, turns it to the target, raises or lowers its upper part and lets it hit with an arm.
 * guess: tone and lift. The original keeps a word in both places, the instructions are the same without the names.
 */
void loaderDroidMove(Boss *boss)
{
    BossStep step;
    float x;
    float y;
    float rise;                 /* of the upper part */
    float pitch;
    float (*body)[4];
    float yaw;
    float tone;                 /* pitch of the engine */
    Vec3 place;
    Vec3 way;
    float lift;                 /* half of rise */

    if (IS_DEAD(boss)) {
        return;
    }
    if (boss->state == BOSS_ABOUT_TO_DIE) {
        return;
    }
    boss->matrix[3][2] = boss->minZ + 3.485f;
    x = boss->matrix[3][0];
    if (x > boss->maxX) {
        x = boss->maxX;
    }
    if (x < boss->minX) {
        x = boss->minX;
    }
    boss->matrix[3][0] = x;
    y = boss->matrix[3][1];
    if (y > boss->maxY) {
        y = boss->maxY;
    }
    if (y < boss->minY) {
        y = boss->minY;
    }
    boss->matrix[3][1] = y;

    /* Turn the droid horizontally toward the player and keep the vertical angle for the active arm. */
    mat4Identity(step.mats.gun);
    if (boss->stage == LOADER_STAGE_FIRST_ARM) {
        step.mats.gun[3][0] = -5.3f;
    } else {
        step.mats.gun[3][0] = 5.3f;
    }
    step.mats.gun[3][2] += 5.0f;
    mat4Copy(step.mats.aim, step.mats.gun);
    mat4PostMultiply(step.mats.aim, boss->matrix);
    bossTurnToTarget(boss, step.mats.aim);
    mat4ToPose(step.mats.aim, &step.pose);
    pitch = -step.pose.angles[1];
    yaw = step.pose.angles[0];
    step.pose.angles[1] = 0.0f;
    step.pose.angles[2] = 0.0f;
    step.pose.position[0] = 0.0f;
    step.pose.position[1] = 0.0f;
    step.pose.position[2] = 3.0f;
    step.pose.angles[0] = 0.0f;
    mat4FromPose(boss->parts[LOADER_PART_SHOULDERS], &step.pose);
    mat4ToPose(boss->matrix, &step.pose);
    step.pose.angles[0] = yaw;
    mat4FromPose(boss->matrix, &step.pose);

    /* Slide the upper torso up when firing and down when moving, exposing the weak spot while up. */
    if (boss->state == BOSS_FIRING && boss->parts[LOADER_PART_LIFT][3][2] != 6.5
        && boss->partActors[LOADER_PART_WEAK_SPOT] != 0
        && boss->partActors[LOADER_PART_WEAK_SPOT]->actor.radius < 0.0f) {
        boss->partActors[LOADER_PART_WEAK_SPOT]->actor.radius = -boss->partActors[LOADER_PART_WEAK_SPOT]->actor.radius;
    }
    if (boss->state == BOSS_ACTIVE && boss->parts[LOADER_PART_LIFT][3][2] == 6.5f
        && boss->partActors[LOADER_PART_WEAK_SPOT] != 0
        && boss->partActors[LOADER_PART_WEAK_SPOT]->actor.radius > 0.0f) {
        boss->partActors[LOADER_PART_WEAK_SPOT]->actor.radius = -boss->partActors[LOADER_PART_WEAK_SPOT]->actor.radius;
    }
    if (gLoaderDroidLiftFrames > 0 && !IS_DEAD(boss)) {
        body = boss->parts[LOADER_PART_LIFT];
        mat4ToPose(boss->parts[LOADER_PART_WEAK_SPOT], &step.pose);
        aimUpdate(&boss->aim, boss->matrix);
        step.pose.angles[1] = 0.0f;
        if (gLoaderDroidLiftStep > 0.0f) {
            /* guess: 0.25f. The original does not share it with the 0.25 of the sounds below. */
            rise = (15 - gLoaderDroidLiftFrames) * gLoaderDroidLiftStep;
            lift = rise / 2;
            step.pose.position[2] = lift + 2.0;
            body[3][2] = rise + 6.5;
            soundPlay(SOUND_SQUEAL, 5, (boss->parts[LOADER_PART_LIFT][3][2] - 5.5) * 0.25f, 24000, 1);
        } else {
            rise = gLoaderDroidLiftFrames * -gLoaderDroidLiftStep;
            lift = rise / 2;
            step.pose.position[2] = lift + 2.0;
            body[3][2] = rise + 6.5;
            soundPlay(SOUND_SQUEAL, 5, (boss->parts[LOADER_PART_LIFT][3][2] - 5.5) * 0.25f, 24000, 1);
        }
        mat4FromPose(boss->parts[LOADER_PART_WEAK_SPOT], &step.pose);
        gLoaderDroidLiftFrames--;
    }

    /* Move the intro camera. In combat, play the motor sound and level the idle arm during a punch. */
    switch (boss->state) {
    case BOSS_STARTUP:
        boss->shots.introTime += gFrameSeconds;
        vec3Copy(place, boss->home->propPose.position);
        place[0] -= 10.0f;
        place[1] -= 15.0f;
        place[2] += 3.485f;
        vec3Set(way, 157.0f, 13.0f, 2.0f);
        vec3Subtract(way, way, place);
        vec3AddScaled(gCutsceneViewPosition, place, boss->shots.introTime / 6.0f, way);
        break;
    case BOSS_FIRING:
        if (boss->stage == LOADER_STAGE_FIRST_ARM) {
            mat4Copy(step.mats.aim, boss->parts[LOADER_PART_SECOND_ARM]);
            mat4ToPose(step.mats.aim, &step.pose);
            TURN_BACK(boss->secondArmTurn)
            step.pose.angles[1] = boss->secondArmTurn;
            mat4FromPose(step.mats.aim, &step.pose);
            mat4Copy(boss->parts[LOADER_PART_SECOND_ARM], step.mats.aim);
            loaderDroidMoveArm(boss, &boss->firstArmStep, &boss->firstArmPart, &boss->firstArmSpeed,
                               LOADER_PART_FIRST_ARM, pitch);
        } else {
            mat4Copy(step.mats.aim, boss->parts[LOADER_PART_FIRST_ARM]);
            mat4ToPose(step.mats.aim, &step.pose);
            TURN_BACK(boss->firstArmTurn)
            step.pose.angles[1] = boss->firstArmTurn;
            mat4FromPose(step.mats.aim, &step.pose);
            mat4Copy(boss->parts[LOADER_PART_FIRST_ARM], step.mats.aim);
            loaderDroidMoveArm(boss, &boss->secondArmStep, &boss->secondArmPart, &boss->secondArmSpeed,
                               LOADER_PART_SECOND_ARM, pitch);
        }
        tone = (RANDOM() * 0.25 + 0.75) * 0.25;
        soundPlayAt(SOUND_MOTOR, 6, tone, 24000, POSITION(boss), 1);
        break;
    case BOSS_ACTIVE:
        tone = (RANDOM() * 0.25 + 1.25) * 0.25;
        soundPlayAt(SOUND_MOTOR, 6, tone, 24000, POSITION(boss), 1);
        break;
    }
}

/* How 'glad' moves, the head of 'ATST', and the update of all bosses. */

#define WRAP_ONCE(angle) \
    if ((angle) > 180.0f) { \
        (angle) -= 360.0f; \
    } else if ((angle) < -180.0f) { \
        (angle) += 360.0f; \
    }

#define GUN_STEPS 9
#define NEXT_STEP(boss) \
    boss->shots.step++; \
    if (boss->shots.step >= GUN_STEPS) { \
        boss->shots.step = 0; \
    }

#define STEP_ANGLE 6.0f

/* Goes on along row 1 of the matrix. */
#define ADVANCE(boss) \
    vec3AddScaled(POSITION(boss), POSITION(boss), (boss)->moveSpeed * gFrameSeconds, (boss)->matrix[1])

#define GOAL_DIRECTION(tasks) \
    vec3Copy(gBossGoalDirection, (tasks)->toGoal); \
    gBossGoalDirection[2] = 0.0f; \
    vec3Normalize(gBossGoalDirection)

/* The angle to the goal and how far the boss has to turn. */
#define GOAL_ANGLE(boss, turn) \
    angle = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]); \
    mat4ToPose((boss)->matrix, &(boss)->pose); \
    turn = angle - (boss)->pose.angles[0]; \
    if (turn > 180.0f) { \
        turn -= 360; \
    } \
    if (turn < -180.0f) { \
        turn += 360; \
    }

/* Fires a flame or a pulse at the target from one side. */
#define FIRE_SHOT(boss, from, sound, pitch, kind) \
    vec3Copy(muzzle, from); \
    mat4TransformPoint(muzzle, muzzle, (boss)->matrix); \
    vec3Copy(velocity, (boss)->aim.target->matrix[3]); \
    vec3Subtract(velocity, velocity, muzzle); \
    vec3Normalize(velocity); \
    velocity[0] *= (boss)->aim.distance * 1.25; \
    velocity[1] *= (boss)->aim.distance * 1.25; \
    velocity[2] *= (boss)->aim.distance * 1.25; \
    soundPlayAt(sound, 4, pitch, 28000, muzzle, 1); \
    particleAddType(DIFFICULTY + (kind), muzzle, 0, velocity, SHOT_BY_ENEMY, (boss)->area, boss)

/* guess: one integer follows the state names in the object, before smokeTime.
 * A float or two shorts also fit the zero word at 800DF818. */
int D_800DF818 = 0;

/* Moves 'glad' and lets it shoot with one of its four guns. The height depends on the stage. */
void gladiatorMove(Boss *boss)
{
    static float smokeTime = 0.0f;    /* guess: time to the next hover jet puff */
    BossStep step;
    Vec3 toGoal;
    Vec3 velocity;
    /* guess: left, right, elevation, phase, sight, chance, distance and scatter. The original's frame has eight words
     * at these places and no other trace of them. The values are used below, but which one is where is not proven. */
    float left;
    float right;
    float elevation;
    float tilt;
    float phase;
    float sine;
    float cosine;
    float height;
    float sight;
    float chance;
    Vec3 muzzle;
    Vec3 old;
    float angle;
    float after;
    float cross;
    float above;
    double elapsed;
    float turn;
    float move;
    float z;                        /* first the angle left to turn, then a kept height */
    float distance;
    float scatter;
    TaskList *tasks = &boss->tasks;

    /* Face the player except during startup, turns, death and the walking stage's beam attack. */
    switch (boss->stage) {
    case GLADIATOR_STAGE_WALK:
    case GLADIATOR_STAGE_HOVER:
    case GLADIATOR_STAGE_HEAD:
        if (boss->state == BOSS_STARTUP || IS_DEAD(boss)) {
            break;
        }
        if (boss->stage == GLADIATOR_STAGE_WALK && (boss->state == BOSS_STANDING || boss->state == BOSS_FIRING)
            && boss->shots.gun == GLADIATOR_GUN_BEAM) {
            break;
        }
        mat4ToPose(boss->matrix, &boss->pose);
        mat4Copy(step.mats.aim, boss->matrix);
        step.mats.aim[3][2] += 20.0f;
        bossTurnToTarget(boss, step.mats.aim);
        step.mats.aim[3][2] -= 20.0f;
        mat4ToPose(step.mats.aim, &step.pose);
        step.pose.angles[1] = 0.0f;
        if (boss->state != BOSS_TURNING) {
            mat4FromPose(boss->matrix, &step.pose);
        }
        break;
    }

    /* In the hover stage, puff orange exhaust below the torso, adding a blue plume while moving. */
    if (boss->stage == GLADIATOR_STAGE_HOVER) {
        if (smokeTime >= 0.0) {
            smokeTime -= gFrameSeconds;
        } else {
            smokeTime = 0.04f;
            COPY4(step.mats.aim[0], boss->matrix[0]);
            COPY4(step.mats.aim[1], boss->matrix[1]);
            COPY4(step.mats.aim[2], boss->matrix[2]);
            COPY4(step.mats.aim[3], boss->matrix[3]);
            mat4Identity(step.mats.gun);
            vec3Set(step.mats.gun[3], 0, -0.1f, 10.0f);
            mat4PostMultiply(step.mats.aim, step.mats.gun);
            step.mats.aim[3][0] = step.mats.aim[3][0] + step.mats.aim[0][0] * 0.2;
            step.mats.aim[3][1] = step.mats.aim[3][1] + step.mats.aim[0][1] * 0.2;
            step.mats.aim[3][2] = step.mats.aim[3][2] + step.mats.aim[0][2] * 0.2;
            step.mats.aim[3][0] = step.mats.aim[3][0] + step.mats.aim[1][0] * 0.50;
            step.mats.aim[3][1] = step.mats.aim[3][1] + step.mats.aim[1][1] * 0.5;
            step.mats.aim[3][2] = step.mats.aim[3][2] + step.mats.aim[1][2] * 0.5;
            step.mats.aim[3][0] = step.mats.aim[3][0] + step.mats.aim[2][0] * 1.0;
            step.mats.aim[3][1] = step.mats.aim[3][1] + step.mats.aim[2][1] * 1.0;
            step.mats.aim[3][2] = step.mats.aim[3][2] + step.mats.aim[2][2] * 1.0;
            mat4RotateFirst(step.mats.aim, 20.0f, 1.0f, 0, 0.0f, step.mats.aim);
            switch (boss->state) {
            case BOSS_ACTIVE:
            case BOSS_TURNING:
                particleAddColoredFacing(step.mats.aim[3], step.mats.aim[1], PARTICLE_KIND_PUFF, 3.0f, 0.1f, 0xFF, 0x89,
                                         0, 0x40, 1);
                step.mats.aim[3][0] = step.mats.aim[3][0] + step.mats.aim[2][0] * -0.1;
                step.mats.aim[3][1] = step.mats.aim[3][1] + step.mats.aim[2][1] * -0.1;
                step.mats.aim[3][2] = step.mats.aim[3][2] + step.mats.aim[2][2] * -0.1;
                particleAddColoredFacing(step.mats.aim[3], step.mats.aim[1], PARTICLE_KIND_PUFF, 4.0f, 0.2f, 100, 200,
                                         0xFF, 0x54, 1);
                break;
            case BOSS_STARTUP:
                break;
            default:
                particleAddColoredFacing(step.mats.aim[3], step.mats.aim[1], PARTICLE_KIND_PUFF, 3.0f, 0.1f, 0xFF, 0x89,
                                         0, 0x40, 1);
                break;
            }
        }
    }
    toGoal[0] = tasks->goal[0] - boss->matrix[3][0];
    toGoal[1] = tasks->goal[1] - boss->matrix[3][1];
    toGoal[2] = tasks->goal[2] - boss->matrix[3][2];
    switch (boss->state) {
    case BOSS_FIRING:
    case BOSS_STANDING:
        mat4ToPose(boss->parts[GLADIATOR_PART_HEAD], &step.pose);
        step.pose.angles[1] = -20.0f;
        step.pose.angles[0] = 0.0f;
        mat4FromPose(boss->parts[GLADIATOR_PART_HEAD], &step.pose);
        switch (boss->shots.gun) {
        case GLADIATOR_GUN_BEAM:
            /* As the clip ends, start a four-second beam sweep 30 degrees to either side of the boss's heading. */
            if (gGladiatorBeamTime <= 0.0f) {
                if (boss->aim.flatFacing > 0.5f) {
                    boss->shots.time -= gFrameSeconds;
                    if (boss->shots.time <= 0.0f) {
                        NEXT_STEP(boss);
                        boss->shots.time = gGladiatorShotTimes[boss->shots.step];
                        if (CLIP_ENDS(boss->motion.current)) {
                            gGladiatorBeamTime = 4.0f;
                            gGladiatorBeamCenter = boss->pose.angles[0];
                            chance = RANDOM();
                            if (chance > 0.5) {
                                gGladiatorBeamAngle = gGladiatorBeamCenter + 30.0f;
                                gGladiatorBeamSpeed = -40.0f;
                            } else {
                                gGladiatorBeamAngle = gGladiatorBeamCenter - 30.0f;
                                gGladiatorBeamSpeed = 40.0f;
                            }
                            gGladiatorBeamTiltError = RANDOM_SIGNED() * BY_DIFFICULTY(3.0f, 2.0f, 1.0f);
                            mat4Identity(step.mats.aim);
                            vec3Copy(step.mats.aim[3], gGladiatorBeamMuzzle);
                            mat4PostMultiply(step.mats.aim, boss->matrix);
                            vec3Copy(gGladiatorBeamStart, step.mats.aim[3]);
                        }
                    }
                }
            } else {
                /* Sweep across 60 degrees, aim at the target's height and keep the attack going until the beam ends. */
                gGladiatorBeamCenter = boss->pose.angles[0];
                mat4Identity(step.mats.aim);
                vec3Copy(step.mats.aim[3], gGladiatorBeamStart);
                vec3Subtract(toGoal, boss->aim.target->matrix[3], gGladiatorBeamStart);
                if (boss->stage == GLADIATOR_STAGE_HEAD) {
                    toGoal[2] += 4.0;
                }
                vec3Normalize(toGoal);
                mat4ToPose(step.mats.aim, &step.pose);
                step.pose.angles[0] = gGladiatorBeamAngle;
                elevation = asinDegrees(toGoal[2]);
                tilt = elevation + gGladiatorBeamTiltError;
                switch (boss->stage) {
                case GLADIATOR_STAGE_WALK:
                    if (tilt < -60.0f) {
                        tilt = -60.0f;
                    }
                    break;
                case GLADIATOR_STAGE_HOVER:
                    if (tilt < -60.0f) {
                        tilt = -60.0f;
                    }
                    break;
                case GLADIATOR_STAGE_HEAD:
                    break;
                }
                if (tilt > 60.0f) {
                    tilt = 60.0f;
                }
                step.pose.angles[1] = tilt;
                mat4FromPose(step.mats.aim, &step.pose);
                mat4ToPose(boss->parts[GLADIATOR_PART_HEAD], &step.pose);
                step.pose.angles[1] = -20.0f;
                step.pose.angles[0] = 0.0f;
                mat4FromPose(boss->parts[GLADIATOR_PART_HEAD], &step.pose);
                gGladiatorBeamAngle += gGladiatorBeamSpeed * gFrameSeconds;
                left = gGladiatorBeamCenter - 30.0f;
                if (gGladiatorBeamAngle < left) {
                    gGladiatorBeamAngle = left;
                    gGladiatorBeamSpeed = 40.0f;
                }
                right = gGladiatorBeamCenter + 30.0f;
                if (gGladiatorBeamAngle > right) {
                    gGladiatorBeamAngle = right;
                    gGladiatorBeamSpeed = -40.0f;
                }
                gGladiatorBeamTime -= gFrameSeconds;
                if (gGladiatorBeamTime <= 0.0f) {
                    boss->timer = 0;
                } else {
                    boss->timer = 10000;
                }
                vec3Set(gBossScratchVec, 0.0f, 0.0f, 0.0f);
                shotFire(step.mats.aim, gBossScratchVec, boss->home->area, 0.01f, 0.0f, 150.0f, BY_DIFFICULTY(1, 3, 5),
                         SHOT_BY_BOSS | SHOT_SILENT, (Actor *)boss);
                soundPlay(SOUND_BEAM, 5, 0.25f, 32000, 1);
            }
            break;
        case GLADIATOR_GUN_FLAME:
            if (boss->aim.flatFacing > 0.5f && CLIP_ENDS(boss->motion.current)) {
                boss->shots.time -= gFrameSeconds;
                if (boss->shots.time <= 0.0f) {
                    NEXT_STEP(boss);
                    boss->shots.time = gGladiatorFlameTimes[boss->shots.step];
                }
                if (boss->shots.step & 1) {
                    FIRE_SHOT(boss, gGladiatorRightMuzzle, SOUND_FLAME, 0.05f, PARTICLE_TYPE_BOBA_FLAME);
                } else {
                    FIRE_SHOT(boss, gGladiatorLeftMuzzle, SOUND_FLAME, 0.05f, PARTICLE_TYPE_BOBA_FLAME);
                }
            }
            break;
        case GLADIATOR_GUN_MISSILES:
            /* Fire one homing missile from each arm. Set their launch angle by target height and range. */
            boss->shots.time -= gFrameSeconds;
            if (boss->shots.time <= 0.0f) {
                NEXT_STEP(boss);
                if (CLIP_ENDS(boss->motion.current)) {
                    boss->shots.time = gGladiatorShotTimes[boss->shots.step];
                    vec3Copy(muzzle, gGladiatorRightMuzzle);
                    mat4TransformPoint(muzzle, muzzle, boss->matrix);
                    chance = RANDOM();  /* the original drops this value and draws again */
                    above = boss->matrix[3][2] + 20.0f - boss->aim.target->matrix[3][2];
                    if (above > 0.0f) {
                        if (boss->aim.distance > 30.0f) {
                            tilt = RANDOM() * 10.0f;
                        } else {
                            scatter = RANDOM() * 10.0f;
                            tilt = -10.0f - scatter;
                        }
                    } else {
                        tilt = RANDOM_RANGE(10.0f, 20.0f);
                    }
                    mat4FromAngles(step.mats.gun, boss->pose.angles[0] + RANDOM_SIGNED() * 20.0f, tilt, 0.0f);
                    vec3Copy(step.mats.gun[3], muzzle);
                    vec3Set(gBossScratchVec, 0.0f, 0.0f, 0.0f);
                    missileFire(step.mats.gun, gBossScratchVec, DIFFICULTY * 10 + 20, 3.0f, MISSILE_AT_DASH, boss);
                    vec3Copy(muzzle, gGladiatorLeftMuzzle);
                    mat4TransformPoint(muzzle, muzzle, boss->matrix);
                    mat4FromAngles(step.mats.gun, boss->pose.angles[0] + RANDOM_SIGNED() * 20.0f, tilt, 0.0f);
                    vec3Copy(step.mats.gun[3], muzzle);
                    vec3Set(gBossScratchVec, 0.0f, 0.0f, 0.0f);
                    missileFire(step.mats.gun, gBossScratchVec, DIFFICULTY * 10 + 20, 3.0f, MISSILE_AT_DASH, boss);
                }
            }
            break;
        case GLADIATOR_GUN_PULSE:
            if (boss->aim.flatFacing > 0.5f && CLIP_ENDS(boss->motion.current)) {
                boss->shots.time -= gFrameSeconds;
                if (boss->shots.time <= 0.0f) {
                    NEXT_STEP(boss);
                    boss->shots.time = gGladiatorShotTimes[boss->shots.step];
                    if (boss->shots.step & 1) {
                        FIRE_SHOT(boss, gGladiatorRightMuzzle, SOUND_PULSE_CANNON, 0.25f,
                                  PARTICLE_TYPE_GLADIATOR_PULSE);
                    } else {
                        FIRE_SHOT(boss, gGladiatorLeftMuzzle, SOUND_PULSE_CANNON, 0.25f, PARTICLE_TYPE_GLADIATOR_PULSE);
                    }
                }
            }
            break;
        }
        break;
    case BOSS_ACTIVE:
        switch (boss->stage) {
        case GLADIATOR_STAGE_WALK:
            if (!IS_DEAD(boss) & (boss->moveSpeed > 0.0f)) {
                ADVANCE(boss);
            }
            break;
        case GLADIATOR_STAGE_HOVER:
            /* Steer toward the goal in steps of up to 6 degrees and correct for drift past the edge of the arena. */
            do {
                if (tasks->goalRadius < tasks->flatDistance) {
                    GOAL_DIRECTION(tasks);
                    cross = gBossGoalDirection[0] * boss->matrix[1][1] - gBossGoalDirection[1] * boss->matrix[1][0];
                    angle = atan2Degrees(-gBossGoalDirection[0], gBossGoalDirection[1]);
                    mat4ToPose(boss->matrix, &boss->pose);
                    z = angle - boss->pose.angles[0];
                    if (z > 180.0f) {
                        z -= 360.0f;
                    }
                    if (z < -180.0f) {
                        z += 360.0f;
                    }
                    if (ABS(z) > STEP_ANGLE) {
                        boss->pose.angles[0] += cross < 0.0f ? STEP_ANGLE : -STEP_ANGLE;
                    } else {
                        boss->pose.angles[0] = angle;
                    }
                    WRAP_ONCE(boss->pose.angles[0]);
                    if (tasks->flatDistance < tasks->goalRadius) {
                        break;
                    }
                    mat4FromPose(boss->matrix, &boss->pose);
                    move = boss->moveSpeed * gFrameSeconds;
                    if (move >= 1.0f) {
                        move = 0.9f;
                    }
                    vec3Copy(old, POSITION(boss));
                    vec3AddScaled(POSITION(boss), POSITION(boss), move, boss->matrix[1]);
                    if (gBossCenterDistance > 63.0f && gBossCenterFacing < 0.0f) {
                        vec3Subtract(toGoal, POSITION(boss), gGladiatorRoomCenter);
                        toGoal[2] = 0.0f;
                        vec3Normalize(toGoal);
                        z = boss->matrix[3][2];
                        vec3AddScaled(POSITION(boss), gGladiatorRoomCenter, 63.0f, toGoal);
                        boss->matrix[3][2] = z;
                    }
                    vec3Subtract(toGoal, tasks->goal, gGladiatorRoomCenter);
                    toGoal[2] = 0.0f;
                    distance = vec3Length(toGoal);
                    if (distance >= 63.0f) {
                        vec3Normalize(toGoal);
                        z = tasks->goal[2];
                        vec3AddScaled(tasks->goal, gGladiatorRoomCenter, 61.0f, toGoal);
                        tasks->goal[2] = z;
                    }
                    break;
                }
            } while (0);
            pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
            break;
        case GLADIATOR_STAGE_HEAD:
            /* Fly toward the next waypoint in steps shorter than one unit. Turn in place near the goal if needed. */
            GOAL_DIRECTION(tasks);
            GOAL_ANGLE(boss, z);
            if (tasks->flatDistance < tasks->goalRadius) {
                if (ABS(z) > 18.0f) {
                    bossSetState(boss, BOSS_TURNING);
                }
            } else {
                boss->pose.angles[0] = angle;
                mat4FromPose(boss->matrix, &boss->pose);
                move = boss->moveSpeed * gFrameSeconds;
                if (move >= 1.0f) {
                    move = 0.9f;
                }
                vec3AddScaled(POSITION(boss), POSITION(boss), move, boss->matrix[1]);
            }
            pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
            break;
        }
        break;
    case BOSS_TURNING:
        /* Walk through the turn on foot. In flight, fire on sight or turn toward the goal in 18-degree steps. */
        switch (boss->stage) {
        case GLADIATOR_STAGE_WALK:
            ADVANCE(boss);
            break;
        case GLADIATOR_STAGE_HOVER:
            if (bossSeesTarget(boss, 0)) {
                vec3Copy(tasks->goal, boss->aim.target->matrix[3]);
                pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
                bossSetState(boss, BOSS_ACTIVE);
            }
        case GLADIATOR_STAGE_HEAD:
            if (bossSeesTarget(boss, 0)) {
                bossSetState(boss, BOSS_FIRING);
            } else {
                GOAL_DIRECTION(tasks);
                GOAL_ANGLE(boss, turn);
                if (ABS(turn) < 18.0f) {
                    boss->pose.angles[0] = angle;
                    mat4FromPose(boss->matrix, &boss->pose);
                    bossSetState(boss, BOSS_ACTIVE);
                } else {
                    GOAL_DIRECTION(tasks);
                    cross = gBossGoalDirection[0] * boss->matrix[1][1] - gBossGoalDirection[1] * boss->matrix[1][0];
                    boss->pose.angles[0] += cross < 0.0f ? 18.0f : -18.0f;
                    WRAP_ONCE(boss->pose.angles[0]);
                    after = angle - boss->pose.angles[0];
                    WRAP_ANGLE(after);
                    mat4FromPose(boss->matrix, &boss->pose);
                    if ((turn < 0.0f && after >= 0.0f) || (turn >= 0.0f && after < 0.0f)) {
                        boss->pose.angles[0] = angle;
                        bossSetState(boss, BOSS_ACTIVE);
                    }
                    mat4FromPose(boss->matrix, &boss->pose);
                }
            }
            pointRayUpdate((PointRay *)tasks->goal, POSITION(boss));
            break;
        }
        break;
    case BOSS_STARTUP:
        if (boss->stage == GLADIATOR_STAGE_WALK) {
            elapsed = gFrameSeconds;
            vec3AddScaled(POSITION(boss), POSITION(boss), boss->moveSpeed * elapsed, boss->matrix[1]);
        }
        break;
    }
    if (gGladiatorHoldFireTime >= 0.0f) {
        gGladiatorHoldFireTime -= gFrameSeconds;
    }
    switch (boss->stage) {
    case GLADIATOR_STAGE_WALK:
        boss->pose.position[2] = boss->matrix[3][2] = 123.0f;
        break;
    case GLADIATOR_STAGE_HOVER:
        /* It sinks in the course of a minute, or of 20 seconds as the head, and sways up and down. */
        gGladiatorDescent.descent += gFrameSeconds / 60.0;
        if (gGladiatorDescent.descent > 1.0) {
            gGladiatorDescent.descent = 1.0f;
        }
        height = gGladiatorDescent.descent * -8.0f + 123.0f;
        if (gCutsceneTime > 0.0f) {
            height += 2.5;
        }
        phase = gPreviousTime * 90.0;
        sinCosDegrees(phase, &sine, &cosine);
        height += sine * 1.0 * gGladiatorDescent.descent;
        boss->pose.position[2] = boss->matrix[3][2] = height;
        sight = height + 20.0f;
        gGladiatorBeamStart[2] = sight;
        break;
    case GLADIATOR_STAGE_HEAD:
        gGladiatorDescent.descent += gFrameSeconds / 20.0;
        if (gGladiatorDescent.descent > 1.0) {
            gGladiatorDescent.descent = 1.0f;
        }
        height = gGladiatorDescent.descent * -13.0f + 115.0f;
        phase = gPreviousTime * 90.0;
        sinCosDegrees(phase, &sine, &cosine);
        height += sine * 3.0 * gGladiatorDescent.descent;
        boss->pose.position[2] = boss->matrix[3][2] = height;
        sight = height + 20.0f;
        gGladiatorBeamStart[2] = sight;
        break;
    }
}

float gAtstBossDetailRanges[] = { 200.0f, -1.0f };

/* Shows the head of 'ATST' either turned to the target, or as its clip moves it. */
void atstBossShowTurret(Boss *boss)
{
    if (!IS_DEAD(boss)) {
        if (boss->state != BOSS_ASLEEP && boss->state != BOSS_THINKING && boss->state != BOSS_STARTUP) {
            if (boss->nodes[ATST_BOSS_PART_TURRET] != 0) {
                nodeSetMatrix(boss->nodes[ATST_BOSS_PART_TURRET], boss->turret);
                SHOW_NODE(boss->nodes[ATST_BOSS_PART_TURRET]);
                nodeShowDetail(boss->turret[3], boss->nodes[ATST_BOSS_PART_TURRET], gAtstBossDetailRanges,
                        DETAIL_CHILDREN);
            }
            HIDE_BOSS_NODE(boss->nodes[ATST_BOSS_PART_HEAD]);
        } else {
            if (boss->nodes[ATST_BOSS_PART_TURRET] != 0) {
                nodeSetMatrix(boss->nodes[ATST_BOSS_PART_TURRET], boss->turret);
            }
            HIDE_NODE(boss->nodes[ATST_BOSS_PART_TURRET]);
            if (boss->nodes[ATST_BOSS_PART_HEAD] != 0) {
                SHOW_NODE(boss->nodes[ATST_BOSS_PART_HEAD]);
                nodeShowDetail(POSITION(boss), boss->nodes[ATST_BOSS_PART_HEAD], gAtstBossDetailRanges,
                        DETAIL_CHILDREN);
            }
        }
    } else {
        HIDE_BOSS_NODE(boss->nodes[ATST_BOSS_PART_TURRET]);
        SHOW_BOSS_NODE(boss->nodes[ATST_BOSS_PART_HEAD]);
    }
}

/* guess: both timer updates use a statement macro. The comparison is in
 * float. PAL widens the old value at 0x80051AD4 and 0x80051B04. */
#define COUNT_DOWN_BOSS_TIMER(clock) { \
    float *timer = &(clock); \
    float remaining = *timer; \
    if (remaining > 0.0f) { \
        double previous = remaining; \
        *timer = previous - gFrameSeconds; \
    } \
}

/* One frame of a boss: aims, counts its times, runs its tasks and lets it decide. */
void bossUpdate(Boss *boss)
{
    /* guess: the active test keeps one pointer to the home record. */
    Prop *home;
    TaskList *tasks;
    int name;
    float health;

    const int aboutToDie = BOSS_ABOUT_TO_DIE;
    const float minimumHealth = 1.0f;
    const float landingHeight = 1.0f;

    Aim *aim;
    Vec4 *matrix;
    PointRay *goal;
    const float *position;

    if (boss != 0 && (home = boss->home) != 0 && home->node != 0 && (home->propFlags & PROP_SHOWN)
        && !(home->flags & ACTOR_OFF)) {
        aim = &boss->aim;
        matrix = boss->matrix;
        aimUpdate(aim, matrix);
        goal = (PointRay *)boss->tasks.goal;
        position = POSITION(boss);
        pointRayUpdate(goal, position);
        COUNT_DOWN_BOSS_TIMER(boss->cooldown);
        COUNT_DOWN_BOSS_TIMER(boss->flinchTime);

        switch (boss->state) {
        case BOSS_ABOUT_TO_DIE:
            break;
        case BOSS_DEAD:
            name = boss->name;
            if (name == BOSS_IG88 || name == BOSS_GLADIATOR || name == BOSS_SLAVE_ONE) {
                KindMessage message;

                message.kind = MESSAGE_LEVEL_END;
                actorSendAll(KIND_HUMAN, &message);
            }
            break;
        case BOSS_ASLEEP:
        default:
            if (boss->health < minimumHealth && !IS_DEAD(boss)) {
                bossSetState(boss, aboutToDie);
            } else {
                tasks = &boss->tasks;
                taskListRun(boss, tasks, gFrameSeconds);
            }
            break;
        case BOSS_LIFTOFF:
        case BOSS_LANDING:
            health = boss->health;
            if (health < minimumHealth && boss->name == BOSS_BOBA_FETT) {
                bossSetState(boss, aboutToDie);
            } else if (health < minimumHealth && !IS_DEAD(boss) && boss->floorHeight < landingHeight) {
                bossSetState(boss, aboutToDie);
            } else {
                tasks = &boss->tasks;
                taskListRun(boss, tasks, gFrameSeconds);
            }
            break;
        }

        switch (boss->name) {
        case BOSS_ATST:
            atstBossDecide(boss);
            break;
        case BOSS_IG88:
            ig88Decide(boss);
            break;
        case BOSS_BOBA_FETT:
            bobaFettDecide(boss);
            break;
        case BOSS_SLAVE_ONE:
            slaveOneDecide(boss);
            break;
        case BOSS_LOADER:
            loaderDroidDecide(boss);
            break;
        case BOSS_GLADIATOR:
            gladiatorDecide(boss);
            break;
        }
    }
}

#undef COUNT_DOWN_BOSS_TIMER

/* What follows each decision: the clips, the nodes, the floor and the movement. */

void bossTakeDamage(Boss *boss);
int bossHurtTargetOnTouch(Boss *boss);

#define UPDATE_ACTION(boss, actions) \
    action = &(boss)->action; \
    motion = &(boss)->motion; \
    actionUpdateIndexed(action, motion, actions); \
    motionUpdate(motion)

#define UPDATE_PARTS(boss) \
    for (i = 0; i < PART_COUNT; i++) { \
        if ((boss)->nodes[i] != 0) { \
            partMatrix = (boss)->parts[i]; \
            nodeGetMatrix((boss)->nodes[i], partMatrix); \
            node = (boss)->nodes[i]; \
            nodeSetVisible(node, 0, visible, 0, 0); \
        } \
    }

/* Moves the boss on towards its goal. */
#define APPROACH_GOAL(boss, tasks) \
    goal = (tasks)->goal; \
    offset[0] = goal[0] - (boss)->matrix[3][0]; \
    offset[1] = goal[1] - (boss)->matrix[3][1]; \
    offset[2] = goal[2] - (boss)->matrix[3][2]; \
    if ((boss)->moveSpeed > stopped && (tasks)->distance > minReach) { \
        vec3AddScaled(position, position, (boss)->moveSpeed / (tasks)->distance * gFrameSeconds, offset); \
    }

#define FIND_FLOOR(boss) \
    do { \
        vec3Set(base, baseX, baseY, baseZ); \
        areaHint = (boss)->area; \
        groundArea = areaPutOnFloor(areaHint, gBossFloorPoint, base, 0, tell); \
        (boss)->area = groundArea; \
    } while (0)

#define PLACE_SHADOW(boss) \
    do { \
        m[3][2] = gBossFloorPoint[2] + shadowLift; \
        mat4ToPose(m, &shadow); \
        shadow.angles[1] = shadowPitch; \
        shadow.angles[2] = shadowRoll; \
        mat4FromPose(m, &shadow); \
        shadowNode = (boss)->shadowNode; \
        nodeSetMatrix(shadowNode, m); \
    } while (0)

/* The second half of a frame: plays the clip, moves the boss, finds the floor, takes the damage. */
void bossUpdateLate(Boss *boss)
{
    /* guess: geometry, movement and floor-query settings. */
    Vec3 offset;
    const float loaderFacing = 0.5f;
    const double minReach = 0.1;
    Vec3 start = { 0.0f, 0.0f, 0.0f };  /* PAL copies it to the stack, nothing reads it later */
    int kind;
    const float stopped = 0.0f;
    float *goal;
    const float level = 0.0f;
    float *height;
    float *oldPosition;
    Pose *pose;
    Mat4 m;
    Mat4 other;

    /* State labels from the table copied in bossSetState. */
    const int ASLEEP = BOSS_ASLEEP, STANDING = BOSS_STANDING, LIFTOFF = BOSS_LIFTOFF;
    const int STARTUP = BOSS_STARTUP, LANDING = BOSS_LANDING, THINKING = BOSS_THINKING;
    Action *walkerActions = gAtstBossActions;
    Action *bobaActions = gBobaFettActions;
    Action *igActions = gIg88Actions;
    Action *gladActions = gGladiatorActions;

    const int forwardRow = 1;
    const float cycleStart = 0.0f, maxStride = 1.0f;
    const float modelScale = 1.0f, neutralRoot = 0.0f;
    const float turretHeight = 3.0f, turretTurn = 180.0f;
    const float upX = 0.0f, upY = 0.0f, upZ = 1.0f;
    float *rootTravel;
    float *heading;
    Vec4 *pivot;
    Vec4 *turret;
    Vec4 *matrix;
    Node *node;
    Vec4 *partMatrix;
    const int visible = NODE_SHOWN;
    Node *shadowNode;
    float *shadowOffset;
    float *shadowPosition;
    float *base;

    Vec3 move;
    Pose old;
    Pose shadow;
    const float shadowLift = 0.75f;
    const float shadowPitch = 0.0f, shadowRoll = 0.0f;
    const float baseX = 0.0f, baseY = 0.0f, baseZ = 0.0f;
    Area *areaHint;
    Area *groundArea;
    const int tell = 0;
    float time;
    ActionIndex *action;
    Motion *motion;
    int i;
    float *position;
    TaskList *tasks;

    if (IS_ACTIVE(boss)) {
        position = POSITION(boss);
        oldPosition = gBossOldPosition;
        vec3Copy(oldPosition, position);
        if (boss->state == ASLEEP) {
            if (boss->name == BOSS_ATST) {
                UPDATE_ACTION(boss, walkerActions);
            }
            return;
        }
        pose = &boss->pose;
        matrix = boss->matrix;
        mat4ToPose(matrix, pose);
        if (boss->motion.current != 0) {
            time = boss->motion.current->time;
        }
        kind = boss->name;
        switch (kind) {
        case BOSS_ATST:
            old = boss->pose;
            heading = boss->heading;
            turret = boss->turret;
            mat4GetRowVec3(turret, forwardRow, heading);
            if (boss->state != STANDING) {
                UPDATE_ACTION(boss, walkerActions);
            }

            /* Turn the walk clip's root motion into world movement and zero the root's local travel. */
            if (boss->motion.current != 0 && boss->rootNode != 0) {
                nodeGetMatrix(boss->rootNode, m);
                rootTravel = &m[3][1];
                vec3Set(move, 0, *rootTravel - boss->rootAhead, 0);
                boss->rootAhead = *rootTravel;
                *rootTravel = neutralRoot;
                nodeSetMatrix(boss->rootNode, m);
                if (!IS_DEAD(boss) && boss->state != THINKING && boss->state != STARTUP
                    && boss->state != STANDING) {
                    if (move[1] < cycleStart) {
                        move[1] += boss->strideLength;
                    }
                    if (move[1] <= maxStride) {
                        mat4TransformDirection(move, move, matrix);
                        boss->pose.position[0] = old.position[0] + move[0];
                        boss->pose.position[1] = old.position[1] + move[1];
                        boss->pose.position[2] = old.position[2] + move[2];
                        boss->matrix[3][0] = boss->pose.position[0];
                        boss->matrix[3][1] = boss->pose.position[1];
                        boss->matrix[3][2] = boss->pose.position[2];
                    }
                }

                /* Rebuild the turret matrix from the body, skeleton root and head offset, flipped 180 degrees. */
                COPY4(m[0], boss->matrix[0]);
                COPY4(m[1], boss->matrix[1]);
                COPY4(m[2], boss->matrix[2]);
                COPY4(m[3], boss->matrix[3]);
                mat4ScaleFirst(m, modelScale, modelScale, modelScale, m);
                nodeGetMatrix(boss->rootNode, other);
                mat4PreMultiply(m, other);
                mat4Identity(other);
                other[3][2] = turretHeight;
                mat4PreMultiply(m, other);
                pivot = boss->parts[ATST_BOSS_PART_HEAD];
                mat4Copy(other, pivot);
                mat4PreMultiply(m, other);
                mat4RotateFirst(m, turretTurn, upX, upY, upZ, m);
                mat4ScaleFirst(turret, 1, 1, 1, m);
            }
            break;
        case BOSS_BOBA_FETT:
            UPDATE_ACTION(boss, bobaActions);
            break;
        case BOSS_IG88:
            UPDATE_ACTION(boss, igActions);
            break;
        case BOSS_GLADIATOR:
            UPDATE_ACTION(boss, gladActions);
            break;
        }
        if (boss->motion.current != 0) {
            boss->clipTime = time;
        }

        /* Move the loader and Slave One toward their goals. Read the part matrices before showing the nodes. */
        kind = boss->name;
        switch (kind) {
        case BOSS_ATST:
            if (boss->state != STANDING) {
                UPDATE_PARTS(boss);
            }
            break;
        case BOSS_BOBA_FETT:
        case BOSS_GLADIATOR:
            UPDATE_PARTS(boss);
            break;
        case BOSS_LOADER:
            tasks = &boss->tasks;
            if (boss->moveSpeed > stopped && boss->aim.flatFacing >= loaderFacing
                && tasks->goalRadius < tasks->distance) {
                APPROACH_GOAL(boss, tasks);
            }
            UPDATE_PARTS(boss);
            break;
        default:
            tasks = &boss->tasks;
            if (boss->moveSpeed > stopped && tasks->goalRadius < tasks->distance) {
                APPROACH_GOAL(boss, tasks);
            }
            UPDATE_PARTS(boss);
            break;
        case BOSS_IG88:
            break;
        }

        /* Find the floor and lift any boss below it unless it is jumping or is the gladiator. */
        gBossFloorPoint[0] = boss->matrix[3][0];
        gBossFloorPoint[1] = boss->matrix[3][1];
        gBossFloorPoint[2] = boss->matrix[3][2];
        if (boss->name == BOSS_GLADIATOR) {
            gBossFloorPoint[2] += 30.0f;
        } else {
            gBossFloorPoint[2] += 8.5;
        }
        base = gBossScratchVec;
        FIND_FLOOR(boss);
        height = &boss->matrix[3][2];
        boss->floorHeight = *height - gBossFloorPoint[2];
        if (boss->floorHeight < level && boss->state != LANDING && boss->state != LIFTOFF
            && boss->name != BOSS_GLADIATOR) {
            boss->floorHeight = level;
            if (boss->name == BOSS_GLADIATOR) {
                gBossFloorPoint[2] += 30.0f;
            } else {
                gBossFloorPoint[2] += 8.5;
            }
            FIND_FLOOR(boss);
            *height = gBossFloorPoint[2];
        }
        kind = boss->name;
        switch (kind) {
        case BOSS_ATST:
            atstBossMove(boss);
            break;
        case BOSS_IG88:
            ig88Move(boss);
            break;
        case BOSS_BOBA_FETT:
            bobaFettMove(boss);
            break;
        case BOSS_SLAVE_ONE:
            slaveOneMove(boss);
            break;
        case BOSS_LOADER:
            loaderDroidMove(boss);
            break;
        case BOSS_GLADIATOR:
            gladiatorMove(boss);
            break;
        }

        /* Place the flat shadow 0.75 units above the floor, then apply frame damage and body hits. */
        if (boss->shadowNode != 0 && IS_ACTIVE(boss)) {
            if (boss->name == BOSS_ATST) {
                if (boss->nodes[ATST_BOSS_PART_TURRET] != 0) {
                    turret = boss->turret;
                    mat4Copy(m, turret);
                    PLACE_SHADOW(boss);
                }
            } else {
                mat4Identity(m);
                shadowOffset = boss->shadow;
                shadowPosition = m[3];
                mat4TransformPoint(shadowPosition, shadowOffset, matrix);
                PLACE_SHADOW(boss);
            }
        }
        bossTakeDamage(boss);
        bossHurtTargetOnTouch(boss);
    }
}

/* The macros take the node once, and the matrix only if the node exists. */
#define SET_VISIBILITY(source, mask) \
    { \
        Node *part = (source); \
        if (part != 0) { \
            int visibility = (mask); \
            nodeSetVisible(part, 0, visibility, 0, 0); \
        } \
    }

#define PLACE_NODE(source, transform) \
    { \
        Node *part = (source); \
        if (part != 0) { \
            Vec4 *matrix = (transform); \
            nodeSetMatrix(part, matrix); \
        } \
    }

/* Gives the nodes of the boss their places, or hides them. */
void bossDraw(Boss *boss)
{
    int kind;
    /* State labels from the table copied in bossSetState. */
    const int ASLEEP = BOSS_ASLEEP, DEAD = BOSS_DEAD, VISIBLE = BOSS_VISIBLE;
    const int HIDE = NODE_HIDDEN, SHOW = NODE_SHOWN;
    int waits = 0;              /* the boss is to be seen before it begins */
    int i;

    if (!IS_DEAD(boss)) {
        kind = boss->name;
        switch (kind) {
        case BOSS_ATST:
        case BOSS_LOADER:
            waits = 1;
            break;
        case BOSS_SLAVE_ONE:
            if (boss->state == VISIBLE) {
                waits = 1;
            }
            break;
        }
    }
    if (!IS_ACTIVE(boss) || (boss->state == ASLEEP && !waits)) {
        SET_VISIBILITY(boss->node, HIDE);
        SET_VISIBILITY(boss->shadowNode, HIDE);
        if (boss->name == BOSS_ATST) {
            SET_VISIBILITY(boss->nodes[ATST_BOSS_PART_TURRET], HIDE);
        }
    } else if (boss->state == DEAD && (boss->name == BOSS_GLADIATOR || boss->name == BOSS_LOADER)) {
        SET_VISIBILITY(boss->node, HIDE);
        SET_VISIBILITY(boss->shadowNode, HIDE);
        for (i = 0; i < PART_COUNT; i++) {
            SET_VISIBILITY(boss->nodes[i], HIDE);
        }
    } else {
        for (i = 0; i < PART_COUNT; i++) {
            PLACE_NODE(boss->nodes[i], boss->parts[i]);
        }
        SET_VISIBILITY(boss->shadowNode, SHOW);
        PLACE_NODE(boss->node, boss->matrix);
        if (boss->name == BOSS_ATST) {
            atstBossShowTurret(boss);
        }
    }
}

#define DAMAGE(scale) damage = hit->strength * (scale)

/* What is left of the health. Less counts on lower difficulties. */
#define HEALTH_LEFT(boss, levels) \
    if (DIFFICULTY == 0) { \
        left = (boss)->health / MAX_HEALTH; \
    } else { \
        left = (boss)->health / MAX_HEALTH * ((float)DIFFICULTY / (levels)); \
    }

#define REVIVE(boss) \
    if ((boss) != 0) { \
        (boss)->flags &= ~ACTOR_IGNORED; \
    } \
    (boss)->health = (DIFFICULTY - 1) * extraHealth + baseHealth

/* What a boss does with a message, mostly with a shot that has hit it. message and hit are the same one. */
void bossReceive(Boss *boss, ShotMessage *message, ShotMessage *hit)
{
    /* guess: part damage settings. The loader's weak-spot multiplier is single precision. */
    const double walkerPart0 = 0.5, walkerPart1 = 1.5, walkerParts5And6 = 0.05;
    const double shipParts1And2 = 1.5;
    const double gladPart = 0.3, gladPart1 = 0.6;
    const double loaderPart = 0.5;
    const float loaderWeakSpot = 6.0f;
    const float gladLoadScale = 2.0f, gladLoadStep = -0.5f;
    const float shipScale = 0.4f, shipStep = -0.1f;

    ShotMessage answer;
    const int traceActors = 0;
    float damage = 0.0f;
    const float minHealth = 1.0f;
    float left;
    Vec3 point;
    Vec3 offset;
    Actor *actor;
    const float shotRadius = 0.0f;
    Area *area;

    const float baseHealth = 500.0f, extraHealth = 250.0f;
    const float closeRange = 30.0f, minFacing = 0.5f;
    const float gladX = -16.0f, gladY = 13.0f;
    const float shipAltitude = 620.0f;
    const float shipYaw = 180.0f;

    int random;
    int i;
    Shield *part;

    switch (message->kind) {
    case MESSAGE_SHOT:
        /* Ignore shots during cutscenes. A hit can wake Gall's AT-ST without damaging it. */
        if (gCutsceneTime > 0.0f) {
            return;
        }
        if (boss->health >= minHealth) {
            switch (boss->name) {
            case BOSS_ATST:
                if (actorCount(KIND_BOSS) != 1) {
                    if (boss->state == BOSS_ASLEEP
                        && lineTrace(boss->aim.target->matrix[3], POSITION(boss), boss->area, &actor, &area,
                                     shotRadius, traceActors) <= 0.0f) {
                        answer.kind = MESSAGE_START;
                        actorSend((Actor *)boss, &answer);
                        return;
                    }
                    if (boss->state == BOSS_STARTUP) {
                        bossSetState(boss, BOSS_ACTIVE);
                        return;
                    }
                }
                break;
            }
        }
        if ((Actor *)boss == message->sender || boss->state == BOSS_ASLEEP || boss->state == BOSS_STARTUP
            || boss->health <= 0.0f || IS_DEAD(boss) || boss->cooldown > 0.0f) {
            return;
        }

        /* Scale by difficulty. Rear hits can hurt the gladiator and loader more. Slave One resists front hits. */
        switch (boss->name) {
        case BOSS_ATST:
            hit->strength *= BY_DIFFICULTY(1.0, 0.75, 0.5);
            break;
        case BOSS_LOADER:
            hit->strength *= BY_DIFFICULTY(0.4, 0.4, 0.33);
            break;
        case BOSS_BOBA_FETT:
            hit->strength *= BY_DIFFICULTY(0.85, 0.5, 1.0);
            break;
        case BOSS_SLAVE_ONE:
            hit->strength *= BY_DIFFICULTY(0.75, 0.5, 0.35);
            break;
        case BOSS_GLADIATOR:
            hit->strength *= BY_DIFFICULTY(1.0, 0.75, 0.5);
            break;
        case BOSS_IG88:
            hit->strength *= BY_DIFFICULTY(0.4, 0.4, 1.4);
            break;
        }
        vec3Copy(point, message->position);
        offset[0] = boss->matrix[3][0] - point[0];
        offset[1] = boss->matrix[3][1] - point[1];
        offset[2] = boss->matrix[3][2] - point[2];
        if (vec3Dot(boss->matrix[1], offset) >= 0.0f) {
            if (boss->name == BOSS_GLADIATOR || boss->name == BOSS_LOADER) {
                hit->strength *= gladLoadScale + gladLoadStep * (DIFFICULTY - 1);
            }
        } else if (boss->name == BOSS_SLAVE_ONE) {
            hit->strength *= shipScale + shipStep * (DIFFICULTY - 1);
        }
        if (message->flags & SHOT_HITS_PART) {
            if (message->part != 0) {
                /* Match the hit shield part to apply its damage multiplier, from legs up to weak spots. */
                for (i = 0; i < PART_COUNT; i++) {
                    if (boss->partActors != 0 && boss->partHealth[i] > 0.0f
                        && (Actor *)(part = boss->partActors[i]) == message->part
                        && part != 0 && part->actor.radius > 0.0f) {
                        switch (boss->name) {
                        case BOSS_ATST:
                            switch (i) {
                            case ATST_BOSS_PART_HEAD:
                                DAMAGE(walkerPart0);
                                break;
                            case ATST_BOSS_PART_HIP:
                                DAMAGE(walkerPart1);
                                break;
                            case ATST_BOSS_PART_LEFT_LEG:
                            case ATST_BOSS_PART_RIGHT_LEG:
                                DAMAGE(walkerParts5And6);
                                break;
                            case ATST_BOSS_PART_FRONT_GUN:
                            case ATST_BOSS_PART_LEFT_GUN:
                            case ATST_BOSS_PART_RIGHT_GUN:
                                break;
                            }
                            if (boss->state == BOSS_THINKING) {
                                bossSetState(boss, BOSS_ACTIVE);
                            }
                            break;
                        case BOSS_SLAVE_ONE:
                            switch (i) {
                            case SLAVE_ONE_PART_GUN:
                                DAMAGE(1.0);
                                break;
                            case SLAVE_ONE_PART_LEFT_WING:
                            case SLAVE_ONE_PART_RIGHT_WING:
                                DAMAGE(shipParts1And2);
                                break;
                            case SLAVE_ONE_PART_BODY:
                                DAMAGE(1.0);
                                break;
                            case SLAVE_ONE_PART_ENGINE_1:
                            case SLAVE_ONE_PART_ENGINE_2:
                            case SLAVE_ONE_PART_ENGINE_3:
                                DAMAGE(2.0);
                                break;
                            default:
                                DAMAGE(1.0);
                                break;
                            }
                            if (boss->partHealth[i] <= 0.0f && i >= SLAVE_ONE_PART_ENGINE_1
                                && i < SLAVE_ONE_PART_FLAME_1) {
                                HIDE_BOSS_NODE(boss->nodes[i + (SLAVE_ONE_PART_FLAME_1 - SLAVE_ONE_PART_ENGINE_1)]);
                            }
                            break;
                        case BOSS_GLADIATOR:
                            switch (i) {
                            default:
                                DAMAGE(gladPart);
                                break;
                            case GLADIATOR_PART_BODY:
                                DAMAGE(gladPart1);
                                break;
                            case GLADIATOR_PART_HEAD:
                                DAMAGE(2.0);
                                break;
                            }
                            break;
                        case BOSS_LOADER:
                            switch (i) {
                            default:
                                DAMAGE(loaderPart);
                                break;
                            case LOADER_PART_SHOULDERS:
                                DAMAGE(loaderPart);
                                break;
                            case LOADER_PART_WEAK_SPOT:
                                DAMAGE(loaderWeakSpot);
                                break;
                            }
                            break;
                        }
                        break;
                    }
                }
            } else if (IS_SOLID(boss)) {
                /* Body hits use scaled damage. Fett and IG-88 can flinch or fire back. Fett can also jump. */
                switch (boss->name) {
                default:
                    damage = hit->strength;
                    break;
                case BOSS_BOBA_FETT:
                    damage = hit->strength;
                    HEALTH_LEFT(boss, 2);
                    if (boss->state != BOSS_HIT && !IS_DEAD(boss) && boss->flinchTime <= 0.0f
                        && boss->state != BOSS_LIFTOFF) {
                        if (left < RANDOM()) {
                            bossSetState(boss, BOSS_HIT);
                        } else if (RANDOM() < left / 2) {
                            bossSetState(boss, BOSS_LIFTOFF);
                        } else {
                            bossSetState(boss, BOSS_FIRING);
                        }
                    }
                    break;
                case BOSS_IG88:
                    damage = hit->strength;
                    if (!IS_DEAD(boss) && boss->state != BOSS_LIFTOFF && boss->state != BOSS_LANDING
                        && boss->flinchTime <= 0.0f && boss->state != BOSS_HIT && gIg88RunawayWaypoint < 0) {
                        HEALTH_LEFT(boss, 3);
                        random = randomNumber();
                        if (boss->aim.distance < closeRange && left < random / 2147483648.0f
                            && boss->state != BOSS_RUNAWAY && boss->flinchTime <= 0.0f) {
                            bossSetState(boss, BOSS_HIT);
                        } else if ((boss->state == BOSS_ACTIVE || boss->state == BOSS_FIRING
                                    || boss->state == BOSS_STANDING)
                                   && boss->aim.flatFacing >= minFacing && bossSeesTarget(boss, 0)) {
                            if (boss->aim.distance < closeRange) {
                                bossSetState(boss, BOSS_FIRING);
                            } else {
                                bossSetState(boss, BOSS_ACTIVE);
                            }
                        }
                    }
                    break;
                }
            }
        }
        /* Keep the strongest hit of the frame. The flying gladiator tries to fire back. */
        if (damage > boss->damage) {
            boss->damage = damage;
        }
        if (boss->name == BOSS_GLADIATOR) {
            switch (boss->stage) {
            case GLADIATOR_STAGE_HOVER:
            case GLADIATOR_STAGE_HEAD:
                if (boss->state != BOSS_FIRING) {
                    bossSetState(boss, BOSS_FIRING);
                }
                break;
            }
        }
        break;
    case MESSAGE_START:
        if (boss->state == BOSS_ASLEEP) {
            boss->aim.target = actorGet(KIND_HUMAN, 0);
            boss->timer = 0;
            boss->firstArmPart = 0;
            boss->firstArmSpeed = 0.0f;
            boss->shots.time = 0.0f;
            boss->shots.step = 0;
            boss->flinchTime = 0.0f;
            boss->stage = 0;
            boss->damage = 0.0f;
            SHOW_NODE(boss->node);
            REVIVE(boss);
            bossSetState(boss, BOSS_STARTUP);
        }
        break;
    case MESSAGE_VANISH:
        bossSetState(boss, BOSS_ASLEEP);
        break;
    case MESSAGE_PUSH:
        /* A punch that hits the player can reverse an arm early, but only during the first arm's turn. */
        if (boss->name == BOSS_LOADER && gLoaderDroidPushStage != boss->stage) {
            gLoaderDroidPushStage = boss->stage;
            if (boss->stage == LOADER_STAGE_FIRST_ARM) {
                if (boss->firstArmStep < ARM_STEP_BACK) {
                    boss->firstArmStep = 2 * ARM_STEP_BACK - boss->firstArmStep;
                    boss->firstArmSpeed = -boss->firstArmSpeed;
                } else if (boss->secondArmStep < ARM_STEP_BACK) {
                    boss->secondArmStep = 2 * ARM_STEP_BACK - boss->secondArmStep;
                    boss->secondArmSpeed = -boss->secondArmSpeed;
                }
            }
        }
        break;
    case MESSAGE_APPEAR:
        if (boss->name == BOSS_SLAVE_ONE) {
            bossSetState(boss, BOSS_LIFTOFF);
        }
        break;
    case MESSAGE_SHOW_BOSS:
        bossSetState(boss, BOSS_VISIBLE);
        break;
    case MESSAGE_HIDE_BOSS:
        bossSetState(boss, BOSS_ASLEEP);
        break;
    case MESSAGE_LOAD:
        /* Reset health, timers and starting pose on level load, plus per-boss initial parts or state. */
        boss->aim.target = actorGet(KIND_HUMAN, 0);
        boss->timer = 0;
        boss->firstArmPart = 0;
        boss->firstArmSpeed = 0.0f;
        boss->shots.time = 0.0f;
        boss->shots.step = 0;
        boss->flinchTime = 0.0f;
        boss->stage = 0;
        boss->damage = 0.0f;
        boss->cooldown = 0.0f;
        REVIVE(boss);
        vec3Copy(boss->pose.position, boss->home->propPose.position);
        vec3Copy(boss->pose.angles, boss->home->propPose.angles);
        mat4FromPose(boss->matrix, &boss->pose);
        mat4Identity(boss->turret);
        vec3Copy(boss->patrol[0], boss->home->propPose.position);
        switch (boss->name) {
        case BOSS_IG88:
            bossSetState(boss, BOSS_STARTUP);
            break;
        case BOSS_LOADER:
            bossSetState(boss, BOSS_ASLEEP);
            part = boss->partActors[LOADER_PART_WEAK_SPOT];
            vec3Set(part->offset, 0.0f, 0.0f, 10.0f);
            boss->parts[LOADER_PART_LIFT][3][1] = 0.0f;
            boss->parts[LOADER_PART_LIFT][3][2] = 6.5f;
            nodeSetMatrix(boss->nodes[LOADER_PART_LIFT], boss->parts[LOADER_PART_LIFT]);
            boss->parts[LOADER_PART_SHOULDERS][3][2] = 3.0f;
            boss->partActors[LOADER_PART_SHOULDERS]->offset[2] -= 1.0f;
            nodeSetMatrix(boss->nodes[LOADER_PART_SHOULDERS], boss->parts[LOADER_PART_SHOULDERS]);
            boss->parts[LOADER_PART_WEAK_SPOT][3][1] = 0.0f;
            boss->parts[LOADER_PART_WEAK_SPOT][3][2] = 2.0f;
            nodeSetMatrix(boss->nodes[LOADER_PART_WEAK_SPOT], boss->parts[LOADER_PART_WEAK_SPOT]);
            gLoaderDroidLiftFrames = 0;
            D_800DF710 = 0;
            D_800DF708 = D_800DE6BC[0];
            gLoaderDroidLiftStep = 0.06f;
            loaderDroidResetArms(boss);
            break;
        case BOSS_GLADIATOR:
            vec3Copy(boss->patrol[0], boss->home->propPose.position);
            vec3Copy(boss->pose.position, boss->patrol[0]);
            mat4FromPose(boss->matrix, &boss->pose);
            break;
        case BOSS_SLAVE_ONE:
            boss->patrol[0][2] = boss->minZ = shipAltitude;
            break;
        }
        break;
    case MESSAGE_RETREAT:
        /* On respawn, reposition most active bosses. IG-88 and the gladiator's detached head stay in place. */
        if (boss->state != BOSS_ASLEEP && !IS_DEAD(boss) && !IS_DEAD(boss) && !(boss->health <= minHealth)) {
            switch (boss->name) {
            case BOSS_GLADIATOR:
                switch (boss->stage) {
                case GLADIATOR_STAGE_WALK:
                    boss->pose.position[0] = gladX;
                    boss->pose.position[1] = gladY;
                    boss->pose.position[2] = boss->patrol[0][2];
                    vec3Set(boss->pose.angles, 0.0f, 0.0f, 0.0f);
                    mat4FromPose(boss->matrix, &boss->pose);
                    bossSetState(boss, BOSS_ACTIVE);
                    break;
                case GLADIATOR_STAGE_HOVER:
                    boss->pose.position[0] = gladX;
                    boss->pose.position[1] = gladY;
                    boss->pose.position[2] = boss->patrol[0][2];
                    vec3Set(boss->pose.angles, 0.0f, 0.0f, 0.0f);
                    mat4FromPose(boss->matrix, &boss->pose);
                    bossSetState(boss, BOSS_ACTIVE);
                    break;
                case GLADIATOR_STAGE_HEAD:
                    bossSetState(boss, BOSS_ACTIVE);
                    break;
                }
                break;
            case BOSS_BOBA_FETT:
                vec3Copy(boss->pose.position, gBobaFettFirstGoal);
                vec3Set(boss->pose.angles, 0.0f, 0.0f, 0.0f);
                mat4FromPose(boss->matrix, &boss->pose);
                bossSetState(boss, BOSS_STANDING);
                break;
            case BOSS_SLAVE_ONE:
                vec3Copy(boss->pose.position, boss->patrol[0]);
                vec3Set(boss->pose.angles, shipYaw, 0.0f, 0.0f);
                mat4FromPose(boss->matrix, &boss->pose);
                bossSetState(boss, BOSS_ACTIVE);
                break;
            case BOSS_LOADER:
                vec3Copy(boss->pose.position, boss->home->propPose.position);
                vec3Copy(boss->pose.angles, boss->home->propPose.angles);
                mat4FromPose(boss->matrix, &boss->pose);
                bossSetState(boss, BOSS_ACTIVE);
                loaderDroidResetArms(boss);
                break;
            case BOSS_ATST:
                vec3Copy(boss->pose.position, boss->home->propPose.position);
                vec3Copy(boss->pose.angles, boss->home->propPose.angles);
                mat4FromPose(boss->matrix, &boss->pose);
                bossSetState(boss, BOSS_THINKING);
                break;
            case BOSS_IG88:
                break;
            }
        }
        break;
    }
}

/* guess: unused detail distances, the same pair as gAtstBossDetailRanges. No indexed user is known. */
float D_800DF834[] = { 200.0f, -1.0f };
