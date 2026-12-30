#include "actor_lists.h"
#include "boss_move.h"
#include "node_matrices.h"
#include "turret.h"
#include "frame_time.h"
#include "camera.h"
#include "boss_events.h"
#include "info_actor.h"
#include "flight_path.h"
#include "actor_message.h"
#include "counter.h"
#include "boss_step.h"
#include "missile.h"
#include "object.h"
#include "scene.h"

/* guess: the navigation and boss update routines shared an object. See docs/facts.md. */

#define ACTOR_DEAD 0x20
#define GLAD_WAYPOINT_COUNT 52
#define BOBA_PLACE_COUNT 14

/* where the two guns of 'slav' are */
Mat4 D_800DE320 = {
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { -2.0f, 5.0f, 0.0f, 1.0f },
};
Mat4 D_800DE360 = {
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 2.0f, 5.0f, 0.0f, 1.0f },
};
/* times between their shots */
float D_800DE3A0[] = { 0.4f, 0.2f, 0.6f, 0.5f, 0.8f, 0.2f, 0.4f, 0.64f, 0.3f };
/* where the guns of 'ATST' are: two in the middle, two outside */
Mat4 D_800DE3C4[4] = {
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
float D_800DE4C4[3][22] = {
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
Action D_800DE5CC[] = {            /* 'ATST' */
    { 0, 'AWLK', 0.0f, 0.5f, 12.0f, 0.0f, 0.8f, 0, 0 },
    { 1, 'ADIE', 0.0f, 0.5f, 10.0f, 0.0f, 2.0f, -1, 1 },
    { 2, 'AFGT', 0.0f, 0.5f, 10.0f, 0.0f, 2.0f, -1, 0 },
    { -1 }
};
/* where the shots of the two arms start */
Vec3 D_800DE65C[2][4] = {
    { { 0.5f, 0.0f, 0.0f }, { -0.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.5f }, { 0.0f, 0.0f, -0.5f } },
    { { 0.5f, 0.0f, 0.0f }, { -0.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.5f }, { 0.0f, 0.0f, -0.5f } },
};
/* guess: nine times between the shots of 'load'. Only the first is used, in func_8004F858. */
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

LoadArmWord D_800DE6E0[LOAD_ARM_SEQUENCE_LENGTH - 1] = {
    { 0 }, { 1 }, { 0 }, { 0 }, { 1 }, { 0 }, { 1 }, { 1 }, { 0 },
    { 1 }, { 0 }, { 1 }, { 1 }, { 0 }, { 0 }, { 1 }, { 0 }, { 1 },
};
LoadArmWord D_800DE728 = { 0 };
#define LOAD_ARM_WORD(i) ((LoadArmWord *)((unsigned int)D_800DE6E0 + (i) * sizeof(LoadArmWord)))

float D_800DE72C = 0.0f;        /* time until 'glad' becomes active */
Action D_800DE730[] = {            /* 'glad' */
    { 0, 'GWAK', 0.0f, 0.01f, 5.0f, 0.0f, 1.0f, -1, 0 },
    { 1, 'GWLK', 0.0f, 0.01f, 10.0f, 0.0f, 1.0f, 1, 0 },
    { 2, 'GDUP', 0.0f, 0.01f, 10.0f, 0.0f, 0.1f, -1, 0 },
    { 3, 'GDWN', 0.0f, 0.01f, 10.0f, 0.0f, 0.5f, -1, 0 },
    { 4, 'GDIE', 0.0f, 0.5f, 15.0f, 2.0f, 2.0f, -1, 0 },
    { 5, 'GRSE', 0.0f, 0.1f, 7.0f, 4.0f, 4.0f, 6, 0 },
    { 6, 'GDUP', 0.0f, 1.0f, 10.0f, 0.0f, 0.1f, -1, 0 },
    { -1 }
};
Vec3 D_800DE850 = { 31.0f, -34.0f, 123.0f };  /* the center of the room of 'glad' */
/* times between the shots of 'glad' */
float D_800DE85C[] = { 0.2f, 0.2f, 0.3f, 0.1f, 0.4f, 0.2f, 0.75f, 0.34f, 0.1f };
float D_800DE880[] = { 0.4f, 0.2f, 0.3f, 0.75f, 0.4f, 0.2f, 0.75f, 0.34f, 0.5f };
Vec3 D_800DE8A4 = { 4.0f, 4.0f, 12.0f };  /* where the shots start: the two arms */
Vec3 D_800DE8B0 = { -7.0f, 4.0f, 12.0f };  /* the second arm */
Vec3 D_800DE8BC = { 0.0f, 1.0f, 20.0f };  /* the beam */
/* The waypoints of 'glad' and for each the numbers of the waypoints that it leads to, see func_800055D8. */
Vec3 D_800DE8C8[GLAD_WAYPOINT_COUNT] = {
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
int D_800DEB38[GLAD_WAYPOINT_COUNT][LINK_COUNT] = {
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
Action D_800DF1B8[] = {            /* 'boba' */
    { 0, 'BSTD', 0.0f, 0.2f, 15.0f, 0.0f, 1.0f, -1, 0 },
    { 1, 'BOFF', 0.0f, 0.01f, 15.0f, 0.0f, 0.5f, 2, 0 },
    { 2, 'BRSE', 0.0f, 0.01f, 15.0f, 0.0f, 1.0f, -1, 0 },
    { 3, 'BFAL', 0.0f, 0.01f, 15.0f, 0.0f, 1.0f, -1, 0 },
    { 4, 'BHVR', 0.0f, 1.0f, 15.0f, 0.0f, 1.0f, 4, 0 },
    { 5, 'BLND', 0.0f, 0.01f, 15.0f, 0.0f, 1.0f, -1, 0 },
    { 6, 'BSHT', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, -1, 0 },
    { 7, 'BMIS', 0.0f, 0.01f, 15.0f, 1.0f, 1.0f, -1, 0 },
    { 8, 'BFLM', 0.0f, 0.01f, 30.0f, 0.0f, 0.5f, -1, 0 },
    { 9, 'BHIT', 0.0f, 0.2f, 15.0f, 1.0f, 1.0f, -1, 1 },
    { 10, 'BHT2', 0.0f, 0.2f, 15.0f, 1.0f, 1.0f, -1, 1 },
    { 11, 'BCSH', 0.0f, 0.01f, 20.0f, 1.0f, 1.0f, 11, 2 },
    { 12, 'BLND', 0.1f, 0.01f, 15.0f, 0.0f, 1.0f, -1, 0 },
    { 13, 'BLND', 0.0f, 0.01f, 3.0f, 0.0f, 0.2f, -1, 0 },
    { -1 }
};
/* times between the shots of 'boba' */
float D_800DF3D4[] = { 0.15f, 0.2f, 0.3f, 0.35f, 0.2f, 0.1f, 0.3f, 0.12f, 0.25f };
Vec3 D_800DF3F8 = { -0.5f, 2.5f, 4.5f };  /* where the guns of 'boba' are: low in the air */
Vec3 D_800DF404 = { 0.5f, 2.0f, 5.0f };  /* the hand gun */
Vec3 D_800DF410 = { -1.5f, 0.5f, 4.5f };  /* gun 1 */
Vec3 D_800DF41C = { 0.0f, 3.0f, 4.0f };  /* gun 2 */
Vec3 D_800DF428 = { -190.0f, 312.0f, 596.0f };  /* first destination of 'boba' */
Vec3 D_800DF434 = { -139.0f, 269.0f, 596.0f };  /* camera for 'boba' and 'slav' */
Vec3 D_800DF440[BOBA_PLACE_COUNT] = {     /* candidate landing places */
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
Action D_800DF4E8[] = {            /* 'IG88' */
    { 0, 'IWLK', 0.0f, 0.01f, 45.0f, 0.0f, 1.0f, 0, 0 },
    { 1, 'ISTD', 0.0f, 0.01f, 35.0f, 0.0f, 1.0f, 1, 0 },
    { 2, 'ISHT', 0.0f, 0.01f, 35.0f, 0.0f, 1.0f, -1, 0 },
    { 3, 'IFLM', 0.0f, 0.01f, 35.0f, 0.0f, 1.0f, -1, 0 },
    { 4, 'IOFF', 0.0f, 0.01f, 25.0f, 0.0f, 0.5f, 5, 0 },
    { 5, 'IRSE', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, -1, 0 },
    { 6, 'ILND', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, -1, 0 },
    { 7, 'IFAL', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, -1, 0 },
    { 8, 'IAIM', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, -1, 0 },
    { 9, 'IHIT', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, -1, 1 },
    { 10, 'IDIE', 0.0f, 0.01f, 25.0f, 0.0f, 1.0f, -1, 2 },
    { -1 }
};
Vec3 D_800DF698 = { 1.25f, 3.5f, 3.75f };  /* where the two guns of 'IG88' are */
Vec3 D_800DF6A4 = { -2.37f, 4.6f, 4.82f };  /* the second gun */
/* times between the shots of the first gun */
float D_800DF6B0[] = { 0.2f, 0.2f, 0.3f, 0.1f, 0.4f, 0.2f, 0.75f, 0.34f, 0.1f };
Vec3 D_800DF6D4 = { 0.0f, 0.0f, 0.0f };  /* always 0, offset of a shot */
float D_800DF6E0 = 0.0f;        /* time until the next sound of a hit */
float D_800DF6E4 = 0.0f;        /* how far func_8003E850 last lowered a place */
float D_800DF6E8 = -1.0f;       /* time left of the end of the fight, negative before */
int D_800DF6EC = 0;             /* frames for which the target was not straight ahead */
float D_800DF6F0 = 0.0f;        /* angles and height in the last frame */
float D_800DF6F4 = 0.0f;
float D_800DF6F8 = 0.0f;
int D_800DF6FC = -1;            /* goal, or less than 0 */
int D_800DF700 = -1;            /* stage of the last push */
int D_800DF704 = 15;            /* frames of recoil that remain for 'load' */
float D_800DF708 = 0.0f;        /* guess: float, only ever set, from D_800DE6BC */
float D_800DF70C = 0.06f;       /* step of the recoil per frame, below 0 on the way back */
int D_800DF710 = 0;             /* guess: int, only ever set to 0 */
int D_800DF714 = 0;             /* index in D_800DE6E0 */

Waypoint D_8018D510[GLAD_WAYPOINT_COUNT];

/* Floor point, room geometry, jump parameters and path search workspace.
 * guess: 150 records of 12 bytes fill the range between the two search buffers. */
Vec3 D_8018EB00;
float D_8018EB0C;
float D_8018EB10;
float D_8018EB14;
Vec3 D_8018EB18;
Vec3 D_8018EB28;               /* level direction to the goal */
float D_8018EB34;
float D_8018EB38;
float D_8018EB3C;
float D_8018EB40;              /* time since the start of a jump */
float D_8018EB44;              /* height to fly at */
int D_8018EB48;
float D_8018EB4C;              /* duration of the jump */
Vec3 D_8018EB50;               /* its end */
Vec3 D_8018EB60;
Step D_8018EB70[150];
Nearest D_8018F278;

float (*D_8018F2B8)[4];
Vec3 D_8018F2C0;
Vec3 D_8018F2D0;
Boss *D_8018F2DC;    /* guess: whom the camera follows */
Vec3 D_8018F2E0;         /* where the target was */
float D_8018F2EC;        /* and its direction */
Boss *D_8018F2F0;        /* 'boba' */
Boss *D_8018F2F4;        /* 'slav' */
float D_8018F2F8;        /* time left */
float D_8018F2FC;        /* angle now */
float D_8018F300;        /* degrees per second */
float D_8018F304;        /* middle angle */
Vec3 D_8018F308;         /* where it starts */
float D_8018F314;        /* error of the height angle */
float D_8018F318;
float D_8018F31C;
float D_8018F320;
float D_8018F324;

/* Turns the heading to the middle of the target, or back to row 1 of m, and writes the rows of m. */
void func_8003DB00(Boss *boss, Mat4 m)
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

    time = D_80190068;
    maxTime = 0.1f;
    if (time > maxTime) {
        time = maxTime;
    }
    mat4GetRow3(m, 3, position);
    mat4GetRow3(m, 1, forward);
    vec3Copy(origin, position);
    if (boss->aim.target != 0) {
        mat4GetRow3(boss->aim.target->matrix, 3, targetPosition);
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

void func_8003DDF4(void)
{
}

/* Shoots, a few degrees beside the direction of m. */
void func_8003DDFC(Mat4 m, const Vec3 offset, Area *area, float time, float speed, float length,
                   float strength, unsigned int flags, Actor *owner)
{
    Pose pose;
    float spread;

    spread = BY_DIFFICULTY(3.0f, 2.0f, 1.0f);
    func_800105F8(m, &pose);
    pose.angles[0] += ((float)func_800B9750() / 1073741824.0f - 1.0f) * spread;
    pose.angles[1] += ((float)func_800B9750() / 1073741824.0f - 1.0f) * spread;
    pose.position[0] = m[3][0];
    pose.position[1] = m[3][1];
    pose.position[2] = m[3][2];
    func_80010B54(m, &pose);
    func_800324B0(m, offset, area, time, speed, length, strength, flags, owner);
}

/* Prepares a jump. */
void func_8003DF54(float speed, float from, float to, float top)
{
    float height;
    float slope;
    float root;

    height = from - top;
    slope = speed * speed / (4.0f * height);
    root = sqrtf(speed * speed - 4.0f * slope * (from - to));
    D_8018EB34 = (-speed - root) / (2 * slope);
    D_8018EB38 = D_8018EB34 * D_8018EB34 / (2 * height);
}

/* Moves the boss through its jump. */
void func_8003DFF4(Boss *boss)
{
    if (boss->state == 9 || boss->state == 13 || boss->state == 3) {
        D_8018EB40 += D_80190068;
        if (D_8018EB40 < D_8018EB4C) {
            if (boss->jumpSpeed > 0.0f) {
                boss->matrix[3][2] = D_8018EB34 * D_8018EB40 + D_8018EB3C + D_8018EB38 * D_8018EB40 * D_8018EB40 / 2;
                vec3AddScaled(boss->matrix[3], boss->matrix[3], boss->jumpSpeed * D_80190068, D_8018EB60);
                if (boss->matrix[3][2] < D_8018EB00[2]) {
                    boss->matrix[3][2] = D_8018EB00[2];
                }
            }
        } else if (boss->jumpSpeed > 0.0f) {
            vec3Copy(boss->matrix[3], D_8018EB50);
            vec3Copy(boss->pose.position, D_8018EB50);
            boss->jumpSpeed = 0.0f;
        }
        boss->pose.position[2] = boss->matrix[3][2];
    }
}

/* 1 if the boss can shoot at its target: nothing is between them, or only an actor of the kind other. */
int func_8003E168(Boss *boss, int other)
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
    if (boss->name != 'glad' && boss->aim.flatFacing < 0) {
        return 0;
    }
    switch (boss->name) {
    case 'boba':
        vec3Set(from, 0.0f, 0.0f, 6.0f);
        break;
    case 'IG88':
        if (boss->shots.gun == 0) {
            vec3Copy(from, D_800DF698);
            from[1] -= 1.0f;
        } else {
            vec3Copy(from, D_800DF6A4);
            from[1] -= 3.0f;
        }
        break;
    case 'ATST':
        vec3Set(from, 0.0f, 0.0f, 15.0f);
        break;
    case 'slav':
        vec3Set(from, 0.0f, 0.0f, 0.0f);
        break;
    case 'load':
        vec3Set(from, 0.0f, 0.0f, 6.0f);
        break;
    case 'glad':
        switch (boss->stage) {
        case 0:
            vec3Set(from, 0.0f, 0.0f, 20.0f);
            break;
        case 1:
            vec3Set(from, 0.0f, 0.0f, 15.0f);
            break;
        case 2:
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
    case 'ATST':
    case 'load':
    case 'slav':
        actor = 0;
        to[2] += boss->aim.target->bottom;
        lowDistance = func_80065DF0(to, from, boss->area, &actor, &area, 0.0f, 0);
        vec3Copy(to, boss->aim.target->matrix[3]);
        to[2] += boss->aim.target->top;
        highDistance = func_80065DF0(to, start, boss->area, &actor, &area, 0.0f, 0);
        if (highDistance >= 0.0f) {
            /* guess: a separate upper-ray test before checking the lower ray.
             * Only the paired result and the actor check affect visibility. */
        }
        if (lowDistance >= 0.0f && actor != 0 && actor != boss->aim.target) {
            func_800B9A64(actor->kind);
            if (other != actor->kind) {
                return 0;
            }
            return 1;
        }
        if ((lowDistance >= 0 && highDistance >= 0) || boss->aim.flatFacing < boss->minFacing) {
            return 0;
        }
        return 1;
    case 'glad':
        actor = 0;
        to[2] += boss->aim.target->bottom;
        to[2] += boss->aim.target->top;
        distance = func_80065DF0(to, from, boss->area, &actor, &area, 0.0f, 0);
        if (distance >= 0.0f && actor != 0 && actor != boss->aim.target) {
            func_800B9A64(actor->kind);
            if (other != actor->kind) {
                return 0;
            }
            return 1;
        }
        switch (boss->stage) {
        case 0:
            if (distance >= 0 || boss->aim.flatFacing < boss->minFacing) {
                return 0;
            }
            return 1;
        case 1:
        case 2:
            if (distance >= 0) {
                return 0;
            }
            return 1;
        }
        break;
    case 'boba':
        actor = 0;
        to[2] += boss->aim.target->bottom + (boss->aim.target->top - boss->aim.target->bottom) / 2;
        distance = func_80065DF0(to, from, boss->area, &actor, &area, 0.0f, 0);
        if (distance >= 0.0f && actor != 0 && actor != boss->aim.target) {
            func_800B9A64(actor->kind);
            if (other != actor->kind) {
                return 0;
            }
            return 1;
        }
        if (distance >= 0 || boss->aim.flatFacing < boss->minFacing) {
            return 0;
        }
        return 1;
    case 'IG88':
        actor = 0;
        to[2] += boss->aim.target->bottom + boss->aim.target->top;
        distance = func_80065DF0(to, from, boss->area, &actor, &area, 0.0f, 0);
        if (distance >= 0.0f && actor != 0 && actor != boss->aim.target) {
            func_800B9A64(actor->kind);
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
void func_8003E850(Vec3 point, float *drop, float height)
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
    vec3Set(D_800DF6D4, 0.0f, 0.0f, 0.0f);
    area = func_8000C570(0, top, D_800DF6D4, 0, 0);
    vec3Copy(top, point);
    top[2] += height;
    vec3Copy(bottom, top);
    bottom[2] -= 100.0f;
    distance = func_80065CF4(bottom, top, area, &actor, &hitArea, 0.0f, 0, hit, normal);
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
    func_800105F8(actor->matrix, &actor->pose); \
}

#define APPLY_BOSS_POSE(b) { \
    Boss *actor = (b); \
    Vec4 *matrix = actor->matrix; \
    Pose *pose = &actor->pose; \
    Aim *aim = &actor->aim; \
    func_80010B54(matrix, pose); \
    func_800049E0(aim, matrix); \
}

/* For task kind 1 the first two values enable the turn and limit its angle in degrees. */
int func_8003E990(Boss *boss, const Task *task)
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
    if (boss != 0 && boss->aim.target != 0 && boss->state != 7) {
        func_800049E0(&boss->aim, boss->matrix);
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

int func_8003EB44(Boss *boss, const Task *task)
{
    return 0;
}

/* Goes to the target. */
int func_8003EB54(Boss *boss, const Task *task)
{
    if (boss != 0 && boss->flags & ACTOR_DEAD) {
        return 0;
    }
    if (boss != 0 && boss->aim.target != 0) {
        vec3Copy(boss->tasks.goal, boss->aim.target->matrix[3]);
    }
    return ACTION_DONE;
}

int func_8003EBB4(Boss *boss, const Task *task)
{
    if (boss != 0 && boss->flags & ACTOR_DEAD) {
        return 0;
    }
    return ACTION_DONE;
}

/* Goes round between three points. This routine is absent from the six-entry table.
 * guess: the same arguments as the adjacent handlers. */
int func_8003EBE0(Boss *boss, const Task *task)
{
    int index;
    Vec3 offset;
    float distance;
    const float *point;

    if (boss != 0 && boss->flags & ACTOR_DEAD) {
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

int func_8003ECBC(Boss *boss, const Task *task)
{
    return 0;
}

/* guess: puts the legs of the walker back to their first pose */
void func_8003ECCC(Boss *boss)
{
    Pose pose;
    int i;

    boss->unk750 = 0;
    boss->unk754 = 0;
    boss->unk590 = 0;
    boss->unk59C = 0;
    boss->unk758 = 0.0f;
    boss->unk75C = 0.0f;
    boss->unk594 = 0.0f;
    boss->unk5A0 = 0.0f;
    func_800105F8(boss->parts[2], &pose);
    pose.angles[1] = 0.0f;
    func_80010B54(boss->parts[2], &pose);
    func_800105F8(boss->parts[7], &pose);
    pose.angles[1] = 0.0f;
    func_80010B54(boss->parts[7], &pose);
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
            func_80011378(boss->nodes[i], boss->parts[i]);
        }
    }
}

/* The two arms of the walker 'glad'. guess: all names here. */

#define TURN_STEP 3.0f

/* The arm reaches out from step 10 to 16 and comes back until step 22. */
#define STEP_OUT 10
#define STEP_BACK 16
#define STEP_END 23
#define REACH_START 6.25f
#define REACH_STEP 3.1f
#define ARM_HEIGHT -3.2f

/* Turns the angle to the wanted one, 3 degrees at a time. */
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

#define SHOOT(offset) \
    func_800324B0(aim, offset, 0, 0.01f, 0.0f, length, BY_DIFFICULTY(0.5, 1.25, 2.0), 0x403, (Actor *)boss)

/* Move one arm a step. It starts at parts[arm] and hits what is in front of it. */
void func_8003EDD0(Boss *boss, int *step, int *part, float *speed, int arm, float angle)
{
    Mat4 aim;
    Mat4 place;
    Mat4 turned;
    Pose pose;
    float sine;
    float cosine;
    float length;
    float turn;
    float reach;
    float limit;
    float height;

    func_800105F8(boss->parts[arm], &pose);
    if (boss->stage == 0) {
        TURN_TO(boss->unk758, angle)
        turn = boss->unk758;
    } else {
        TURN_TO(boss->unk75C, angle)
        turn = boss->unk75C;
    }
    pose.angles[1] = turn;
    func_80010B54(boss->parts[arm], &pose);
    arm++;
    switch (*step) {
    case 0:
        *part = arm;
        *speed = 0.2f;
        PART_Y(*part) = -1.5f;
        PART_Y(*part + 1) = -1.5f;
        PART_Y(*part + 2) = -1.5f;
        PART_Y(*part + 3) = -1.5f;
        break;
    case 8:
        *part = arm;
        *speed = -0.8f;
        break;
    case 10:
        if (boss->state == 5) {
            if (boss->stage == 0) {
                func_8000743C(26, 6, 0.25f, 32000, boss->matrix[3], 0);
            } else {
                func_8000743C(26, 6, 0.3f, 32000, boss->matrix[3], 0);
            }
        }
        *part = arm + 1;
        *speed = -3.1f;
        break;
    case 12:
        *part = arm + 2;
        *speed = -3.1f;
        break;
    case 14:
        *part = arm + 3;
        *speed = -3.1f;
        break;
    case 16:
        *part = arm + 3;
        *speed = 3.1f;
        break;
    case 18:
        *part = arm + 2;
        *speed = 3.1f;
        break;
    case 20:
        *part = arm + 1;
        *speed = 3.1f;
        break;
    case 22:                    /* the last step, only the table of PAL shows it */
        break;
    }
    if (boss->state == 5) {
        (*step)++;
    }
    if (*step < 12) {
        if (boss->stage == 0) {
            func_800072C0(122, 5, *step / 5.0f * 0.25, 32000, 1);
        } else {
            func_800072C0(122, 5, *step / 3 * 0.25, 32000, 1);
        }
    }
    if (*step >= STEP_END) {
        *step = 0;
        D_800DF714++;
        if (D_800DF714 >= LOAD_ARM_SEQUENCE_LENGTH) {
            D_800DF714 = 0;
        }
        boss->stage = LOAD_ARM_WORD(D_800DF714)->arm;
    } else {
        switch (*part) {
        case 2:
        case 7:
            PART_Y(*part) += *speed;
            break;
        case 3:
        case 8:
            PART_Y(*part) += *speed;
            PART_Y(*part + 1) += *speed;
            PART_Y(*part + 2) += *speed;
            PART_Y(*part + 3) += *speed;
            break;
        case 4:
        case 9:
            PART_Y(*part) += *speed;
            PART_Y(*part + 1) += *speed;
            PART_Y(*part + 2) += *speed;
            break;
        case 5:
        case 10:
            PART_Y(*part) += *speed;
            PART_Y(*part + 1) += *speed;
            break;
        case 6:
        case 11:
            PART_Y(*part) += *speed;
            break;
        }
    }
    if (*step < STEP_BACK) {
        length = (*step - STEP_OUT) * REACH_STEP + REACH_START;
    } else {
        length = (STEP_BACK - STEP_OUT) * REACH_STEP + REACH_START - (*step - STEP_BACK) * REACH_STEP;
    }
    sinCosDegrees(90.0f - angle, &sine, &cosine);
    if (angle > 0.0f && *step >= STEP_OUT && *step < STEP_BACK) {
        reach = length * cosine;
        limit = ARM_HEIGHT * sine + 12.0f;
        if (reach > limit) {
            *step = 2 * STEP_BACK - *step;
            *speed = -*speed;
            length = (STEP_BACK - STEP_OUT) * REACH_STEP + REACH_START - (*step - STEP_BACK) * REACH_STEP;
        }
    }
    height = length * sine;
    if (height > 0.0f) {
        func_80010F10(turned);
        if (angle > 0.0f) {
            turned[3][1] = sine * ARM_HEIGHT;
            turned[3][2] = cosine * ARM_HEIGHT;
        } else {
            turned[3][1] = sine * ARM_HEIGHT;
            turned[3][2] = -(cosine * ARM_HEIGHT);
        }
        func_80010F10(place);
        place[3][1] += 4.0f;
        place[3][2] += 2.5;
        if (boss->stage == 0) {
            place[3][0] -= 3.5;
        } else {
            place[3][0] += 3.5;
        }
        mat4PostMultiply(place, turned);
        mat4PostMultiply(place, boss->parts[1]);
        mat4Copy(aim, boss->matrix);
        mat4PreMultiply(aim, place);
        func_800105F8(aim, &pose);
        pose.angles[1] = -angle;
        func_80010B54(aim, &pose);
        length -= 2.0f;
        if (boss->stage == 0) {
            SHOOT(D_800DE65C[0][0]);
            SHOOT(D_800DE65C[0][1]);
            SHOOT(D_800DE65C[0][2]);
            SHOOT(D_800DE65C[0][3]);
        } else {
            SHOOT(D_800DE65C[1][0]);
            SHOOT(D_800DE65C[1][1]);
            SHOOT(D_800DE65C[1][2]);
            SHOOT(D_800DE65C[1][3]);
        }
    }
}

#define MAX_RISE 2.5f

extern int D_800D1180;          /* guess: rays also hit the back of a triangle */

/* Turns the turret to the target, or straight ahead while the target is not in front of it. */
void func_8003FB4C(Boss *boss)
{
    AimPositions aim;
    TurretVectors turret;
    Vec3 up;
    Vec3 side;
    /* guess: the same turn calculations and pointers as in func_80056684. */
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
    mat4GetRow3(boss->turret, 3, aim.start);
    func_800049E0(&boss->aim, boss->turret);
    if (boss != 0 && boss->flags & ACTOR_DEAD) {
        vec3Set(boss->aim.direction, 0.0f, 1.0f, 0.0f);
        vec3Set(boss->aim.flatDirection, 0.0f, 1.0f, 0.0f);
        boss->aim.flatFacing = boss->aim.facing = 1;
    }
    heading = boss->heading;
    vec3Set(side, heading[1], -heading[0], 0.0f);
    vec3Cross(up, side, heading);
    vec3Normalize(up);
    vec3Normalize(side);
    vec3Scale(up, boss->turnSpeed * D_80190068, up);
    vec3Scale(side, boss->turnSpeed * D_80190068, side);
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
    mat4Copy(boss->parts[7], gun);
}

/* The nearest waypoint from which nothing is in the way to a point, or else simply the nearest. */
int func_8003FEDC(const Waypoint *points, const Vec3 to, Area *area, const Nearest *nearest)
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
        D_800D1180 = 1;
        vec3Copy(end, to);
        distance = func_80065DF0(end, from, area, &actor, &hitArea, 0.0f, 0);
        D_800D1180 = 0;
        if (distance < 0.0f) {
            index = nearest->indices[i];
            return index;
        }
    }
    index = nearest->indices[0];
    return index;
}

/* Next waypoint on the way to the target. Without a target the boss stays at the nearest one. */
int func_80040018(Boss *boss, const Waypoint *points, int count, int *flag)
{
    int start;
    int goal;
    /* guess: local names and order. The target area is read again after the copy. */
    int next;
    Target *target;
    Vec3 middle;
    const float *origin;
    Area *targetArea;
    const float *position;

    origin = boss->matrix[3];
    start = func_80005BA4(points, count, origin, boss->area, &D_8018F278);
    target = boss->aim.target;
    if (target == 0) {
        return start;
    }
    targetArea = TARGET_AREA(target);
    position = target->matrix[3];
    func_80005BA4(points, count, position, targetArea, &D_8018F278);
    vec3Copy(middle, position);
    middle[2] += target->bottom + (target->top - target->bottom) / 2;
    goal = func_8003FEDC(points, middle, TARGET_AREA(target), &D_8018F278);
    next = func_80005724(points, D_8018EB70, flag, count, start, goal);
    return next;
}

/* guess: this macro. The order of the saved registers in PAL needs a one-pass block for each pointer. */
#define RETURN_IF_NULL(pointer) do { if ((pointer) == 0) { return; } } while (0)

/* Builds the waypoints from the level data. Element 0 of places is not used. */
void func_8004011C(Waypoint *points, const WaypointPlace *places, int count)
{
    int i, j;
    int link;
    Vec3 offset;
    float distance;

    RETURN_IF_NULL(points);
    RETURN_IF_NULL(places);
    for (i = 1; i < count; i++) {
        vec3Copy(points[i - 1].position, places[i].position);
        func_8003E850(points[i - 1].position, &D_800DF6E4, 8.5f);
    }
    for (i = 1; i < count; i++) {
        for (j = 0; j < LINK_COUNT; j++) {
            link = places[i].links[j];
            if (link != NO_LINK) {
                points[i - 1].flags[j] = 0;
                if (link < 0) {
                    link = -link;
                    MARK_NEGATIVE(points[i - 1].flags[j]);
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
int func_800402CC(Boss *boss, int *flag)
{
    int start;
    int goal;
    /* guess: local names and order. The target area is read again after the copy. */
    int next;
    Target *target;

    start = boss->waypoint;
    if (D_800DF6FC < 0) {
        target = boss->aim.target;
        goal = func_80005BA4(boss->waypoints, boss->waypointCount, target->matrix[3], TARGET_AREA(target),
                             &D_8018F278);
        next = func_80005724(boss->waypoints, D_8018EB70, flag, boss->waypointCount, start, goal);
    } else {
        next = func_80005724(boss->waypoints, D_8018EB70, flag, boss->waypointCount, start, D_800DF6FC);
    }
    return next;
}

/* Puts the camera beside the player, above the ground. */
void func_8004037C(void)
{
    Actor *player;
    Vec3 eye;
    Vec3 ground;

    player = func_800265F0('Humn', 0);
    D_8018F2B8 = player->matrix;
    vec3Set(D_8018F2C0, 0.0f, 0.0f, 3.0f);
    vec3Set(eye, 1.0f, 3.0f, 1.0f);
    mat4TransformPoint(eye, eye, player->matrix);
    vec3Copy(ground, eye);
    func_8003E850(ground, &D_800DF6E4, 8.5f);
    if (eye[2] < ground[2]) {
        eye[2] = ground[2] + 1.0f;
    }
    D_8018F2D0[0] = eye[0];
    D_8018F2D0[1] = eye[1];
    D_8018F2D0[2] = eye[2];
    D_8018F2DC = 0;
    func_80009998(9);
}

extern unsigned char D_800DE124;

/* The names are in order in the local array at 0x800DF718. */
enum BossState {
    BOSS_ACTIVE, BOSS_ASLEEP, BOSS_CRASHING, BOSS_DYING, BOSS_DEAD, BOSS_FIRING,
    BOSS_HIT, BOSS_TURNING, BOSS_STANDING, BOSS_LIFTOFF, BOSS_STARTUP,
    BOSS_ABOUT_TO_DIE, BOSS_HOVER, BOSS_LANDING, BOSS_THINKING, BOSS_VISIBLE,
    BOSS_RUNAWAY
};

#define DISABLE_HITS(a) \
    if ((a) && (a)->radius > 0.0f) { \
        (a)->radius = -(a)->radius; \
    }

#define START_TASK(n) do { Task *task = &tasks->tasks[n]; task->flags |= TASK_ACTIVE; } while (0)
#define STOP_TASK(n) do { Task *task = &tasks->tasks[n]; task->flags &= 0x7FFF; } while (0)
#define PLAY(id, list) func_80018D24(id, 1, &boss->action, &boss->motion, list)

#define ALLOW_TARGET(b) if ((b) != 0) { (b)->flags &= ~TARGET_IGNORED; }
#define IGNORE_TARGET(b) if ((b) != 0) { (b)->flags |= TARGET_IGNORED; }
#define SEND_DEATH(b) \
    if ((b)->home->unk9C != 0) { \
        message[0] = 'Mort'; \
        func_80026744((b)->home->unk9C, message); \
    }
#define START_SPARKS(b) func_800663D8((b)->sparks, (b)->sparkPlaces, 4, 4, (b)->timer, 30.0f)
#define EXPLOSION_SOUND() func_800072C0(0x48, 6, PITCH(0.5, 1.5, 0.25), 32000, 0)
#define DISABLE_PARTS(b) \
    for (i = 0; i < PART_COUNT; i++) { \
        DISABLE_HITS((Actor *)(b)->partActors[i]); \
    }

#define SET_WAYPOINT(boss, tasks, next, link) { \
    vec3Copy(tasks->goal, boss->waypoints[next].position); \
    D_8018EB48 = 1; \
    boss->waypoint = boss->nextWaypoint; \
    boss->nextWaypoint = next; \
    boss->linkFlag = link; \
    func_80004B40((PointRay *)tasks->goal, POSITION(boss)); \
}

#define FIND_TURN(boss, tasks, heading, turn) { \
    vec3Copy(D_8018EB28, tasks->toGoal); \
    D_8018EB28[2] = 0.0f; \
    vec3Normalize(D_8018EB28); \
    heading = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]); \
    func_800105F8(boss->matrix, &boss->pose); \
    /* PAL calculates this difference twice. */ \
    turn = heading - boss->pose.angles[0]; \
    turn = heading - boss->pose.angles[0]; \
    WRAP_ANGLE(turn); \
}

#define PLAN_JUMP(boss, tasks) { \
    boss->jumpSpeed = tasks->unkEC / D_8018EB4C; \
    if (POSITION(boss)[2] > tasks->goal[2]) { \
        D_8018EB44 = POSITION(boss)[2]; \
    } else { \
        D_8018EB44 = tasks->goal[2]; \
    } \
}

#define START_JUMP(boss, tasks) { \
    D_8018EB40 = 0.0f; \
    D_8018EB3C = POSITION(boss)[2]; \
    vec3Copy(D_8018EB50, tasks->goal); \
    SUBTRACT3(D_8018EB60, tasks->goal, POSITION(boss)); \
    D_8018EB60[2] = 0.0f; \
    vec3Normalize(D_8018EB60); \
    func_8003DF54(D_8018EB4C, POSITION(boss)[2], tasks->goal[2], D_8018EB44); \
}

#define ATST_DEATH_VIEW(boss, point, cameraX, cameraY) { \
    vec3Set(D_8018F2E0, 0.0f, 0.0f, -1000.0f); \
    D_8018F2B8 = boss->turret; \
    vec3Set(D_8018F2C0, 0.0f, 0.0f, 0.0f); \
    cameraY = RANDOM_SIGNED() * 10.0f; \
    cameraY += cameraY > 0.0f ? 10 : -10; \
    cameraX = RANDOM_RANGE(10.0f, 20.0f); \
    vec3Set(point, cameraX, cameraY, RANDOM_RANGE(0.0f, 10.0f) + 10.0f); \
    mat4TransformPoint(point, point, boss->matrix); \
    vec3Copy(D_8018F2D0, point); \
    D_8018F2DC = boss; \
    D_800DF6E8 = 9.0f; \
    func_80009998(9); \
}

/*
 * Enter a new state. Some transitions immediately select another one.
 * func_80004B40 uses the end of TaskList as a PointRay. In particular
 * unkEC holds the horizontal distance to the goal, used for flight time.
 * guess: local names, groups of task and camera operations, and message types.
 * guess: the four unnamed regions have no identified use. Other layouts
 * with the same offsets also match. See the stack evidence in docs/facts.md.
 */
void func_80040478(Boss *boss, int state)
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
    float height;               /* uninitialized when boba enters BOSS_ABOUT_TO_DIE */
    Actor *target;
    unsigned char unused2C8[4];   /* guess: storage between target (0x2CC) and other (0x2C4) */
    Boss *other;
    int command[2];             /* guess: two-word message as in func_8004A1B0 */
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
    func_800B9A64(boss->name);
    boss->state = state;
    tasks = &boss->tasks;

    switch (boss->name) {
    case NAME_ATST:
        switch (state) {
        case BOSS_ACTIVE:
            DISABLE_HITS(boss);
            START_TASK(0);
            boss->timer = 20;
            PLAY(0, D_800DE5CC);
            break;
        case BOSS_ASLEEP:
            STOP_TASK(0);
            PLAY(2, D_800DE5CC);
            boss->timer = 180;
            vec3Set(&boss->unk9C, 0.0f, 0.0f, 0.0f);
            break;
        case BOSS_CRASHING:
            STOP_TASK(0);
            break;
        case BOSS_DYING:
            STOP_TASK(0);
            IGNORE_TARGET(boss);
            DISABLE_HITS(boss);
            DISABLE_PARTS(boss);
            HIDE_NODE(boss->unkB4);
            boss->aim.target = 0;
            boss->timer = 0;
            boss->unk590 = 50;
            for (i = 0; i < 1; i++) {
                COPY3(point, boss->turret[3]);
                point[0] = RANDOM_RANGE(-5.0f, 5.0f);
                point[1] = RANDOM_RANGE(-5.0f, 5.0f);
                point[2] = RANDOM_RANGE(0.0f, 15.0f);
                func_80064A0C(point, 0, 0, RANDOM() * 10.0f + 10.0);
                EXPLOSION_SOUND();
            }
            START_SPARKS(boss);
            EXPLOSION_SOUND();
            func_800072C0(0x75, 6, 0.25f, 32000, 0);
            PLAY(1, D_800DE5CC);

            /* PAL writes hitRadius on part zero all three times. */
            boss->partActors[0]->actor.radius = 3.0f;
            boss->partActors[0]->actor.bottom = 0.0f;
            boss->partActors[0]->actor.top = 6.0f;
            boss->partActors[0]->actor.hitRadius = 4.0f;
            vec3Set(boss->partActors[0]->offset, 7.0f, -2.0f, 0.0f);
            boss->partActors[1]->actor.radius = 8.0f;
            boss->partActors[1]->actor.bottom = 0.0f;
            boss->partActors[1]->actor.top = 8.0f;
            boss->partActors[0]->actor.hitRadius = 4.0f;
            vec3Set(boss->partActors[1]->offset, 20.0f, -2.0f, 0.0f);
            boss->partActors[2]->actor.radius = 6.0f;
            boss->partActors[2]->actor.bottom = 0.0f;
            boss->partActors[2]->actor.top = 6.0f;
            boss->partActors[0]->actor.hitRadius = 4.0f;
            vec3Set(boss->partActors[2]->offset, 15.0f, -2.0f, 0.0f);
            if (func_80026684(KIND_BOSS) == 1) {
                if (POSITION(boss)[1] > -330.0f) {
                    POSITION(boss)[1] = -330.0f;
                    boss->pose.position[1] = -330.0f;
                    boss->turret[3][1] = -330.0f;
                }
            }
            break;
        case BOSS_DEAD:
            player = func_800265F0(KIND_PLAYER, 0);
            if (func_80026684(KIND_BOSS) == 1) {
                func_8007CA98((Human *)player, 9, 1.5f, 0.1f);
            } else {
                func_8007CA98((Human *)player, 10, 2.5f, 0.1f);
            }
            SEND_DEATH(boss);
            boss->timer = 0;
            IGNORE_TARGET(boss);
            DISABLE_HITS(boss);
            break;
        case BOSS_STANDING:
            STOP_TASK(0);
            boss->jumpSpeed = 0.0f;
            break;
        case BOSS_FIRING:
            START_TASK(0);
            break;
        case BOSS_TURNING:
            STOP_TASK(0);
            break;
        case BOSS_THINKING:
            STOP_TASK(0);
            PLAY(2, D_800DE5CC);
            boss->timer = RANDOM_RANGE(120.0f, 180.0f);
            break;
        case BOSS_STARTUP:
            STOP_TASK(0);
            PLAY(2, D_800DE5CC);
            boss->timer = 170;
            boss->timer = 180 - DIFFICULTY * 30;
            vec3Set(&boss->unk9C, 0.0f, 0.0f, 0.0f);
            boss->health = MAX_HEALTH;
            boss->turnSpeed = 3.0f;
            boss->minFacing = 0.258819f;
            boss->minFacing = 0.0f;
            if (func_80026684(KIND_BOSS) == 1) {
                player = func_800265F0(KIND_PLAYER, 0);
                if (player) {
                    COPY3(D_8018F2E0, player->matrix[3]);
                    D_8018F2EC = 180.0f;
                    D_8018F2B8 = boss->matrix;
                    vec3Set(D_8018F2C0, 0.0f, 0.0f, 16.0f);
                    vec3Set(point, 10.0f, 10.0f, 10.0f);
                    mat4TransformPoint(point, point, boss->matrix);
                    COPY3(D_8018F2D0, point);
                    D_8018F2DC = boss;
                    D_800DF6E8 = 10.0f;
                    func_80006C30((const unsigned char *)"Boss");
                    func_80009998(9);
                }
            }
            break;
        case BOSS_ABOUT_TO_DIE:
            STOP_TASK(0);
            func_80040478(boss, BOSS_DYING);
            player = func_800265F0(KIND_PLAYER, 0);
            /* Both branches set the same view in PAL. */
            if (func_80026684(KIND_BOSS) == 1) {
                if (player) {
                    ATST_DEATH_VIEW(boss, point, cameraX, cameraY);
                }
            } else {
                if (player) {
                    ATST_DEATH_VIEW(boss, point, cameraX, cameraY);
                }
            }
            break;
        }
        break;

    case NAME_SLAV:
        switch (state) {
        case BOSS_ACTIVE:
            START_TASK(0);
            START_TASK(1);
            boss->jumpSpeed = 5.0f;
            break;
        case BOSS_DYING:
            IGNORE_TARGET(boss);
            break;
        case BOSS_DEAD:
            IGNORE_TARGET(boss);
            SEND_DEATH(boss);
            break;
        case BOSS_LIFTOFF:
            boss->jumpSpeed = 20.0f;
            boss->jumpSpeed = 15.0f;
            POSITION(boss)[2] += 30.0f;
            vec3Copy(boss->pose.position, boss->home->position);
            vec3Set(boss->pose.angles, 0.0f, 90.0f, 0.0f);
            func_80010B54(boss->matrix, &boss->pose);
            vec3Copy(boss->patrol[0], POSITION(boss));
            vec3Copy(tasks->goal, POSITION(boss));
            tasks->goal[2] += 120.0f;
            tasks->goalDistance = 10.0f;
            STOP_TASK(0);
            STOP_TASK(1);
            boss->timer = 30;
            boss->turnSpeed = 2.0f;
            boss->minZ = 620.0f;
            boss->health = MAX_HEALTH;
            func_80010B54(boss->matrix, &boss->pose);
            boss->shots.time = 5.0f;
            break;
        case BOSS_ABOUT_TO_DIE:
            STOP_TASK(0);
            STOP_TASK(1);
            IGNORE_TARGET(boss);
            boss->jumpSpeed = 10.0f;
            vec3Copy(tasks->goal, boss->patrol[0]);
            boss->aim.target = 0;
            D_8018F318 = RANDOM_RANGE(-50.0f, 50.0f);
            D_8018F320 = -D_8018F318 / 5.0f;
            D_8018F31C = RANDOM_RANGE(-50.0f, 50.0f);
            D_8018F324 = -D_8018F31C / 5.0f;
            SEND_DEATH(boss);
            START_SPARKS(boss);
            EXPLOSION_SOUND();
            player = func_800265F0(KIND_PLAYER, 0);
            if (player) {
                vec3Copy(D_8018F2E0, D_800DF434);
                D_8018F2EC = 90.0f;
                D_8018F2B8 = boss->matrix;
                vec3Copy(D_8018F2D0, D_800DF434);
                D_8018F2D0[0] += 6.0f;
                D_8018F2D0[2] += 10.0f;
                D_8018F2DC = boss;
                D_800DF6E8 = 10.0f;
                func_80009998(9);
            }
            boss->timer = 0;
            break;
        case BOSS_VISIBLE:
            vec3Copy(boss->pose.position, boss->home->position);
            vec3Set(boss->pose.angles, 0.0f, 90.0f, 0.0f);
            func_80010B54(boss->matrix, &boss->pose);
            break;
        }
        break;

    case NAME_BOBA:
        switch (state) {
        case BOSS_ACTIVE:
            boss->timer = RANDOM_RANGE(10.0f, 30.0f);
            break;
        case BOSS_DYING:
            IGNORE_TARGET(boss);
            break;
        case BOSS_DEAD:
            IGNORE_TARGET(boss);
            command[0] = 'wake';
            func_80026744((Actor *)D_8018F2F4, command);
            DISABLE_HITS(boss);
            vec3Set(POSITION(boss), -5000.0f, -5000.0f, -5000.0f);
            vec3Set(boss->pose.position, -5000.0f, -5000.0f, -5000.0f);
            player = func_800265F0(KIND_PLAYER, 0);
            if (player) {
                vec3Copy(D_8018F2E0, D_800DF434);
                D_8018F2EC = 90.0f;
                D_8018F2B8 = D_8018F2F4->matrix;
                vec3Set(D_8018F2C0, 0.0f, 0.0f, 16.0f);
                vec3Copy(D_8018F2D0, D_800DF434);
                D_8018F2D0[0] += 6.0f;
                D_8018F2D0[2] += 10.0f;
                D_8018F2DC = D_8018F2F4;
                D_800DF6E8 = 10.0f;
                func_80009998(9);
            }
            break;
        case BOSS_FIRING:
            if (boss->aim.distance >= 50.0f && RANDOM() > 0.2) {
                boss->shots.gun = 2;
            } else if (boss->aim.distance >= 20.0f) {
                boss->shots.gun = 0;
            } else {
                boss->shots.gun = 1;
            }
            if (previous == BOSS_HIT || boss->drop > 0.5f) {
                boss->shots.gun = 0;
            }
            if (D_800DF6E8 > 0.0f) {
                boss->shots.gun = 2;
            }
            switch (boss->shots.gun) {
            case 0:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                if (boss->drop < 2.5) {
                    PLAY(6, D_800DF1B8);
                } else if (boss->action.index != 4) {
                    PLAY(4, D_800DF1B8);
                }
                break;
            case 1:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                PLAY(8, D_800DF1B8);
                break;
            case 2:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                PLAY(7, D_800DF1B8);
                break;
            }
            break;
        case BOSS_HIT:
            if (boss->health > 0.0f) {
                boss->unk6F8 = 2.0f + (DIFFICULTY - 1) * 2.0f;
                if (boss->drop < 2.5) {
                    PLAY(9, D_800DF1B8);
                } else {
                    PLAY(10, D_800DF1B8);
                }
                func_800072C0(0x60, 4, 0.25f, 32000, 0);
            }
            break;
        case BOSS_STANDING:
            boss->jumpSpeed = 0.0f;
            boss->timer = RANDOM_RANGE(30.0f, 60.0f);
            if (D_800DF6E8 > 0.0f) {
                command[0] = 'hide';
                func_80026744((Actor *)D_8018F2F4, command);
                boss->timer = 60;
            }
            break;
        case BOSS_LIFTOFF:
            /* PAL resets the new-goal flag and immediately sets it. */
            D_8018EB48 = 0;
            D_8018EB48 = 1;
            found = 0;
            tasks->unkEC = 0.0f;
            target = boss->aim.target;
            height = POSITION(boss)[2] - POSITION(target)[2];
            if (height < 0.0f) {
                height = -height;
            }
            if (RANDOM() > 0.1) {
                tasks->goal[0] = POSITION(target)[0] + RANDOM_SIGNED() * 10.0f;
                tasks->goal[1] = POSITION(target)[1] + RANDOM_SIGNED() * 10.0f;
                tasks->goal[2] = POSITION(target)[2] + RANDOM_SIGNED() * 10.0f;
                func_80004B40((PointRay *)tasks->goal, POSITION(boss));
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
                func_80004B40((PointRay *)tasks->goal, POSITION(boss));
                if (tasks->unkEC > 30.0f) {
                    found = 1;
                } else {
                    found = 0;
                }
            } else {
                facing = 0.0f;
                tasks->unkEC = 0.0f;
                i = 0;
                while (tasks->unkEC < 30.0f && i++ < 5 && !found) {
                    tasks->goal[0] = RANDOM_RANGE(boss->minX, boss->maxX);
                    tasks->goal[1] = RANDOM_RANGE(boss->minY, boss->maxY);
                    if (POSITION(boss->aim.target)[2] - boss->minZ > 20.0f) {
                        tasks->goal[2] = POSITION(boss->aim.target)[2] + RANDOM_SIGNED() * 20.0f;
                    } else {
                        tasks->goal[2] = boss->minZ;
                    }
                    func_80004B40((PointRay *)tasks->goal, POSITION(boss));
                    vec3Copy(D_8018EB28, tasks->toGoal);
                    D_8018EB28[2] = 0.0f;
                    vec3Normalize(D_8018EB28);
                    facing = vec3Dot(boss->matrix[1], D_8018EB28);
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
                vec3Subtract(point, D_800DF440[i], POSITION(boss->aim.target));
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
                vec3Subtract(point, D_800DF440[j], POSITION(boss));
                distance = vec3Length(point);
                if (distance < 0.0f) {
                    distance = -distance;
                }
                if (distance > 20.0f) {
                    vec3Copy(tasks->goal, D_800DF440[j]);
                    found = 1;
                    D_8018EB48 = 1;
                }
            }
            if (!found) {
                distance = 0.0f;
                while (distance < 40.0f) {
                    j = RANDOM_RANGE(0, BOBA_PLACE_COUNT);
                    vec3Subtract(point, D_800DF440[j], POSITION(boss));
                    point[2] = 0.0f;
                    distance = vec3Length(point);
                }
                vec3Copy(tasks->goal, D_800DF440[j]);
                found = 1;
                D_8018EB48 = 1;
            }
            func_8003E850(tasks->goal, &D_800DF6E4, 8.5f);
            func_80004B40((PointRay *)tasks->goal, POSITION(boss));
            height = tasks->goal[2] - POSITION(boss)[2];
            if (height < 0.0f) {
                height = -height;
            }
            tasks->goalDistance = 2.0f;
            boss->timer = RANDOM_RANGE(60.0f, 120.0f);
            D_8018EB4C = tasks->unkEC / 10.0f;
            if (D_8018EB4C < 2.0f) {
                D_8018EB4C = 2.0f;
            }
            if (D_8018EB4C > 6.0f) {
                D_8018EB4C = 6.0f;
            }
            PLAN_JUMP(boss, tasks);
            D_8018EB44 += RANDOM_BETWEEN(10.0f, 30.0f);
            START_JUMP(boss, tasks);
            if (D_8018EB44 - D_8018EB3C > 20.0f && boss->action.index != 4) {
                PLAY(1, D_800DF1B8);
            } else {
                PLAY(4, D_800DF1B8);
            }
            break;
        case BOSS_HOVER:
            boss->jumpSpeed = 0.0f;
            boss->timer = RANDOM_RANGE(45.0f, 90.0f);
            PLAY(4, D_800DF1B8);
            break;
        case BOSS_LANDING:
            boss->timer = 120;
            if (boss->action.index != 4) {
                PLAY(3, D_800DF1B8);
            }
            break;
        case BOSS_STARTUP:
            command[0] = 'view';
            for (i = 0; i < D_80113FB8.count; i++) {
                other = (Boss *)func_800266CC(KIND_BOSS, i);
                if (other->name == NAME_SLAV) {
                    D_8018F2F4 = other;
                    func_80026744((Actor *)other, command);
                    break;
                }
            }
            func_800113E8(boss->node, boss->matrix);
            vec3Copy(boss->patrol[0], POSITION(boss));
            PLAY(0, D_800DF1B8);
            boss->timer = 120;
            D_8018F2F0 = boss;
            vec3Copy(tasks->goal, D_800DF428);
            vec3Subtract(point, POSITION(boss), tasks->goal);
            point[2] = 0.0f;
            vec3Normalize(point);
            vec3Copy(boss->matrix[1], point);
            func_800105F8(boss->matrix, &boss->pose);
            func_8003E850(tasks->goal, &D_800DF6E4, 8.5f);
            func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
            D_8018EB4C = 4.0f;
            PLAN_JUMP(boss, tasks);
            D_8018EB44 += RANDOM_BETWEEN(20.0f, 30.0f) + tasks->unkEC / 10.0f;
            START_JUMP(boss, tasks);
            D_8018EB48 = 1;
            D_800DE124 = 2;
            player = func_800265F0(KIND_PLAYER, 0);
            if (player) {
                D_8018F2B8 = boss->matrix;
                vec3Set(D_8018F2C0, 0.0f, 0.0f, 5.0f);
                D_8018F2DC = boss;
                D_800DF6E8 = 16.0f;
                vec3Copy(D_8018F2E0, D_800DF434);
                D_8018F2EC = 45.0f;
                vec3Copy(D_8018F2D0, D_800DF434);
                D_8018F2D0[0] += 6.0f;
                D_8018F2D0[2] += 10.0f;
                func_80006C30((const unsigned char *)"Boss");
                func_80009998(9);
            }
            boss->health = MAX_HEALTH;
            break;
        case BOSS_ABOUT_TO_DIE:
            SEND_DEATH(boss);
            vec3Copy(tasks->goal, boss->patrol[0]);
            tasks->goal[0] = boss->minX + (boss->maxX - boss->minX) / 2.0f;
            tasks->goal[1] = boss->minY + (boss->maxY - boss->minY) / 2.0f;
            tasks->goal[2] = boss->minZ - 20.0f;
            tasks->goalDistance = 6.0f;
            D_8018EB48 = 1;
            func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
            D_8018EB4C = tasks->unkEC / 10.0f;
            if (D_8018EB4C < 2.0f) {
                D_8018EB4C = 2.0f;
            }
            if (D_8018EB4C > 4.0f) {
                D_8018EB4C = 4.0f;
            }
            PLAN_JUMP(boss, tasks);
            D_8018EB44 += RANDOM_BETWEEN(20.0f, 30.0f);
            /* PAL reads the same height slot set only in LIFTOFF. */
            if (height > 30.0f) {
                D_8018EB44 += tasks->unkEC / 10.0f > 20.0f ? tasks->unkEC / 10.0f : 20.0f;
            }
            D_8018EB40 = 0.0f;
            D_8018EB3C = POSITION(boss)[2];
            D_8018EB48 = 1;
            vec3Copy(D_8018EB50, tasks->goal);
            SUBTRACT3(D_8018EB60, tasks->goal, POSITION(boss));
            D_8018EB60[2] = 0.0f;
            vec3Normalize(D_8018EB60);
            func_8003DF54(D_8018EB4C, POSITION(boss)[2], tasks->goal[2], D_8018EB44);
            func_80040478(boss, BOSS_DYING);
            player = func_800265F0(KIND_PLAYER, 0);
            if (player) {
                D_8018F2B8 = boss->matrix;
                vec3Set(D_8018F2C0, 0.0f, 0.0f, 5.0f);
                vec3Copy(D_8018F2D0, D_800DF434);
                D_8018F2D0[0] += 6.0f;
                D_8018F2D0[2] += 10.0f;
                D_8018F2DC = boss;
                D_800DF6E8 = D_8018EB4C - 0.1;
                vec3Copy(D_8018F2E0, D_800DF434);
                D_8018F2EC = 90.0f;
                func_80009998(9);
            }
            break;
        }
        break;

    case NAME_IG88:
        switch (state) {
        case BOSS_ACTIVE:
            if (tasks->reach > tasks->goalDistance && (boss->linkFlag & LINK_NEGATIVE)) {
                func_80040478(boss, BOSS_LIFTOFF);
                break;
            }
            if (D_800DF6FC >= 0) {
                func_80040478(boss, BOSS_RUNAWAY);
                break;
            }
            if (boss->aim.distance < 10.0f) {
                func_80040478(boss, BOSS_FIRING);
                break;
            }
            boss->timer = RANDOM_RANGE(30.0f, 60.0f);
            PLAY(0, D_800DF4E8);
            boss->jumpSpeed = 12.0f;
            STOP_TASK(0);
            if (tasks->reach > tasks->goalDistance) {
                break;
            }
            next = func_80040018(boss, boss->waypoints, boss->waypointCount, &link);
            if (boss->nextWaypoint != next) {
                SET_WAYPOINT(boss, tasks, next, link);
                FIND_TURN(boss, tasks, heading, turn);
                if (ABS(turn) >= 12.0f) {
                    func_80040478(boss, BOSS_TURNING);
                } else if (boss->linkFlag & LINK_NEGATIVE) {
                    func_80040478(boss, BOSS_LIFTOFF);
                }
            }
            func_80004B40((PointRay *)tasks->goal, POSITION(boss));
            break;
        case BOSS_DYING:
            IGNORE_TARGET(boss);
            PLAY(10, D_800DF4E8);
            boss->timer = 120;
            boss->jumpSpeed = 0.0f;
            DISABLE_HITS(boss);
            player = func_800265F0(KIND_PLAYER, 0);
            if (player) {
                vec3Copy(point, POSITION(player));
                point[2] += 6.0f;
                func_8003E850(point, &D_800DF6E4, 0.0f);
                COPY3(D_8018F2E0, point);
                D_8018F2EC = player->direction[0];
                D_8018F2B8 = boss->matrix;
                vec3Set(D_8018F2C0, 0.0f, 0.0f, 4.0f);
                vec3Set(point, 1.0f, 6.0f, 1.0f);
                mat4TransformPoint(point, point, boss->matrix);
                vec3Copy(ground, point);
                func_8003E850(ground, &D_800DF6E4, 6.0f);
                if (ground[2] > point[2]) {
                    point[2] = ground[2];
                }
                COPY3(D_8018F2D0, point);
                D_8018F2DC = boss;
                D_800DF6E8 = 8.0f;
                func_80009998(9);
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
                boss->shots.gun = 0;
            } else {
                boss->shots.gun = 1;
            }
            switch (boss->shots.gun) {
            case 0:
                boss->timer = RANDOM_RANGE(30.0f, 60.0f);
                PLAY(2, D_800DF4E8);
                break;
            case 1:
                boss->timer = RANDOM_RANGE(30.0f, 60.0f);
                PLAY(3, D_800DF4E8);
                break;
            }
            break;
        case BOSS_HIT:
            if (boss->health > 0.0f) {
                boss->unk6F8 = 2.0f + (DIFFICULTY - 1) * 1.0f;
                PLAY(9, D_800DF4E8);
            }
            break;
        case BOSS_TURNING:
            STOP_TASK(0);
            PLAY(8, D_800DF4E8);
            boss->timer = 540;
            break;
        case BOSS_STANDING:
            boss->timer = RANDOM_RANGE(10.0f, 40.0f);
            if (D_800DF6FC < 0) {
                START_TASK(0);
                boss->jumpSpeed = 0.0f;
                PLAY(1, D_800DF4E8);
                next = func_80040018(boss, boss->waypoints, boss->waypointCount, &link);
                if (boss->nextWaypoint != next) {
                    SET_WAYPOINT(boss, tasks, next, link);
                }
                func_80004B40((PointRay *)tasks->goal, POSITION(boss));
                break;
            }
            next = func_80005BA4(boss->waypoints, boss->waypointCount, POSITION(boss), boss->area, &D_8018F278);
            next = func_80005724(boss->waypoints, D_8018EB70, &link, boss->waypointCount, next, D_800DF6FC);
            if (boss->nextWaypoint != next) {
                SET_WAYPOINT(boss, tasks, next, link);
                FIND_TURN(boss, tasks, heading, turn);
                if (ABS(turn) > 12.0f) {
                    func_80040478(boss, BOSS_TURNING);
                } else if (boss->linkFlag & LINK_NEGATIVE) {
                    func_80040478(boss, BOSS_LIFTOFF);
                } else {
                    func_80040478(boss, BOSS_RUNAWAY);
                }
            } else {
                boss->waypoint = boss->nextWaypoint;
                boss->nextWaypoint = next;
                boss->linkFlag = link;
                D_800DF6FC = -1;
                func_80040478(boss, BOSS_ACTIVE);
            }
            break;
        case BOSS_LIFTOFF:
            next = func_80005BA4(boss->waypoints, boss->waypointCount, POSITION(boss), boss->area, &D_8018F278);
            if (boss->nextWaypoint == next) {
                func_80040478(boss, BOSS_FIRING);
                break;
            }
            FIND_TURN(boss, tasks, heading, turn);
            if (ABS(turn) >= 12.0f) {
                func_80040478(boss, BOSS_TURNING);
                break;
            }
            STOP_TASK(0);
            D_8018EB48 = 1;
            func_80004B40((PointRay *)tasks->goal, POSITION(boss));
            D_8018EB4C = tasks->unkEC / 10.0f;
            if (D_8018EB4C < 0.5) {
                D_8018EB4C = 0.5f;
            }
            if (D_8018EB4C > 4.0f) {
                D_8018EB4C = 4.0f;
            }
            PLAN_JUMP(boss, tasks);
            D_8018EB44 += 4.0f;
            START_JUMP(boss, tasks);
            PLAY(4, D_800DF4E8);
            boss->timer = 10;
            break;
        case BOSS_LANDING:
            boss->timer = 120;
            PLAY(7, D_800DF4E8);
            break;
        case BOSS_STARTUP:
            STOP_TASK(0);
            boss->minZ = -7.9f;
            vec3Set(boss->pose.position, -62.65f, 13.77f, 17.58f);
            vec3Copy(POSITION(boss), boss->pose.position);
            boss->nextWaypoint = func_80005BA4(boss->waypoints, boss->waypointCount, POSITION(boss), boss->area, &D_8018F278);
            vec3Copy(POSITION(boss), boss->waypoints[boss->nextWaypoint].position);
            func_800105F8(boss->matrix, &boss->pose);
            func_80011378(boss->node, boss->matrix);
            next = func_80040018(boss, boss->waypoints, boss->waypointCount, &boss->linkFlag);
            vec3Copy(tasks->goal, boss->waypoints[next].position);
            D_8018EB48 = 1;
            boss->waypoint = boss->nextWaypoint;
            boss->nextWaypoint = next;
            func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
            boss->shots.pause = 0.0f;
            boss->tasks.goalDistance = 1.0f;
            boss->health = MAX_HEALTH;
            D_800DF6FC = -1;
            PLAY(1, D_800DF4E8);
            break;
        case BOSS_ABOUT_TO_DIE:
            func_80040478(boss, BOSS_DYING);
            break;
        case BOSS_RUNAWAY:
            if (tasks->reach > tasks->goalDistance && (boss->linkFlag & LINK_NEGATIVE)) {
                func_80040478(boss, BOSS_LIFTOFF);
                break;
            }
            boss->timer = RANDOM_RANGE(180.0f, 360.0f);
            PLAY(0, D_800DF4E8);
            boss->jumpSpeed = 24.0f;
            STOP_TASK(0);
            if (D_800DF6FC < 0) {
                distance = 0.0f;
                while (distance < 40.0f) {
                    D_800DF6FC = RANDOM_RANGE(0, boss->waypointCount - 1);
                    vec3Subtract(point, boss->waypoints[D_800DF6FC].position, POSITION(boss));
                    distance = vec3Length(point);
                }
            }
            if (tasks->reach > tasks->goalDistance) {
                break;
            }
            next = func_80005BA4(boss->waypoints, boss->waypointCount, POSITION(boss), boss->area, &D_8018F278);
            next = func_80005724(boss->waypoints, D_8018EB70, &link, boss->waypointCount, next, D_800DF6FC);
            if (boss->nextWaypoint != next) {
                SET_WAYPOINT(boss, tasks, next, link);
                FIND_TURN(boss, tasks, heading, turn);
                if (ABS(turn) > 12.0f) {
                    func_80040478(boss, BOSS_TURNING);
                } else if (boss->linkFlag & LINK_NEGATIVE) {
                    func_80040478(boss, BOSS_LIFTOFF);
                }
            } else {
                boss->waypoint = boss->nextWaypoint;
                boss->nextWaypoint = next;
                func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
                D_800DF6FC = -1;
                func_80040478(boss, BOSS_STANDING);
            }
            func_80004B40((PointRay *)tasks->goal, POSITION(boss));
            break;
        }
        break;

    case NAME_GLAD:
        switch (state) {
        case BOSS_ACTIVE:
            command[0] = 'Glad';
            func_800267BC(KIND_PLAYER, command);
            boss->timer = RANDOM_RANGE(30.0f, 60.0f);
            switch (boss->stage) {
            case 0:
                START_TASK(0);
                vec3Copy(boss->heading, boss->matrix[1]);
                boss->turnSpeed = 1.0f;
                PLAY(1, D_800DE730);
                break;
            case 1:
                STOP_TASK(0);
                if (SEES_PLAYER(boss)) {
                    vec3Copy(tasks->goal, POSITION(boss->aim.target));
                    tasks->goal[2] = POSITION(boss)[2];
                    func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
                }
                boss->turnSpeed = 3.0f;
                break;
            case 2:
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
            case 0:
                boss->timer = 60;
                break;
            case 1:
                boss->timer = 60;
                break;
            case 2:
                boss->timer = 60;
                START_SPARKS(boss);
                break;
            case 3:
                boss->timer = 60;
                EXPLOSION_SOUND();
                DISABLE_HITS(boss);
                break;
            }
            boss->unk598 = 0;
            START_SPARKS(boss);
            break;
        case BOSS_DEAD:
            SEND_DEATH(boss);
            IGNORE_TARGET(boss);
            break;
        case BOSS_STANDING:
        case BOSS_FIRING:
            vec3Copy(boss->heading, boss->matrix[1]);
            if (D_800DE72C > 0.0f) {
                func_80040478(boss, BOSS_ACTIVE);
                break;
            }
            if (boss->stage != 2) {
                STOP_TASK(0);
            }
            D_8018F2F8 = 0.0f;
            D_8018F2FC = 0.0f;
            if (RANDOM() < 0.5) {
                boss->shots.gun = 0;
            } else if (boss->aim.distance >= 30.0f) {
                if (RANDOM() > 0.6) {
                    boss->shots.gun = 2;
                } else {
                    boss->shots.gun = 1;
                }
            } else if (boss->aim.distance >= 20.0f) {
                if (RANDOM() > 0.3) {
                    boss->shots.gun = 0;
                } else {
                    boss->shots.gun = 3;
                }
            } else {
                if (RANDOM() > 0.6) {
                    boss->shots.gun = 1;
                } else {
                    boss->shots.gun = 3;
                }
            }
            if (boss->stage == 2) {
                boss->shots.gun = 0;
            }
            switch (boss->shots.gun) {
            case 0:
                boss->timer = RANDOM_RANGE(60.0f, 120.0f);
                if (boss->stage == 2) {
                    boss->timer = RANDOM_RANGE(120.0f, 300.0f);
                }
                break;
            case 1:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                boss->timer *= 0.5;
                break;
            case 2:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                boss->timer *= 0.5;
                break;
            case 3:
                boss->timer = RANDOM_RANGE(60.0f, 90.0f);
                boss->timer *= 0.5;
                break;
            }
            if (previous != BOSS_FIRING) {
                PLAY(2, D_800DE730);
            }
            boss->jumpSpeed = 0.0f;
            if (boss->stage == 1) {
                vec3Copy(tasks->goal, POSITION(boss->aim.target));
                tasks->goal[2] = POSITION(boss)[2];
                func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
            }
            break;
        case BOSS_TURNING:
            if (boss->stage == 2 && SEES_PLAYER(boss)) {
                func_80040478(boss, BOSS_FIRING);
                break;
            }
            STOP_TASK(0);
            break;
        case BOSS_STARTUP:
            command[0] = 'Glad';
            func_800267BC(KIND_PLAYER, command);
            vec3Copy(tasks->goal, D_800DE850);
            ALLOW_TARGET(boss);
            DISABLE_HITS(boss);
            STOP_TASK(0);
            player = func_800265F0(KIND_PLAYER, 0);
            switch (boss->stage) {
            case 0:
                D_800DE124 = 2;
                if (player) {
                    COPY3(D_8018F2E0, D_800DE850);
                    vec3Subtract(point, POSITION(boss), D_8018F2E0);
                    D_8018F2EC = atan2Degrees(-point[0], point[1]);
                    D_8018F2B8 = boss->matrix;
                    COPY3(D_8018F2D0, D_800DE850);
                    /* PAL uses the place of ground for this offset too. */
                    vec3Set(ground, 10.0f, -20.0f, 6.0f);
                    vec3Add(D_8018F2D0, D_8018F2D0, ground);
                    vec3Set(D_8018F2C0, 0.0f, 0.0f, 0.0f);
                    D_8018F2DC = boss;
                    D_800DF6E8 = 16.0f;
                    func_80006C30((const unsigned char *)"Boss");
                    func_80009998(9);
                }
                boss->pose.position[2] = boss->patrol[0][2];
                func_80010B54(boss->matrix, &boss->pose);
                break;
            case 1:
                STOP_TASK(0);
                boss->timer = 60;
                boss->health = MAX_HEALTH;
                func_800072C0(0x75, 6, 0.1625f, 32700, 0);
                func_800072C0(0x75, 6, 0.0875f, 32700, 0);
                func_800072C0(0x75, 6, 0.0375f, 32700, 0);
                func_800072C0(0x75, 6, 0.0125f, 32700, 0);
                vec3AddScaled(POSITION(boss), POSITION(boss), 21.3256f, boss->matrix[1]);
                D_800DE728.descent = 0.0f;
                PLAY(5, D_800DE730);
                D_800DE72C = 10.0f;
                D_800DE124 = 2;
                tasks->goalDistance = 1.0f;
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
                    func_8007CA0C(player, 11, from, to, targetFrom, endTarget);
                    func_8007CA98((Human *)player, 11, 6.0f, 1.0f);
                }
                boss->minFacing = -1.0f;
                func_800072C0(0x75, 7, 0.2f, 32000, 0);
                break;
            case 2:
                boss->waypoints = D_8018D510;
                func_800055D8(boss->waypoints, D_800DE8C8, D_800DEB38, GLAD_WAYPOINT_COUNT);
                boss->waypointCount = GLAD_WAYPOINT_COUNT;
                D_800DE728.descent = 0.0f;
                D_800DE72C = 9.0f;
                PLAY(2, D_800DE730);

                func_8001193C(boss->nodes[2], 0, 0, 0, 0);
                boss->nodes[2] = 0;
                DISABLE_HITS((Actor *)boss->partActors[2]);
                func_8001193C(boss->nodes[3], 0, 0, 0, 0);
                boss->nodes[3] = 0;
                DISABLE_HITS((Actor *)boss->partActors[3]);
                func_8001193C(boss->nodes[1], 0, 0, 0, 0);
                node = func_80011508(boss->nodes[1], 0);
                func_8001193C(node, 0, 0, 0, 0);
                node = func_80011508(boss->nodes[1], 1);
                func_8001193C(node, 0, 0, 0, 0);
                node = func_80011508(boss->nodes[1], 2);
                func_8001193C(node, 0, 0xFFFF, 0, 0);
                node = func_80011508(boss->nodes[1], 3);
                func_8001193C(node, 0, 0, 0, 0);
                node = func_80011508(boss->nodes[0], 3);
                func_8001193C(node, 0, 0, 0, 0);
                DISABLE_HITS((Actor *)boss->partActors[1]);

                boss->health = MAX_HEALTH;
                boss->timer = 60;
                next = func_80040018(boss, boss->waypoints, GLAD_WAYPOINT_COUNT, &boss->linkFlag);
                vec3Copy(tasks->goal, boss->waypoints[next].position);
                func_8003E850(tasks->goal, &D_800DF6E4, 30.0f);
                D_8018EB48 = 1;
                boss->waypoint = next;
                boss->nextWaypoint = next;
                func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
                D_800DE124 = 2;
                tasks->goalDistance = 1.0f;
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
                    func_8007CA0C(player, 11, from, to, targetFrom, targetTo);
                    func_8007CA98((Human *)player, 11, 6.0f, 1.0f);
                }
                break;
            case 3:
                IGNORE_TARGET(boss);
                boss->timer = 60;
                HIDE_NODE(boss->node);
                boss->node = 0;
                vec3Set(velocity, 0.0f, 0.0f, 0.0f);
                vec3Copy(point, POSITION(boss));
                point[2] += 20.0f;
                func_80064ED4(38, point, 0, velocity, 0, boss->area, boss);
                func_80064ED4(39, point, 0, velocity, 0, boss->area, boss);
                func_800072C0(14, 7, 0.05f, 32000, 0);
                func_800072C0(14, 7, 0.15f, 32000, 0);
                func_800072C0(14, 7, 0.25f, 32000, 0);
                func_800072C0(14, 7, 0.35f, 32000, 0);
                D_800DE124 = 2;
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
                    func_8007CA0C(player, 11, from, to, targetFrom, targetTo);
                    func_8007CA98((Human *)player, 11, 6.0f, 1.0f);
                }
                break;
            }
            if (boss->stage != 3) {
                boss->health = MAX_HEALTH;
            }
            break;
        case BOSS_ABOUT_TO_DIE:
            STOP_TASK(0);
            boss->jumpSpeed = 0.0f;
            IGNORE_TARGET(boss);
            switch (boss->stage) {
            case 0:
                PLAY(4, D_800DE730);
                boss->timer = 120;
                vec3Subtract(point, D_800DE850, POSITION(boss));
                point[2] = 0.0f;
                vec3Normalize(point);
                boss->pose.angles[0] = atan2Degrees(-point[0], point[1]);
                func_80010B54(boss->matrix, &boss->pose);
                D_800DE124 = 2;
                player = boss->aim.target;
                if (player) {
                    D_8018F2B8 = boss->matrix;
                    vec3Set(D_8018F2C0, 0.0f, 5.0f, 0.0f);
                    vec3Set(point, 10.0f, 50.0f, 5.0f);
                    mat4TransformPoint(D_8018F2D0, point, boss->matrix);
                    vec3Set(point, 10.0f, 40.0f, 0.0f);
                    mat4TransformPoint(D_8018F2E0, point, boss->matrix);
                    point[2] = POSITION(player)[2];
                    D_8018F2EC = 180.0f - boss->pose.angles[0];
                    D_8018F2DC = boss;
                    D_800DF6E8 = 4.0f;
                    func_80009998(9);
                }
                break;
            case 1:
                boss->timer = 60;
                break;
            case 2:
                boss->unk598 = 0;
                func_800663D8(boss->sparks, boss->sparkPlaces, 4, 4, boss->unk598, 30.0f);
                boss->timer = 60;
                break;
            }
            if (boss->unkB4) {
                func_8001193C(boss->unkB4, 0, 0, 0, 0);
                boss->unkB4 = 0;
            }
            break;
        }
        break;

    case NAME_LOAD:
        switch (state) {
        case BOSS_ACTIVE:
            boss->jumpSpeed = 10.0f + DIFFICULTY * 2;
            if (D_800DF704 == 0) {
                D_800DF704 = 15;
            }
            D_800DF70C = -0.06f;
            break;
        case BOSS_ASLEEP:
            STOP_TASK(0);
            func_800113E8(boss->node, boss->matrix);
            POSITION(boss)[2] = boss->minZ + 3.485f;
            func_80011378(boss->node, boss->matrix);
            ALLOW_TARGET(boss);
            break;
        case BOSS_DYING:
            STOP_TASK(0);
            IGNORE_TARGET(boss);
            break;
        case BOSS_DEAD:
            STOP_TASK(0);
            IGNORE_TARGET(boss);
            DISABLE_HITS(boss);
            DISABLE_PARTS(boss);
            HIDE_NODE(boss->unkB4);
            SEND_DEATH(boss);
            message[0] = 'die!';
            func_800267BC('Trop', message);
            D_800DF6E8 = 0.0f;
            player = func_800265F0(KIND_PLAYER, 0);
            if (player) {
                func_8007CA98((Human *)player, 7, 5.0f, 2.0f);
            }
            break;
        case BOSS_FIRING:
            boss->jumpSpeed = 0.0f;
            boss->timer = 60;
            if (D_800DF704 == 0) {
                D_800DF704 = 15;
            }
            D_800DF70C = 0.06f;
            break;
        case BOSS_STARTUP:
            func_800113E8(boss->node, boss->matrix);
            func_800105F8(boss->matrix, &boss->pose);
            vec3Copy(boss->heading, boss->matrix[1]);
            boss->timer = 120;
            boss->shots.pause = 0.0f;
            boss->jumpSpeed = 0.0f;
            ALLOW_TARGET(boss);
            START_TASK(0);
            player = func_800265F0(KIND_PLAYER, 0);
            if (player) {
                vec3Set(D_8018F2E0, 150.0f, 8.0f, 0.2f);
                D_8018F2EC = 90.0f;
                D_8018F2B8 = boss->matrix;
                vec3Set(D_8018F2C0, 0.0f, 0.0f, 10.0f);
                D_8018F2DC = boss;
                D_800DF6E8 = 6.0f;
                func_80006C30((const unsigned char *)"Boss");
                func_80009998(9);
            }
            boss->health = MAX_HEALTH;
            boss->turnSpeed = 0.75f;
            D_800DF714 = 0;
            D_800DF710 = 0;
            func_800113E8(boss->nodes[0], boss->parts[0]);
            boss->parts[0][3][2] = 6.5f;
            func_80011378(boss->nodes[0], boss->parts[0]);
            func_800113E8(boss->nodes[LOAD_BODY_INDEX], boss->parts[LOAD_BODY_INDEX]);
            boss->parts[LOAD_BODY_INDEX][3][2] = 2.0f;
            func_80011378(boss->nodes[LOAD_BODY_INDEX], boss->parts[LOAD_BODY_INDEX]);
            break;
        case BOSS_ABOUT_TO_DIE:
            STOP_TASK(0);
            boss->timer = 0;
            START_SPARKS(boss);
            vec3Set(D_8018F2E0, 0.0f, 0.0f, -1000.0f);
            D_8018F2B8 = boss->matrix;
            vec3Set(D_8018F2C0, 0.0f, 0.0f, 10.0f);
            cameraY = RANDOM_SIGNED() * 5.0f;
            cameraY += cameraY > 0.0f ? 5 : -5;
            cameraX = RANDOM_RANGE(10.0f, 15.0f);
            vec3Set(point, cameraX, cameraY, RANDOM_RANGE(0.0f, 10.0f) + 10.0f);
            mat4TransformPoint(point, point, boss->matrix);
            vec3Copy(D_8018F2D0, point);
            D_8018F2DC = boss;
            D_800DF6E8 = 5.0f;
            func_80009998(9);
            break;
        }
        break;
    }
}

/* Bosses at the start, the damage they take, and hits with the body. guess: all names. */

typedef struct HealthMessage {
    int kind;                   /* 'Hlth' */
    int name;                   /* 0x04 */
    float part;                 /* 0x08, 0 to 1 */
} HealthMessage;

#define FRAME_TIME (1.0f / 30.0f)

void func_8004661C(Boss *boss)
{
    TaskList *tasks = &boss->tasks;
    int i;
    Mat4 turn;

    func_8000537C(tasks);
    boss->tasks.limit = 100;
    boss->tasks.minPriority = -0xFF;
    boss->tasks.mask = 0xFFFF;
    boss->aim.target = func_800266CC(KIND_PLAYER, 0);
    boss->radius = 0.01f;
    boss->hitRadius = 0.01f;
    boss->bottom = 0.0f;
    boss->top = 0.0f;
    switch (boss->name) {
    case NAME_ATST:
        boss->unkAC = 18.0f;
        func_80018D24(0, 0, &boss->action, &boss->motion, D_800DE5CC);
        tasks->tasks[0].values[0] = 1.0f;
        tasks->tasks[0].values[1] = 2.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = 1;
        boss->jumpSpeed = 0.0f;
        for (i = 0; i < 7; i++) {
            boss->partHealth[i] = 100.0f;
        }
        vec3Copy(tasks->goal, boss->home->position);
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].values[1] = 5.0f;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = FRAME_TIME;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = 5;
        break;
    case NAME_GLAD:
        boss->unkAC = 5.0f;
        tasks->tasks[0].values[0] = 1.0f;
        tasks->tasks[0].values[1] = 6.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = 1;
        boss->jumpSpeed = 0.0f;
        for (i = 0; i < 9; i++) {
            boss->partHealth[i] = 100.0f;
        }
        vec3Copy(tasks->goal, boss->home->position);
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].values[1] = 5.0f;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = FRAME_TIME;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = 5;
        func_80018D24(1, 0, &boss->action, &boss->motion, D_800DE730);
        boss->stage = 0;
        break;
    case NAME_IG88:
        boss->unkAC = 5.0f;
        tasks->tasks[0].values[0] = 0;
        tasks->tasks[0].values[1] = 12.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = 1;
        for (i = 0; i < 1; i++) {
            boss->partHealth[i] = 100.0f;
        }
        vec3Copy(tasks->goal, boss->home->position);
        D_8018EB48 = 1;
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].values[1] = 5.0f;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = FRAME_TIME;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = 5;
        func_80018D24(0, 0, &boss->action, &boss->motion, D_800DF4E8);
        boss->radius = 2.5f;
        boss->hitRadius = 2.5f;
        boss->jumpSpeed = 4.0f;
        boss->bottom = 0.0f;
        boss->top = 8.0f;
        if (boss->unkB4 != 0) {
            func_8001193C(boss->unkB4, 0, 0, 0, 0);
        }
        boss->unkB4 = 0;
        break;
    case NAME_LOAD:
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = 0.2f;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = 3;
        tasks->tasks[3].values[0] = 0;
        tasks->tasks[3].values[1] = 5.0f;
        tasks->tasks[3].priority = 0;
        tasks->tasks[3].unk1C = 0;
        tasks->tasks[3].last = tasks->time;
        tasks->tasks[3].interval = FRAME_TIME;
        tasks->tasks[3].flags = TASK_ACTIVE;
        tasks->tasks[3].kind = 5;
        boss->jumpSpeed = 3.0f;
        for (i = 0; i < 13; i++) {
            boss->partHealth[i] = 100.0f;
        }
        tasks->goalDistance = 6.0f;
        break;
    case NAME_BOBA:
        func_80018D24(0, 0, &boss->action, &boss->motion, D_800DF1B8);
        boss->jumpSpeed = 8.0f;
        tasks->tasks[0].values[0] = 1.0f;
        tasks->tasks[0].values[1] = 2.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = 1;
        func_80010AF8(turn, 180.0f, 0, 0);
        func_800113E8(boss->node, boss->matrix);
        mat4PreMultiply(boss->matrix, turn);
        func_80011378(boss->node, boss->matrix);
        boss->radius = 2.5f;
        boss->hitRadius = 2.5f;
        boss->bottom = 0.0f;
        boss->top = 6.0f;
        break;
    case NAME_SLAV:
        tasks->tasks[0].values[0] = 0;
        tasks->tasks[0].values[1] = 1.0f;
        tasks->tasks[0].priority = 0;
        tasks->tasks[0].unk1C = 0;
        tasks->tasks[0].last = tasks->time;
        tasks->tasks[0].interval = FRAME_TIME;
        tasks->tasks[0].flags = TASK_ACTIVE;
        tasks->tasks[0].kind = 1;
        tasks->tasks[1].values[0] = 0;
        tasks->tasks[1].priority = 0;
        tasks->tasks[1].unk1C = 0;
        tasks->tasks[1].last = tasks->time;
        tasks->tasks[1].interval = 0.2f;
        tasks->tasks[1].flags = TASK_ACTIVE;
        tasks->tasks[1].kind = 3;
        boss->jumpSpeed = 0.0f;
        vec3Copy(tasks->goal, boss->home->position);
        tasks->goal[2] += 20.0f;
        vec3Set(tasks->toGoal, 0, 0, 0);
        tasks->goalDistance = 0.1f;
        for (i = 0; i < 12; i++) {
            boss->partHealth[i] = 100.0f;
        }
        func_80010AF8(turn, 0, 90.0f, 0);
        func_800113E8(boss->node, boss->matrix);
        mat4PreMultiply(boss->matrix, turn);
        func_80011378(boss->node, boss->matrix);
        break;
    default:
        boss->jumpSpeed = 0.0f;
        break;
    }
    func_80040478(boss, 1);
}

void func_80046CE4(void)
{
}

#define MAX_DAMAGE BY_DIFFICULTY(40, 35, 30)

/* Takes the damage of this frame off the health and tells the player's display. */
void func_80046CEC(Boss *boss)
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
    if (boss->name == NAME_GLAD && boss->damage > MAX_DAMAGE * 0.15f) {
        boss->damage = MAX_DAMAGE * 0.15f;
    }
    if (boss->name == NAME_LOAD && boss->damage > MAX_DAMAGE * 0.5f) {
        boss->damage = MAX_DAMAGE * 0.5f;
    }
    boss->health -= boss->damage;
    boss->damage = 0.0f;
    if (before != boss->health && before >= 0.0f) {
        message.kind = 0x486C7468; /* 'Hlth' */
        message.name = boss->name;
        message.part = boss->health >= 1.0f ? boss->health / MAX_HEALTH : 0.0f;
        player = func_800266CC(KIND_PLAYER, 0);
        func_80026744(player, &message);
    }
    if (D_800DF6E0 <= 0.0f) {
        pitch = PITCH(0.75, 1.25, 0.25);
        func_8000743C(75, 6, pitch, 24000, boss->matrix[3], 0);
        D_800DF6E0 = 0.2f;
    } else {
        D_800DF6E0 -= D_80190068;
    }
}

/* A radius below 0 cannot be hit. */
#define TURN_OFF(boss) \
    if ((boss) != 0 && (boss)->radius > 0.0f) { \
        (boss)->radius = -(boss)->radius; \
    }
#define TURN_ON(boss) \
    if ((boss) != 0 && (boss)->radius < 0.0f) { \
        (boss)->radius = -(boss)->radius; \
    }

/*
 * Hits the target that is too near. Returns 1 if it did.
 * guess: the names position, target and strength. The instructions are the same without them, but the original's frame
 * has room for two locals above the message besides tasks and for two or three below it. Without reached IDO drops the
 * comparison at the end of the first case.
 */
int func_800470A8(Boss *boss)
{
    TaskList *tasks = &boss->tasks;
    int reached;
    Actor *target;
    DirectedShot message;
    float *position;
    float strength;

    if (boss != 0 && (boss->flags & TARGET_IGNORED)) {
        return 0;
    }
    switch (boss->name) {
    case NAME_IG88:
        if (boss->aim.distance < 6.0f) {
            TURN_OFF(boss);
            position = boss->matrix[3];
            strength = 0.5f;
            message.hit.kind = 0x73686F74; /* 'shot' */
            message.hit.sender = (Actor *)boss;
            message.hit.flags = 0x80;
            message.hit.position = position;
            message.hit.normal = 0;
            message.hit.strength = strength;
            message.hit.part = 0;
            message.direction = position;
            target = boss->aim.target;
            func_80026744(target, &message);
            reached = tasks->reach < tasks->goalDistance;
            if (reached) { /* guess: empty. The original compares, branches and does nothing. */
            }
            return 1;
        }
        TURN_ON(boss);
        return 0;
    case NAME_BOBA:
        if (boss->aim.distance < 5.0f) {
            func_80040478(boss, 9);
            position = boss->matrix[3];
            strength = 0.5f;
            message.hit.kind = 0x73686F74; /* 'shot' */
            message.hit.sender = (Actor *)boss;
            message.hit.flags = 0x80;
            message.hit.position = position;
            message.hit.normal = 0;
            message.hit.strength = strength;
            message.hit.part = 0;
            message.direction = position;
            target = boss->aim.target;
            func_80026744(target, &message);
            return 1;
        }
        return 0;
    case NAME_LOAD:
        if (boss->aim.distance < 8.0f) {
            position = boss->matrix[3];
            strength = 0.5f;
            message.hit.kind = 0x73686F74; /* 'shot' */
            message.hit.sender = (Actor *)boss;
            message.hit.flags = 0x80;
            message.hit.position = position;
            message.hit.normal = 0;
            message.hit.strength = strength;
            message.hit.part = 0;
            message.direction = position;
            target = boss->aim.target;
            func_80026744(target, &message);
            return 1;
        }
        return 0;
    case NAME_GLAD:
        if (boss->stage == 0 && boss->aim.distance < 5.0f) {
            position = boss->matrix[3];
            strength = 0.5f;
            message.hit.kind = 0x73686F74; /* 'shot' */
            message.hit.sender = (Actor *)boss;
            message.hit.flags = 0x80;
            message.hit.position = position;
            message.hit.normal = 0;
            message.hit.strength = strength;
            message.hit.part = 0;
            message.direction = position;
            target = boss->aim.target;
            func_80026744(target, &message);
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}

void func_80047364(void)
{
}

#undef PLAY
#undef SHOOT

/* What each boss decides in its present state. guess: names. */

/* guess: both effects scatter particles around the turret translation. */
#define SCATTER_AT_TURRET(b) { \
    turret = (b)->turret[3]; \
    COPY3(place, turret); \
    place[0] += (RANDOM() - 0.5) * scatter; \
    place[1] += (RANDOM() - 0.5) * scatter; \
    place[2] += (RANDOM() - 0.5) * scatter; \
}

#define ATST_MAY_STOP(b) \
    (DISTANCE((b)->unkA8, firstStep) <= stepTolerance || DISTANCE((b)->unkA8, secondStep) <= stepTolerance)

/* Decisions of 'ATST' */
void func_8004736C(Boss *boss)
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
    case 0:
        boss->timer--;
        if (D_800DF6E8 <= 0.0f) {
            if (boss->timer == 0) {
                if (boss->aim.flatFacing < rearFacing && RANDOM() > thinkThreshold && !SEES(boss, KIND_BOX)) {
                    func_80040478(boss, 14);
                } else {
                    boss->timer = 20;
                }
            } else if (boss->aim.flatFacing > frontFacing) {
                if (ATST_MAY_STOP(boss)) {
                    func_80040478(boss, 8);
                }
            } else if (boss->aim.flatFacing < rearFacing) {
                roll = RANDOM();
                if (roll > thinkThreshold) {
                    func_80040478(boss, 14);
                }
            }
        }
        if (boss->state != 8) {
            x = boss->matrix[3][0];
            if (x > boss->maxX) {
                func_80040478(boss, 7);
            }
            if (x < boss->minX) {
                func_80040478(boss, 7);
            }
            y = boss->matrix[3][1];
            if (y > boss->maxY) {
                func_80040478(boss, 7);
            }
            if (y < boss->minY) {
                func_80040478(boss, 7);
            }
        }
        /* and on */
    case 5:
        boss->timer--;
        func_8000743C(6, 5, 0.375f, 32000, POSITION(boss), 1);
        break;
    case 8:
        if (boss->aim.flatFacing < rearFacing && RANDOM() > thinkThreshold) {
            func_80040478(boss, 14);
        } else if (boss->aim.flatFacing < frontFacing) {
            func_80040478(boss, 0);
        } else if (boss->aim.distance > standRange || !SEES(boss, KIND_BOX)) {
            func_80040478(boss, 0);
        }
        break;
    case 7:
        boss->timer--;
        func_8000743C(6, 5, 0.375f, 32000, POSITION(boss), 1);
        mat4GetRow3(boss->matrix, 1, forward);
        mat4GetRow3(boss->matrix, 3, position);
        center[0] = boss->minX + (boss->maxX - boss->minX) / 2;
        center[1] = boss->minY + (boss->maxY - boss->minY) / 2;
        center[2] = 0.0f;
        toCenter[0] = center[0] - position[0];
        toCenter[1] = center[1] - position[1];
        toCenter[2] = center[2] - position[2];
        D_8018EB0C = vec3Length(toCenter);
        vec3Normalize(toCenter);
        D_8018EB10 = vec3Dot(forward, toCenter);
        D_8018EB14 = toCenter[0] * forward[1] - toCenter[1] * forward[0];
        x = boss->matrix[3][0];
        y = boss->matrix[3][1];
        if (D_8018EB10 < centerFacing
            && (x > boss->maxX || x < boss->minX || y > boss->maxY || y < boss->minY)) {
            boss->pose.angles[0] += D_8018EB14 < 0.0f ? 2.0f : -2.0f;
            if (boss->pose.angles[0] > 180.0f) {
                boss->pose.angles[0] -= 360.0f;
            } else if (boss->pose.angles[0] < -180.0f) {
                boss->pose.angles[0] += 360.0f;
            }
            func_80010B54(boss->matrix, &boss->pose);
        } else if (x < boss->maxX && x > boss->minX && y < boss->maxY && y > boss->minY) {
            if (boss->state != 11) {
                func_80040478(boss, 0);
            }
        }
        if (boss->state == 11) {
            func_80040478(boss, 3);
        }
        if (boss->aim.flatFacing > frontFacing) {
            if (ATST_MAY_STOP(boss)) {
                func_80040478(boss, 8);
            }
        }
        break;
    case 14:
        boss->timer--;
        if (boss->timer <= 0 || (boss->aim.flatFacing > frontFacing && SEES(boss, KIND_BOX))) {
            func_80040478(boss, 0);
        }
        break;
    case 10:
        boss->timer--;
        bossCount = func_80026684(KIND_BOSS);
        if (bossCount == 1) {
            if (boss->timer <= 0) {
                func_80040478(boss, 0);
            }
        } else {
            seen = SEES(boss, KIND_BOX);
            if ((seen && boss->aim.distance < sightRange) || boss->aim.distance < wakeRange) {
                func_80040478(boss, 0);
            }
        }
        break;
    case 3:
        boss->timer++;
        if (D_800DF6E8 > 0.0f && D_800DF6E8 < 1.0f) {
            func_80040478(boss, 4);
        }
        if (!(func_800B9750() & 3)) {
            SCATTER_AT_TURRET(boss);
            smokeSize = RANDOM() * 8.0f + minSmokeSize;
            func_80064A0C(place, 0, 1, smokeSize);
            pitch = PITCH(1.0, 1.5, 0.25);
            func_8000743C(0x48, 6, pitch, 32000, POSITION(boss), 0);
        }
        if (func_800B9750() & 4) {
            SCATTER_AT_TURRET(boss);
            smokeSize = RANDOM() * 6.0f + minSmokeSize;
            func_80064A60(place, 0, 1, smokeSize, 0.5f, 10, 10, 10, 100, 1);
        }
        func_8000743C(0x6C, 5, 0.2f, 32000, POSITION(boss), 1);
        break;
    case 4:
        boss->timer++;
        if (boss->timer == 120) {
            func_800663D8(boss->sparks, boss->sparkPlaces, 4, 4, boss->timer, 30.0f);
            pitch = PITCH(0.5, 1.5, 0.25);
            func_800072C0(0x48, 6, pitch, 32000, 0);
        }
        break;
    }
}

#undef ATST_MAY_STOP
#undef SCATTER_AT_TURRET

#define PLAY(id) func_80018D24(id, 1, &boss->action, &boss->motion, D_800DF4E8)

/* Decisions of 'IG88' */
void func_80048060(Boss *boss)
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
    const float effectSeconds = 4.0f;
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
    float reach;
    float before;
    float part;
    Vec3 oldGoal;
    Vec3 place;

    const float turnThreshold = 12.0f;
    const float holdRange = 20.0f;
    const float minFacing = 0.5f;

    func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
    mat4GetRow3(boss->matrix, 3, position);
    switch (boss->state) {
    case 5:
        boss->timer--;
        if (boss->timer <= decisionTime) {
            if (!SEES_PLAYER(boss)) {
                func_80040478(boss, 0);
            } else if (boss->timer <= 0) {
                if (boss->aim.distance > holdRange) {
                    func_80040478(boss, 0);
                } else {
                    func_80040478(boss, 5);
                }
            } else if (!(boss->timer & pathCheckMask)) {
                next = func_800402CC(boss, &flag);
                if (boss->aim.distance > holdRange && next != boss->nextWaypoint) {
                    func_80040478(boss, 0);
                }
            }
        }
        break;
    case 0:
        func_8000743C(0x43, 5, walkPitch, motorVolume, POSITION(boss), 1);
        boss->timer--;
        if (boss->timer <= decisionTime) {
            if (boss->aim.distance < closeRange) {
                func_80040478(boss, 5);
            } else if (boss->timer <= 0) {
                if (boss->aim.flatFacing >= minFacing && boss->aim.distance <= fireRange && SEES_PLAYER(boss)) {
                    func_80040478(boss, 5);
                } else {
                    PLAY(1);
                    func_80040478(boss, 8);
                }
            } else {
                reach = tasks->reach;
                vec3Copy(oldGoal, tasks->goal);
                if (reach <= tasks->goalDistance) {
                    next = func_80040018(boss, boss->waypoints, boss->waypointCount, &flag);
                    if (next != boss->nextWaypoint) {
                        vec3Copy(tasks->goal, boss->waypoints[next].position);
                        D_8018EB48 = 1;
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        boss->linkFlag = flag;
                        func_80004B40((PointRay *)tasks->goal, POSITION(boss));
                        vec3Copy(D_8018EB28, tasks->toGoal);
                        D_8018EB28[2] = 0.0f;
                        vec3Normalize(D_8018EB28);
                        angle = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]);
                        func_800105F8(boss->matrix, &boss->pose);
                        turn = angle - boss->pose.angles[0];
                        if (turn > 180.0f) {
                            turn -= 360.0f;
                        }
                        if (turn < -180.0f) {
                            turn += 360.0f;
                        }
                        if (ABS(turn) > turnThreshold) {
                            if (!SEES_PLAYER(boss) && RANDOM() > stopThreshold) {
                                func_80040478(boss, 8);
                            } else {
                                func_80040478(boss, 7);
                            }
                        } else if (boss->linkFlag & LINK_NEGATIVE) {
                            func_80040478(boss, 9);
                        }
                    } else {
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        func_80040478(boss, 5);
                    }
                }
            }
        }
        break;
    case 16:
        func_8000743C(0x43, 5, runPitch, motorVolume, POSITION(boss), 1);
        boss->timer--;
        if (boss->timer <= 0) {
            if (boss->aim.flatFacing >= minFacing && boss->aim.distance <= fireRange && SEES_PLAYER(boss)
                && RANDOM() > fireThreshold) {
                func_80040478(boss, 5);
            } else {
                PLAY(1);
                func_80040478(boss, 8);
            }
        } else {
            reach = tasks->reach;
            vec3Copy(oldGoal, tasks->goal);
            if (reach <= tasks->goalDistance) {
                next = func_80005724(boss->waypoints, D_8018EB70, &boss->linkFlag, boss->waypointCount,
                                     boss->nextWaypoint, D_800DF6FC);
                if (next != boss->nextWaypoint) {
                    vec3Copy(tasks->goal, boss->waypoints[next].position);
                    D_8018EB48 = 1;
                    boss->waypoint = boss->nextWaypoint;
                    boss->nextWaypoint = next;
                    func_80004B40((PointRay *)tasks->goal, POSITION(boss));
                    vec3Copy(D_8018EB28, tasks->toGoal);
                    D_8018EB28[2] = 0.0f;
                    vec3Normalize(D_8018EB28);
                    angle = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]);
                    func_800105F8(boss->matrix, &boss->pose);
                    turn = angle - boss->pose.angles[0];
                    if (turn > 180.0f) {
                        turn -= 360.0f;
                    }
                    if (turn < -180.0f) {
                        turn += 360.0f;
                    }
                    if (ABS(turn) > turnThreshold) {
                        func_80040478(boss, 7);
                    } else if (boss->linkFlag & LINK_NEGATIVE) {
                        func_80040478(boss, 9);
                    }
                } else {
                    boss->waypoint = boss->nextWaypoint;
                    boss->nextWaypoint = next;
                    D_800DF6FC = -1;
                    func_80040478(boss, 0);
                }
            }
        }
        break;
    case 9:
        if (D_8018EB44 - boss->matrix[3][2] < liftTolerance) {
            func_80040478(boss, 13);
        }
        break;
    case 13:
        vec3Copy(place, POSITION(boss));
        func_8003E850(place, &boss->drop, probeHeight);
        if (D_8018EB4C < D_8018EB40) {
            boss->drop = 0.0f;
            vec3Copy(POSITION(boss), D_8018EB50);
            vec3Copy(boss->pose.position, D_8018EB50);
            PLAY(6);
            func_800072C0(0x6B, 5, landPitch, 32000, 1);
            if (boss->aim.distance < closeRange) {
                func_80040478(boss, 5);
            } else {
                func_80040478(boss, 8);
            }
        } else if (boss->drop < landingHeight) {
            PLAY(6);
            func_8000743C(0x6B, 5, landPitch, 32000, POSITION(boss), 1);
        }
        break;
    case 8:
        if (boss->action.index != 1) {
            PLAY(1);
        } else {
            if (boss->timer < 30) {
                pitch = PITCH(0.5, 1.5, 0.25);
                func_8000743C(0x24, 5, pitch, motorVolume, POSITION(boss), 1);
            }
            boss->timer--;
            if (boss->timer <= 0) {
                if (boss->aim.flatFacing >= minFacing && SEES_PLAYER(boss)) {
                    func_80040478(boss, 5);
                } else {
                    next = func_80040018(boss, boss->waypoints, boss->waypointCount, &flag);
                    if (next != boss->nextWaypoint) {
                        vec3Copy(tasks->goal, boss->waypoints[next].position);
                        D_8018EB48 = 1;
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        boss->linkFlag = flag;
                        func_80004B40((PointRay *)tasks->goal, POSITION(boss));
                        vec3Copy(D_8018EB28, tasks->toGoal);
                        D_8018EB28[2] = 0.0f;
                        vec3Normalize(D_8018EB28);
                        angle = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]);
                        func_800105F8(boss->matrix, &boss->pose);
                        turn = angle - boss->pose.angles[0];
                        if (turn > 180.0f) {
                            turn -= 360.0f;
                        }
                        if (turn < -180.0f) {
                            turn += 360.0f;
                        }
                        if (ABS(turn) >= turnThreshold) {
                            func_80040478(boss, 7);
                        } else if (boss->linkFlag & LINK_NEGATIVE) {
                            func_80040478(boss, 9);
                        } else {
                            func_80040478(boss, 0);
                        }
                    } else {
                        func_80040478(boss, 5);
                    }
                    func_80004B40((PointRay *)tasks->goal, POSITION(boss));
                }
            }
        }
        break;
    case 7:
        boss->timer--;
        func_8000743C(0x7A, 5, 0.5f, 22000, POSITION(boss), 1);
        vec3Copy(D_8018EB28, tasks->toGoal);
        D_8018EB28[2] = 0.0f;
        vec3Normalize(D_8018EB28);
        angle = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]);
        func_800105F8(boss->matrix, &boss->pose);
        before = angle - boss->pose.angles[0];
        if (before > 180.0f) {
            before -= 360.0f;
        }
        if (before < -180.0f) {
            before += 360.0f;
        }
        if (ABS(before) <= turnThreshold || boss->timer <= 0) {
            boss->pose.angles[0] = angle;
            func_80010B54(boss->matrix, &boss->pose);
            if (boss->linkFlag & LINK_NEGATIVE) {
                func_80040478(boss, 9);
            } else {
                func_80040478(boss, 0);
            }
        } else {
            vec3Copy(D_8018EB28, tasks->toGoal);
            D_8018EB28[2] = 0.0f;
            vec3Normalize(D_8018EB28);
            side = D_8018EB28[0] * boss->matrix[1][1] - D_8018EB28[1] * boss->matrix[1][0];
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
            func_80010B54(boss->matrix, &boss->pose);
            if ((before < 0.0f && turn >= 0.0f) || (before >= 0.0f && turn < 0.0f)) {
                boss->pose.angles[0] = angle;
                if (boss->linkFlag & LINK_NEGATIVE) {
                    func_80040478(boss, 9);
                } else {
                    func_80040478(boss, 0);
                }
            }
            func_80010B54(boss->matrix, &boss->pose);
        }
        func_80004B40((PointRay *)tasks->goal, POSITION(boss));
        break;
    case 3:
        if (boss->timer == 110) {
            func_8000743C(0x6C, 5, deathPitch, 32000, POSITION(boss), 0);
            func_8000743C(0x6C, 5, deathPitch, 32000, POSITION(boss), 0);
        }
        boss->timer--;
        if (D_800DF6E8 <= deathSeconds) {
            func_80040478(boss, 4);
        } else if (D_800DF6E8 < effectSeconds) {
            func_8004037C();
        }
        break;
    case 6:
        func_8000743C(0x1A, 5, 0.25f, 32000, POSITION(boss), 1);
        if (boss->unk6F8 < 2.0f + (3.0f - 2.0f) * (DIFFICULTY - 1) - 0.3f) {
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
                func_80040478(boss, 16);
            } else if (boss->aim.flatFacing >= minFacing && SEES_PLAYER(boss)) {
                func_80040478(boss, 5);
            } else {
                func_80040478(boss, 0);
            }
        }
        break;
    case 10:
        pitch = PITCH(0.5, 1.5, 0.25);
        func_8000743C(0x24, 5, pitch, motorVolume, POSITION(boss), 1);
        if (D_800DF6E8 <= 0.0f) {
            if (boss->linkFlag & LINK_NEGATIVE) {
                func_80040478(boss, 9);
            } else {
                func_80040478(boss, 0);
            }
        }
        break;
    }
}

#undef PLAY
#define PLAY(id) func_80018D24(id, 1, &boss->action, &boss->motion, D_800DF1B8)

/* Decisions of 'boba' */
void func_800492F0(Boss *boss)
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
    case 10:
        primary->flags &= 0x7FFF;
        boss->timer--;
        if (boss->timer == 0) {
            PLAY(1);
            boss->state = 9;
        }
        break;
    case 9:
        primary->flags &= 0x7FFF;
        if (D_8018EB44 - boss->matrix[3][2] < 0.5) {
            func_80040478(boss, 13);
        }
        func_8000743C(0x6D, 4, 0.3f, 15000, POSITION(boss), 1);
        break;
    case 12:
        boss->timer--;
        if (boss->timer < 0) {
            func_80040478(boss, 0);
        }
        func_8000743C(0x6D, 4, 0.25f, 15000, POSITION(boss), 1);
        break;
    case 13:
        primary->flags |= TASK_ACTIVE;
        vec3Copy(place, POSITION(boss));
        func_8003E850(place, &boss->drop, 8.5f);
        if (D_8018EB4C < D_8018EB40) {
            boss->drop = 0.0f;
            vec3Copy(POSITION(boss), D_8018EB50);
            vec3Copy(boss->pose.position, D_8018EB50);
            if (boss->action.index == 4) {
                PLAY(12);
            } else {
                if (D_800DF6E8 <= 0.0f) {
                    PLAY(5);
                } else {
                    PLAY(13);
                }
                func_8000743C(0x6B, 5, 0.25f, 24000, POSITION(boss), 1);
                engageRange = 50.0f;
                if (boss->aim.distance > engageRange) {
                    func_80040478(boss, 8);
                } else {
                    func_80040478(boss, 5);
                }
            }
        }
        func_8000743C(0x6D, 4, 0.125f, 15000, POSITION(boss), 1);
        break;
    case 3:
        PLAY(11);
        if (tasks->reach < tasks->goalDistance) {
            func_80040478(boss, 4);
        }
        break;
    case 5:
        primary->flags |= TASK_ACTIVE;
        boss->timer--;
        if (D_800DF6E8 < 0.0f) {
            pursuitRange = 100.0f;
            if (boss->timer <= 0 || !SEES_PLAYER(boss) || boss->aim.distance > pursuitRange) {
                func_80040478(boss, 9);
            }
        }
        if (!(boss->timer & 0xF)) {
            switch (boss->shots.gun) {
            case 0:
                break;
            case 1:
                weaponRange = 15.0f;
                if (boss->aim.distance > weaponRange) {
                    func_80040478(boss, 0);
                }
                break;
            case 2:
                break;
            }
        }
        if (boss->action.index == 4) {
            func_8000743C(0x6D, 4, 0.25f, 15000, POSITION(boss), 1);
        }
        break;
    case 0:
        primary->flags |= TASK_ACTIVE;
        boss->timer--;
        if (boss->timer <= 0) {
            if (boss->aim.flatFacing >= 0.5f && boss->aim.distance <= 30.0f && SEES_PLAYER(boss)) {
                func_80040478(boss, 5);
            } else {
                func_80040478(boss, 9);
            }
        } else if (boss->aim.distance >= 60.0f) {
            func_80040478(boss, 9);
        }
        if (boss->action.index == 4) {
            func_8000743C(0x6D, 4, 0.25f, 15000, POSITION(boss), 1);
        }
        break;
    case 8:
        endTime = D_800DF6E8;
        if (endTime > 0.0f && endTime < 1.0f) {
            func_80040478(boss, 5);
        } else {
            primary->flags &= 0x7FFF;
            boss->timer--;
            if (boss->timer <= 0) {
                if (SEES_PLAYER(boss)) {
                    if (boss->aim.flatFacing >= 0.5f) {
                        func_80040478(boss, 5);
                    } else {
                        func_80040478(boss, 9);
                    }
                } else {
                    if (CLIP_ENDS(boss->motion.current)) {
                        PLAY(0);
                    }
                    func_80040478(boss, 8);
                }
            } else if (CLIP_ENDS(boss->motion.current)) {
                PLAY(0);
            }
        }
        break;
    case 6:
        primary->flags &= 0x7FFF;
        clip = boss->motion.current;
        if (CLIP_ENDS(clip)) {
            if (DIFFICULTY == 0) {
                part = boss->health / MAX_HEALTH;
            } else {
                part = boss->health / MAX_HEALTH * (DIFFICULTY / 3.0f);
            }
            roll = RANDOM();
            if (roll > part) {
                func_80040478(boss, 9);
            } else if (boss->drop < 2.5) {
                func_80040478(boss, 5);
            } else {
                func_80040478(boss, 12);
            }
        }
        if (boss->action.index == 4) {
            func_8000743C(0x6D, 4, 0.25f, 15000, POSITION(boss), 1);
        }
        break;
    }
}

/* Decisions of 'slav', which keeps the height of its target */
void func_80049B5C(Boss *boss)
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
    case 9:
        func_8000743C(0x2A, 5, 0.25f, 15000, POSITION(boss), 1);
        if (boss->tasks.reach < boss->tasks.goalDistance) {
            func_80040478(boss, 0);
        }
        break;
    case 0:
        func_8000743C(0x6D, 5, 0.25f, 15000, POSITION(boss), 1);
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
    case 10:
        break;
    case 11:
        boss->timer++;
        pitch = PITCH(0.2, 1.5, 0.25);
        func_8000743C(0x6D, 5, pitch, 15000, POSITION(boss), 1);
        if (boss->tasks.reach < boss->tasks.goalDistance) {
            func_80040478(boss, 4);
        }
        break;
    }
    vec3Copy(place, POSITION(boss));
    place[2] += 10.0f;
    func_800666DC(place, boss->sparks, boss->sparkPlaces, 4, boss->timer, 0x90, boss, 0x1A);
}

/* Decisions of 'load' */
void func_80049DC4(Boss *boss)
{
    Vec3 place;
    float x;
    float y;
    int attacked;

    switch (boss->state) {
    case 10:
        if (D_800DF6E8 <= 0.0f) {
            func_80040478(boss, 0);
        }
        if (boss->stage == 0) {
            break;
        }
        break;
    case 0:
        x = boss->aim.target->matrix[3][0];
        y = boss->aim.target->matrix[3][1];
        if (x >= boss->minX && x <= boss->maxX && y >= boss->minY && y <= boss->maxY) {
            break;
        }
        if (boss->aim.flatFacing >= 0.5f && boss->aim.distance <= 20.0f) {
            func_80040478(boss, 5);
        }
        break;
    case 5:
        boss->timer--;
        if (boss->stage == 0) {
            attacked = boss->unk750;
        } else {
            attacked = boss->unk754;
        }
        if (boss->timer <= 0) {
            if (boss->aim.flatFacing < 0.5f && attacked == 0) {
                func_80040478(boss, 0);
            } else if (boss->aim.distance > 20.0f && attacked == 0) {
                func_80040478(boss, 0);
            }
        }
        break;
    case 11:
        boss->timer++;
        if (D_800DF6E8 > 0.0f && D_800DF6E8 < 1.0f) {
            func_80040478(boss, 4);
        } else if (!(boss->timer & 1)) {
            place[0] = RANDOM_RANGE(-5.0f, 5.0f);
            place[1] = RANDOM_RANGE(-5.0f, 5.0f);
            place[2] = RANDOM() * 15.0f;
            mat4TransformPoint(place, place, boss->matrix);
            func_80064A0C(place, 0, 0, RANDOM() * 10.0f + 10.0);
            func_800072C0(0x48, 6, PITCH(0.5, 1.5, 0.25), 24000, 0);
        }
        vec3Copy(place, POSITION(boss));
        place[2] += 10.0f;
        func_800666DC(place, boss->sparks, boss->sparkPlaces, 4, boss->timer, 0x90, boss, 0x1A);
        boss->jumpSpeed = 0.0f;
        break;
    case 4:                     /* guess: empty, the original has a table here and not four comparisons */
        break;
    }
}

#undef PLAY
#define PLAY(id) func_80018D24(id, 1, &boss->action, &boss->motion, D_800DE730)

#define MESSAGE_MORT 0x4D6F7274 /* 'Mort' */
#define MESSAGE_XJET 0x784A6574 /* 'xJet' */

/* guess: 'ATST' and 'glad' may only stop in two places of the step. */
#define MAY_STOP(boss) (DISTANCE((boss)->unkA8, 0.0f) <= 0.5 || DISTANCE((boss)->unkA8, 22.0f) <= 0.5)

/* Decisions of 'glad' */
void func_8004A1B0(Boss *boss)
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
    PartActor *arm;
    Clip *clip;
    float reach;
    float turn;
    Vec3 oldGoal;
    int mort;
    int message[2];
    Actor *player;
    float side;
    float rest;
    Vec3 way;
    float after;
    PartActor *body;
    Vec3 spark;
    Vec3 flame;
    Vec3 smoke;

    func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
    SUBTRACT3(toCenter, D_800DE850, POSITION(boss));
    D_8018EB0C = vec3Length(toCenter);
    vec3Normalize(toCenter);
    mat4GetRow3(boss->matrix, 1, forward);
    D_8018EB10 = vec3Dot(forward, toCenter);
    D_8018EB14 = toCenter[0] * forward[1] - toCenter[1] * forward[0];
    mat4GetRow3(boss->matrix, 3, position);
    if (boss->state == 1) {
        return;
    }
    body = boss->partActors[GLAD_BODY];
    body->offset[2] = 20.0f;
    switch (boss->stage) {
    case 0:
        if (boss->action.index == 2 || boss->action.index == 3) {
            boss->jumpSpeed = 0.0f;
        } else {
            boss->jumpSpeed = stage0Speed;
            if (!IS_DEAD(boss)) {
                func_800072C0(5, 5, 0.5f, 32700, 1);
            }
        }
        break;
    case 1:
        boss->jumpSpeed = stage1Speed;
        break;
    case 2:
        boss->jumpSpeed = stage2Speed;
        break;
    default:
        boss->jumpSpeed = 0.0f;
    }
    mat4GetRow3(boss->matrix, 1, forward);
    mat4GetRow3(boss->matrix, 3, position);
    vec3Copy(center, D_800DE850);
    SUBTRACT3(toCenter, center, position);
    D_8018EB0C = vec3Length(toCenter);
    vec3Normalize(toCenter);
    D_8018EB10 = vec3Dot(forward, toCenter);
    D_8018EB14 = toCenter[0] * forward[1] - toCenter[1] * forward[0];
    switch (boss->state) {
    case 7:
        if (boss->stage == 2 && SEES_PLAYER(boss)) {
            func_80040478(boss, 5);
            break;
        }
        switch (boss->stage) {
        case 0:
            if (boss->action.index == 3) {
                if (!CLIP_ENDS(boss->motion.current)) {
                    break;
                }
                PLAY(1);
            } else if (D_8018EB10 < centerFacing) {
                boss->pose.angles[0] += D_8018EB14 < 0.0f ? 6.0f : -6.0f;
                if (boss->pose.angles[0] > 180.0f) {
                    boss->pose.angles[0] -= 360.0f;
                } else if (boss->pose.angles[0] < -180.0f) {
                    boss->pose.angles[0] += 360.0f;
                }
                func_80010B54(boss->matrix, &boss->pose);
            } else if (D_8018EB0C <= centerRadius) {
                func_80040478(boss, 0);
            }
            /* PAL still tests facing and the step at 0x8004A614 and 0x8004A62C. */
            if (boss->aim.flatFacing > minFacing && MAY_STOP(boss)) {
            }
            break;
        case 1:
            if (SEES_PLAYER(boss)) {
                vec3Copy(tasks->goal, boss->aim.target->matrix[3]);
                func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
            }
            /* and on */
        case 2:
            if (SEES_PLAYER(boss)) {
                func_80040478(boss, 5);
            } else {
                vec3Copy(D_8018EB28, boss->tasks.toGoal);
                D_8018EB28[2] = 0.0f;
                vec3Normalize(D_8018EB28);
                angle = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]);
                func_800105F8(boss->matrix, &boss->pose);
                turn = angle - boss->pose.angles[0];
                WRAP_ANGLE(turn)
                if (ABS(turn) < turnThreshold) {
                    func_80040478(boss, 0);
                } else {
                    vec3Copy(D_8018EB28, boss->tasks.toGoal);
                    D_8018EB28[2] = 0.0f;
                    vec3Normalize(D_8018EB28);
                    side = D_8018EB28[0] * boss->matrix[1][1] - D_8018EB28[1] * boss->matrix[1][0];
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
                        func_80040478(boss, 0);
                    }
                    func_80010B54(boss->matrix, &boss->pose);
                }
            }
            break;
        }
        break;
    case 8:
        if (boss->aim.flatFacing < minFacing || boss->aim.distance > disengageRange) {
            func_80040478(boss, 0);
        } else {
            /* The gun comparison survives at 0x8004A9D0. */
            switch (boss->shots.gun) {
            case 0:
                break;
            case 1:
                break;
            case 2:
                break;
            }
        }
        boss->timer--;
        if (boss->timer <= 0) {
            func_80040478(boss, 8);
        }
        break;
    case 5:
        if (!CLIP_ENDS(boss->motion.current)) {
            break;
        }
        boss->timer--;
        if (boss->timer <= 0) {
            func_80040478(boss, 5);
        } else if (!SEES_PLAYER(boss)) {
            func_80040478(boss, 0);
            PLAY(3);
        } else if (boss->aim.distance > disengageRange && boss->stage == 1) {
            func_80040478(boss, 0);
        }
        break;
    case 0:
        if (boss->stage == 2 && SEES_PLAYER(boss)) {
            func_80040478(boss, 5);
            break;
        }
        switch (boss->stage) {
        case 0:
            if (boss->action.index == 3 && CLIP_ENDS(boss->motion.current)) {
                PLAY(1);
            }
            boss->timer--;
            if (boss->timer <= 0) {
                if (boss->aim.flatFacing > minFacing && SEES_PLAYER(boss)) {
                    if (boss->aim.distance <= stage0FireRange) {
                        func_80040478(boss, 5);
                    } else {
                        func_80040478(boss, 0);
                    }
                }
            } else if (boss->aim.flatFacing > minFacing && boss->aim.distance < standRange && MAY_STOP(boss)) {
                func_80040478(boss, 8);
                break;
            }
            break;
        case 1:
            if (SEES_PLAYER(boss)) {
                vec3Copy(tasks->goal, boss->aim.target->matrix[3]);
                tasks->goal[2] = boss->matrix[3][2];
                func_80004B40((PointRay *)boss->tasks.goal, POSITION(boss));
                if (boss->aim.distance <= stage1FireRange) {
                    func_80040478(boss, 5);
                } else {
                    func_80040478(boss, 0);
                }
            } else if (tasks->unkEC <= tasks->goalDistance) {
                /* guess: stage 1 checks arrival at the last visible goal.
                 * The movement code tests the same distance. No action survives. */
            }
            break;
        case 2:
            boss->timer--;
            if (boss->timer <= 0) {
                if (boss->aim.flatFacing > minFacing && RANDOM() > fireThreshold && SEES_PLAYER(boss)) {
                    func_80040478(boss, 5);
                } else {
                    func_80040478(boss, 0);
                }
            } else {
                reach = tasks->unkEC;
                vec3Copy(oldGoal, tasks->goal);
                if (reach <= tasks->goalDistance) {
                    next = func_80040018(boss, boss->waypoints, boss->waypointCount, &boss->linkFlag);
                    if (next != boss->nextWaypoint) {
                        vec3Copy(tasks->goal, boss->waypoints[next].position);
                        D_8018EB48 = 1;
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        func_80004B40((PointRay *)tasks->goal, POSITION(boss));
                        vec3Copy(D_8018EB28, tasks->toGoal);
                        D_8018EB28[2] = 0.0f;
                        vec3Normalize(D_8018EB28);
                        angle = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]);
                        func_800105F8(boss->matrix, &boss->pose);
                        after = angle - boss->pose.angles[0];
                        WRAP_ANGLE(after)
                        if (ABS(after) > pathThreshold) {
                            if (!SEES_PLAYER(boss) && RANDOM() > stopThreshold) {
                                func_80040478(boss, 0);
                            } else {
                                func_80040478(boss, 7);
                            }
                        }
                    } else {
                        boss->waypoint = boss->nextWaypoint;
                        boss->nextWaypoint = next;
                        func_80040478(boss, 5);
                    }
                }
            }
            break;
        }
        break;
    case 11:
        boss->timer--;
        if (boss->stage == 0) {
            func_800072C0(0x6C, 7, 0.2f, 32000, 0);
        }
        clip = boss->motion.current;
        if (CLIP_ENDS(clip) || boss->timer <= 0) {
            func_80040478(boss, 3);
        }
        break;
    case 3:
        switch (boss->stage) {
        case 0:
            if (!(func_800B9750() & 3)) {
                spark[0] = (RANDOM() - 0.5) * 3.0;
                spark[1] = RANDOM() * 10.0f + 10.0f;
                spark[2] = RANDOM() * 6.0f;
                mat4TransformPoint(spark, spark, boss->matrix);
                smokeSize = RANDOM() * 10.0f + 10.0;
                func_80064A0C(spark, 0, 0, smokeSize);
                pitch = PITCH(0.5, 1.5, 0.25);
                func_800072C0(0x49, 6, pitch, 24000, 0);
            }
            if (D_800DF6E8 <= 0.0f) {
                boss->stage++;
                func_80040478(boss, 10);
                func_8001193C(boss->nodes[6], 0, 0, 0, 0);
                boss->nodes[6] = 0;
                arm = boss->partActors[GLAD_LEFT_ARM];
                if (arm != 0 && arm->actor.radius > 0.0f) {
                    arm->actor.radius = -arm->actor.radius;
                }
                func_8001193C(boss->nodes[7], 0, 0, 0, 0);
                boss->nodes[7] = 0;
                arm = boss->partActors[GLAD_RIGHT_ARM];
                if (arm != 0 && arm->actor.radius > 0.0f) {
                    arm->actor.radius = -arm->actor.radius;
                }
            }
            break;
        case 1:
            if (!(func_800B9750() & 3)) {
                flame[0] = RANDOM_RANGE(-5.0f, 5.0f);
                flame[1] = RANDOM_RANGE(-5.0f, 5.0f);
                flame[2] = RANDOM() * 6.0f + 10.0f;
                mat4TransformPoint(flame, flame, boss->matrix);
                smokeSize = RANDOM() * 3.0f + 6.0;
                func_80064A0C(flame, 0, 0, smokeSize);
                pitch = PITCH(0.5, 1.5, 0.25);
                func_800072C0(0x49, 6, pitch, 32000, 0);
            }
            boss->timer--;
            if (boss->timer <= 0) {
                boss->stage++;
                func_80040478(boss, 10);
                message[0] = MESSAGE_XJET;
                func_800267BC(KIND_PLAYER, message);
                if (boss->home->unk9C != 0) {
                    mort = MESSAGE_MORT;
                    func_80026744(boss->home->unk9C, &mort);
                }
            }
            break;
        case 2:
            if (!(func_800B9750() & 3)) {
                smoke[0] = RANDOM_RANGE(-1.0f, 1.0f);
                smoke[1] = RANDOM_RANGE(-1.0f, 1.0f);
                smoke[2] = RANDOM_RANGE(18.0f, 19.0f);
                mat4TransformPoint(smoke, smoke, boss->matrix);
                smokeSize = RANDOM() * 3.0f + 6.0;
                func_80064A0C(smoke, 0, 0, smokeSize);
                pitch = PITCH(0.5, 1.5, 0.25);
                func_800072C0(0x49, 6, pitch, 32000, 0);
            }
            boss->timer--;
            if (boss->timer <= 0) {
                boss->stage++;
                func_80040478(boss, 10);
            }
            vec3Copy(place, POSITION(boss));
            place[2] += 20.0f;
            boss->unk598++;
            func_800666DC(place, boss->sparks, boss->sparkPlaces, 4, boss->unk598, 0x90, boss, 0x1A);
            break;
        }
        break;
    case 10:
        player = func_800265F0(KIND_PLAYER, 0);
        switch (boss->stage) {
        case 0:
            boss->timer--;
            rest = 16.0f - D_800DF6E8;
            if (D_800DF6E8 > 14.0f) {
                vec3Copy(player->matrix[3], D_800DE850);
                vec3Set(place, 40.0f, -50.0f, 180.0f);
                vec3Copy(camera, player->matrix[3]);
                camera[0] += 10.0f;
                camera[1] -= 10.0f;
                camera[2] += 6.0f;
                vec3Subtract(way, place, camera);
                cameraFraction = rest / 6.0f;
                vec3AddScaled(D_8018F2D0, camera, cameraFraction, way);
                vec3Set(D_8018F2C0, 0.0f, 0.0f, 0.0f);
            } else if (D_800DF6E8 > 12.0f) {
                vec3Set(place, -10.0f, 60.0f, 4.0f);
                mat4TransformPoint(place, place, player->matrix);
                COPY3(D_8018F2D0, place);
                vec3Set(D_8018F2C0, 0.0f, 0.0f, 16.0f);
            }
            D_8018F2B8 = boss->matrix;
            if (D_800DF6E8 <= 0.0f) {
                func_80040478(boss, 0);
            }
            break;
        case 1:
            if (D_800DF6E8 <= 0.0f) {
                if (boss->home->unk9C != 0) {
                    mort = MESSAGE_MORT;
                    func_80026744(boss->home->unk9C, &mort);
                }
                func_80040478(boss, 0);
            }
            break;
        case 2:
            if (D_800DF6E8 <= 0.0f) {
                func_80040478(boss, 0);
            }
            break;
        case 3:
            boss->timer--;
            if (boss->timer <= 0) {
                func_80040478(boss, 4);
            }
            break;
        }
        break;
    default:
        break;
    }
    if (boss->stage == 0 && boss->state != 10 && boss->state != 7 && !IS_DEAD(boss) && D_8018EB10 < 0
        && boss->tasks.reach > centerRadius) {
        PLAY(3);
        func_80040478(boss, 7);
    }
}

#define SHOT_STEPS 22

#define FIRE(offset, length) \
    func_800324B0(step.mats.aim, offset, boss->home->area, 1.0f, 125.0f, length, BY_DIFFICULTY(3, 5, 10), 0x200, (Actor *)boss)

/* Moves 'ATST', lets it shoot and leads the camera when it is beaten. */
void func_8004BAFC(Boss *boss)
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

    func_800105F8(boss->turret, &step.pose);
    vec3Copy(angles, step.pose.angles);
    if (boss->state == 3 || boss->state == 4) {
        place[0] = boss->turret[3][0];
        place[1] = boss->turret[3][1];
        place[2] = boss->turret[3][2];
        func_800666DC(place, boss->sparks, boss->sparkPlaces, 4, boss->timer, 0x90, boss, 0x1A);
    }
    if (IS_DEAD(boss)) {
        return;
    }
    if (boss->state != 11 && boss->state != 1) {
        if (boss->state != 14 && !IS_DEAD(boss)) {
            func_8003FB4C(boss);
        }
        boss->shots.time -= D_80190068;
        if (boss->shots.time <= 0 && boss->state != 14 && boss->state != 10) {
            boss->shots.step++;
            if (boss->shots.step >= SHOT_STEPS) {
                boss->shots.step = 0;
            }
            if (DIFFICULTY == 0) {
                boss->shots.time = D_800DE4C4[0][boss->shots.step];
            } else {
                boss->shots.time = D_800DE4C4[DIFFICULTY - 1][boss->shots.step];
            }
            if (boss->aim.flatFacing > 0 && SEES(boss, KIND_BOX)) {
                mat4Copy(step.mats.aim, boss->parts[7]);
                if (RANDOM() > 0.6) {
                    func_8000743C(0xB, 4, 0.25f, 20000, step.mats.aim[3], 0);
                    FIRE(D_800DE3C4[2][3], 2.0f);
                    FIRE(D_800DE3C4[3][3], 2.0f);
                }
                func_8000743C(0xB, 4, 0.25f, 20000, step.mats.aim[3], 0);
                func_800105F8(step.mats.aim, &step.pose);
                step.pose.angles[0] += RANDOM_SIGNED() * BY_DIFFICULTY(3.0f, 2.0f, 1.0f);
                step.pose.angles[1] += RANDOM_SIGNED() * BY_DIFFICULTY(3.0f, 2.0f, 1.0f);
                step.pose.position[0] = step.mats.aim[3][0];
                step.pose.position[1] = step.mats.aim[3][1];
                step.pose.position[2] = step.mats.aim[3][2];
                func_80010B54(step.mats.aim, &step.pose);
                mat4Copy(step.mats.gun, step.mats.aim);
                FIRE(D_800DE3C4[0][3], 10.0f);
                FIRE(D_800DE3C4[1][3], 10.0f);
                mat4PostMultiply(step.mats.aim, D_800DE3C4[0]);
                func_800649A8(step.mats.aim[3], 0, 0, 0.2f, 0.1f);
                mat4PostMultiply(step.mats.gun, D_800DE3C4[1]);
                func_800649A8(step.mats.gun[3], 0, 0, 0.2f, 0.1f);
            }
        }
        if (func_80026684(KIND_BOSS) == 1 && !IS_DEAD(boss)) {
            player = func_800265F0(KIND_PLAYER, 0);
            if (player != 0 && D_800DF6E8 > 0.0) {
                boss->shots.time = 5.0 - DIFFICULTY;
                vec3Set(near, -262.0f, -301.0f, 3.0f);
                vec3Set(far, -263.0f, -380.0f, 18.0f);
                way[0] = far[0] - near[0];
                way[1] = far[1] - near[1];
                way[2] = far[2] - near[2];
                time = 14.9 - D_800DF6E8;
                if (time < 6.0) {
                    part = D_800DF6E8 + 6.0 - 14.9;
                    if (part < 0.0) {
                        part = 0.0f;
                    }
                    part = part / 6.0;
                    part = part * part;
                    part = 1.0 - part;
                    part = part * part;
                    D_8018F2B8 = player->matrix;
                    vec3Set(D_8018F2C0, 0.0f, 0.0f, 3.0f);
                    vec3AddScaled(place, near, part, way);
                    D_8018F2D0[0] = place[0];
                    D_8018F2D0[1] = place[1];
                    D_8018F2D0[2] = place[2];
                    func_80069F98(0, place, 40.0f, 1);
                } else if (time < 8.0f) {
                    /* the camera stays */
                } else if (time < 14.0) {
                    D_8018F2B8 = boss->matrix;
                    vec3Set(D_8018F2C0, 0.0f, 0.0f, 16.0f);
                    vec3Set(D_8018F2D0, -262.0f, -304.0f, 2.0f);
                    D_8018F2B8 = boss->matrix;
                    vec3Set(D_8018F2C0, 0.0f, 0.0f, 16.0f);
                    vec3AddScaled(place, far, -(time - 8.0f) / 6.0f, way);
                    D_8018F2D0[0] = place[0];
                    D_8018F2D0[1] = place[1];
                    D_8018F2D0[2] = place[2];
                    func_80069F98(0, place, 40.0f, 1);
                }
            }
        }
        func_800105F8(boss->turret, &step.pose);
    }
}

#undef PLAY
#define PLAY(id) func_80018D24(id, 1, &boss->action, &boss->motion, D_800DF4E8)

#define SHOT_STEPS_IG88 9

/*
 * Moves 'IG88' and lets it shoot with one of its two guns.
 * guess: the names from lift to maxTurn except tasks, and those from stride to heading. The instructions are the same
 * without them, but the original keeps eleven words between before and angle and three below angle. The values are used,
 * which one is where is not proven. height, part and i lie as in the function of 'boba' below.
 */
void func_8004C418(Boss *boss)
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

    func_800105F8(boss->matrix, &boss->pose);
    vec3Copy(before, POSITION(boss));
    mat4Copy(step.mats.aim, boss->matrix);
    lift = 4.0f;
    step.mats.aim[3][2] += lift;
    func_8003DB00(boss, step.mats.aim);
    step.mats.aim[3][2] -= lift;
    func_800105F8(step.mats.aim, &step.pose);
    step.pose.angles[1] = 0.0f;
    if (boss->state == 5) {
        func_80010B54(boss->matrix, &step.pose);
    }
    SUBTRACT3(way, tasks->goal, POSITION(boss));
    switch (boss->state) {
    case 5:
        if (boss->timer > 30) {
            func_8000743C(0x7A, 5, 0.5f, 22000, POSITION(boss), 1);
        }
        func_800105F8(boss->matrix, &boss->pose);
        boss->pose.angles[1] = 0.0f;
        func_80010B54(boss->matrix, &boss->pose);
        if (boss->shots.gun != 2) {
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
        case 0:
            if (boss->aim.flatFacing > minFacing) {
                boss->shots.time -= D_80190068;
                if (boss->shots.time <= 0.0f) {
                    boss->shots.step++;
                    if (boss->shots.step >= SHOT_STEPS_IG88) {
                        boss->shots.step = 0;
                    }
                    boss->shots.time = D_800DF6B0[boss->shots.step];
                    if (CLIP_ENDS(boss->motion.current)) {
                        func_80010F10(step.mats.aim);
                        vec3Copy(step.mats.aim[3], D_800DF698);
                        mat4PostMultiply(step.mats.aim, boss->matrix);
                        func_8003DB00(boss, step.mats.aim);
                        vec3Set(D_800DF6D4, 0.0f, 0.0f, 0.0f);
                        func_8003DDFC(step.mats.aim, D_800DF6D4, boss->home->area, 2.0f, 150.0f, 3.0f,
                                      BY_DIFFICULTY(6, 9, 15), 0x200, (Actor *)boss);
                        muzzle = step.mats.aim[3];
                        func_800649A8(muzzle, 0, 0, 0.2f, 0.2f);
                        func_8000743C(0xB, 4, pitch, 18000, muzzle, 0);
                    }
                }
            }
            break;
        case 1:
            if (boss->aim.flatFacing > minFacing && CLIP_ENDS(boss->motion.current)) {
                func_80010F10(step.mats.aim);
                vec3Copy(step.mats.aim[3], D_800DF6A4);
                mat4PostMultiply(step.mats.aim, boss->matrix);
                func_8003DB00(boss, step.mats.aim);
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
                func_8000743C(0x12, 4, pitch, 28000, muzzle, 1);
                func_80064ED4(DIFFICULTY + 22, muzzle, 0, direction, 0x200, boss->area, boss);
            }
            break;
        }
        break;
    case 9:
        /* guess: 0.2 and not 0.2f, the original does not share it with the scale in state 5 */
        func_8000743C(0x1E, 5, 0.2, 32000, POSITION(boss), 1);
        boss->timer--;
        if (boss->timer > 0) {
            break;
        }
        func_800105F8(boss->matrix, &boss->pose);
        boss->pose.angles[1] = 0.0f;
        func_80010B54(boss->matrix, &boss->pose);
        func_8003DFF4(boss);
        break;
    case 13:
        func_800105F8(boss->matrix, &boss->pose);
        boss->pose.angles[1] = 0.0f;
        func_80010B54(boss->matrix, &boss->pose);
        func_8003DFF4(boss);
        break;
    case 0:
    case 16:
        floor = boss->minZ;
        if (boss->matrix[3][2] < floor) {
            boss->matrix[3][2] = floor;
        } else {
            snapDistance = 8.5f;
            func_8003E850(POSITION(boss), &boss->drop, snapDistance);
        }
        vec3Copy(D_8018EB28, tasks->toGoal);
        D_8018EB28[2] = 0.0f;
        vec3Normalize(D_8018EB28);
        angle = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]);
        func_800105F8(boss->matrix, &boss->pose);
        turn = angle - boss->pose.angles[0];
        WRAP_ANGLE(turn)
        if (tasks->reach < tasks->goalDistance) {
            maxTurn = 12.0f;
            if (ABS(turn) > maxTurn) {
                func_80040478(boss, 5);
            }
        } else {
            boss->pose.angles[0] = angle;
            func_80010B54(boss->matrix, &boss->pose);
            stride = boss->jumpSpeed * D_80190068;
            if (stride >= 1.0f) {
                stride = 0.9f;
            }
            heading = boss->matrix[1];
            vec3AddScaled(POSITION(boss), POSITION(boss), stride, heading);
        }
        func_80004B40((PointRay *)tasks->goal, POSITION(boss));
        break;
    case 10:
        boss->shots.pause += D_80190068;
        clip = boss->motion.current;
        if (CLIP_ENDS(clip)) {
            PLAY(1);
        }
        break;
    default:
        break;
    }
    func_80004B40((PointRay *)tasks->goal, POSITION(boss));
    if (boss->state != 13 && boss->state != 9) {
        if (tasks->goalDistance >= tasks->unkEC) {
            if (tasks->goal[2] - boss->matrix[3][2] >= tasks->goalDistance) {
                vec3Copy(POSITION(boss), tasks->goal);
                vec3Copy(boss->pose.position, tasks->goal);
            }
        } else if (DISTANCE(boss->matrix[3][2], D_8018EB18[2]) > 8.5) {
            boss->matrix[3][2] = D_8018EB18[2];
            boss->pose.position[2] = D_8018EB18[2];
        }
    }
}

#define SHOT_STEPS_BOBA 9
#define ACTION_WALK 1           /* guess: name */
#define ACTION_FLY 4            /* guess: name */

/* One shot of the hand gun of 'boba', offset is where the gun is. */
#define SHOOT(offset) \
    func_80010F10(step.mats.aim); \
    vec3Copy(step.mats.aim[3], offset); \
    SHOOT_FROM(step.mats.aim)

#define SHOOT_FROM(m) \
    mat4PostMultiply(m, boss->matrix); \
    func_8003DB00(boss, m); \
    vec3Set(D_800DF6D4, 0.0f, 0.0f, 0.0f); \
    func_8003DDFC(m, D_800DF6D4, boss->home->area, 2.0f, 150.0f, 3.0f, BY_DIFFICULTY(3, 5, 9), 0x200, \
                  (Actor *)boss); \
    func_800649A8(m[3], 0, 0, 1.0f, 0.2f); \
    func_8000743C(0xB, 4, 0.25f, 18000, m[3], 0);

#define NEXT_SHOT_TIME(boss) \
    boss->shots.step++; \
    if (boss->shots.step >= SHOT_STEPS_BOBA) { \
        boss->shots.step = 0; \
    } \
    boss->shots.time = D_800DF3D4[boss->shots.step];

#define SHOOT_AT_TIMES(boss) \
    boss->shots.time -= D_80190068; \
    if (boss->shots.time <= 0.0f) { \
        NEXT_SHOT_TIME(boss) \
        boss->shots.gun = 0; \
        SHOOT(D_800DF404) \
    }

#define STAND_UPRIGHT(boss) \
    func_800105F8(boss->matrix, &boss->pose); \
    boss->pose.angles[1] = 0.0f; \
    func_80010B54(boss->matrix, &boss->pose);

void func_8007CA0C(Actor *actor, int kind, const Vec3 from, const Vec3 to, const Vec3 fromTarget,
                   const Vec3 toTarget);

/* Moves 'boba', lets it smoke when it is hurt, shoots with its three guns and places the camera. */
void func_8004CDC0(Boss *boss)
{
    BossStep step;
    Vec3 direction;
    Vec3 place;
    Vec3 toGoal;
    float height;
    float part;
    int i;
    Vec3 way;
    /* guess: across, along, lift, chance and density. Five words of the original's frame show no other trace than their place. */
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

    func_800105F8(boss->matrix, &boss->pose);
    mat4Copy(step.mats.aim, boss->matrix);
    step.mats.aim[3][2] += 4.0f;
    func_8003DB00(boss, step.mats.aim);
    step.mats.aim[3][2] -= 4.0f;
    func_800105F8(step.mats.aim, &step.pose);
    if (boss->action.index != ACTION_FLY || D_8018EB48 != 0) {
        step.pose.angles[1] = 0.0f;
    }
    if (step.pose.angles[1] > 30.0f) {
        step.pose.angles[1] = 30.0f;
    }
    if (step.pose.angles[1] < -30.0f) {
        step.pose.angles[1] = -30.0f;
    }
    func_80010B54(boss->matrix, &step.pose);
    SUBTRACT3(toGoal, tasks->goal, POSITION(boss));
    if (D_800DDCF4 >= 15 && boss->health < MAX_HEALTH * 0.5) {
        ratio = boss->health <= 0.0f ? 0.0f : boss->health / MAX_HEALTH;
        chance = RANDOM();
        if (chance >= ratio) {
            alpha = 0.75f - ratio;
            if (ratio > 0.75f) {
                alpha = 0.0f;
            }
            func_80010F10(step.mats.aim);
            across = RANDOM_RANGE(-0.5, 0.5);
            step.mats.aim[3][0] = across;
            along = RANDOM_RANGE(-0.5, 0.5);
            step.mats.aim[3][1] = along;
            lift = RANDOM_RANGE(3.0f, 5.0f);
            step.mats.aim[3][2] = lift;
            mat4PostMultiply(step.mats.aim, boss->matrix);
            if (boss->health < MAX_HEALTH * 0.25 && RANDOM() > 0.7 && boss->state != 2) {
                func_80064ED4(0x12, step.mats.aim[3], D_800DF6D4, D_800DF6D4, 0x10, 0, boss);
            } else {
                grey = ratio * 10.0f;
                density = 255.0f * alpha;
                func_80064C40(step.mats.aim[3], step.mats.aim[1], 0, RANDOM_RANGE(2.0f, 3.0f), RANDOM_RANGE(2.0, 3.0), grey, grey,
                              grey, density);
            }
        }
    }
    switch (boss->state) {
    case 10:
        if (tasks->goalDistance < tasks->reach && boss->timer <= 0 && boss->jumpSpeed > 0.0f
            && tasks->unkEC > 0.1) {
            vec3AddScaled(POSITION(boss), POSITION(boss), boss->jumpSpeed / tasks->reach * D_80190068,
                          toGoal);
        }
        break;
    case 9:
        if (boss->action.index == ACTION_WALK) {
            break;
        }
        STAND_UPRIGHT(boss)
        func_8003DFF4(boss);
        if (boss->aim.flatFacing > 0.5f && boss->action.index == ACTION_FLY) {
            SHOOT_AT_TIMES(boss)
        }
        break;
    case 13:
        func_8003DFF4(boss);
        if (boss->aim.flatFacing > 0.5f && boss->action.index == ACTION_FLY) {
            SHOOT_AT_TIMES(boss)
        }
        break;
    case 12:
        if (boss->aim.flatFacing > 0.5f) {
            SHOOT_AT_TIMES(boss)
        }
        break;
    case 0:
        STAND_UPRIGHT(boss)
        break;
    case 8:
        func_800105F8(boss->matrix, &boss->pose);
        if (tasks->goalDistance >= tasks->reach) {
            vec3Copy(boss->pose.position, tasks->goal);
        }
        boss->pose.angles[1] = 0.0f;
        func_80010B54(boss->matrix, &boss->pose);
        break;
    case 5:
        STAND_UPRIGHT(boss)
        if (boss->shots.gun != 2) {
            height = boss->matrix[3][2] - boss->aim.target->matrix[3][2];
            if (height < -50.0f || height > 50.0f) {
                break;
            }
        }
        switch (boss->shots.gun) {
        case 0:
            if (boss->aim.flatFacing > 0.5f) {
                boss->shots.time -= D_80190068;
                if (boss->shots.time <= 0.0f) {
                    NEXT_SHOT_TIME(boss)
                    if (CLIP_ENDS(boss->motion.current)) {
                        func_80010F10(step.mats.aim);
                        if (boss->drop < 2.5) {
                            vec3Copy(step.mats.aim[3], D_800DF3F8);
                        } else {
                            vec3Copy(step.mats.aim[3], D_800DF404);
                        }
                        SHOOT_FROM(step.mats.aim)
                    }
                }
            }
            break;
        case 1:
            if (boss->aim.flatFacing > 0.5f && CLIP_ENDS(boss->motion.current)) {
                func_80010F10(step.mats.aim);
                vec3Copy(step.mats.aim[3], D_800DF410);
                mat4PostMultiply(step.mats.aim, boss->matrix);
                func_8003DB00(boss, step.mats.aim);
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
                func_800072C0(0x2A, 4, 0.05f, 22000, 1);
                func_80064ED4(DIFFICULTY + 19, place, 0, direction, 0x80, boss->area, boss);
            }
            break;
        case 2:
            if (boss->motion.current->time > 12.0f) {
                func_80010F10(step.mats.aim);
                vec3Copy(step.mats.aim[3], D_800DF41C);
                mat4PostMultiply(step.mats.aim, boss->matrix);
                func_800049E0(&boss->aim, step.mats.aim);
                func_8003DB00(boss, step.mats.aim);
                func_800105F8(boss->matrix, &boss->pose);
                angle = RANDOM_SIGNED() * 5.0f + 15.0f;
                height = boss->aim.target->matrix[3][2] - step.mats.aim[3][2];
                if (height > 20.0f) {
                    angle += 10.0f;
                }
                if (height < -20.0f) {
                    angle = 5.0f;
                }
                if (D_800DF6E8 > 0.0f) {
                    func_80010AF8(step.mats.gun, boss->pose.angles[0], 15.0f, 0.0f);
                } else {
                    func_80010AF8(step.mats.gun, boss->pose.angles[0] + RANDOM_SIGNED() * 20.0f, angle, 0.0f);
                }
                vec3Copy(step.mats.gun[3], step.mats.aim[3]);
                vec3Set(D_800DF6D4, 0.0f, 0.0f, 0.0f);
                func_8007ED74(step.mats.gun, D_800DF6D4, DIFFICULTY * 10 + 20, 3.0f, 5, boss);
                boss->shots.gun = -1;
            }
            break;
        }
        break;
    case 3:
        func_8003DFF4(boss);
        break;
    default:
        break;
    }
    target = boss->aim.target;
    if (boss->health > 1.0f) {
        if (D_800DF6E8 > 13.0) {
            vec3Copy(toGoal, target->matrix[3]);
            toGoal[2] += 10.0f;
            vec3Set(way, -137.0f, 265.0f, 637.0f);
            vec3Subtract(way, way, toGoal);
            vec3AddScaled(D_8018F2D0, toGoal, (16.0 - D_800DF6E8) / 3.0, way);
        } else if (D_800DF6E8 > 9.0) {
            COPY3(D_8018F2D0, POSITION(boss));
            D_8018F2D0[0] += 5.0f;
            D_8018F2D0[1] += 5.0f;
            D_8018F2D0[2] += 2.0f;
            vec3Set(D_8018F2D0, -167.0f, 277.0f, 520.0f);
        } else if (D_800DF6E8 < 7.0) {
            if (D_8018F2D0[0] != -191.0f) {
                vec3Set(toGoal, -191.0f, 317.0f, 599.0f);
                func_8007CA0C(target, 11, toGoal, toGoal, target->matrix[3], target->matrix[3]);
                func_8007CA98((Human *)target, 11, D_800DF6E8, 0.1f);
            }
        }
    } else if (boss->state == 3 || boss->state == 11) {
        if (D_800DF6E8 < D_8018EB4C / 2 && target != 0) {
            D_8018F2B8 = boss->matrix;
            vec3Set(D_8018F2C0, 0.0f, 0.0f, 5.0f);
            COPY3(D_8018F2D0, tasks->goal);
            D_8018F2DC = boss;
            COPY3(D_8018F2E0, ((Boss *)target)->pose.position);
            D_8018F2EC = ((Boss *)target)->pose.angles[0];
        }
    }
}

#define SHOT_STEPS_SLAV 9

/* unk444 of Boss: one set of angles for each part */

#define FIRST_LAMP 7            /* guess: three nodes that move with the parts 4 to 6 */
#define LAST_LAMP 9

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

/* camera.c */
void func_8000A204(Mat4 out);

/* aim.c */
float func_8000511C(const Vec3 origin, const Vec3 forward, const Vec3 side, const Vec3 normal,
                    const Vec3 point);

/*
 * Moves 'slav', turns its guns to the target and lets it shoot with both.
 * guess: the names from tilt to seen. The instructions are the same without them, but the original keeps seven more
 * words below y, and seven values of this routine can have a name without a change.
 */
void func_8004E2DC(Boss *boss)
{
    BossStep step;
    Vec3 turn;
    Vec3 before;
    float angle;
    float width;
    float height;
    float depth;
    float facing;
    Mat4 camera;
    int i;
    float x;
    float y;
    float tilt;                 /* of the gun, from the level */
    float elevation;            /* of the other three parts */
    float across;               /* scale of the lamps */
    float along;
    int part;                   /* that a lamp moves with */
    float cosine;               /* of the angle to the target */
    int seen;

    if (boss->state == 1) {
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
    func_800105F8(boss->matrix, &boss->pose);
    vec3Copy(before, boss->pose.angles);
    func_80010B54(step.mats.aim, &boss->pose);
    if (boss->state != 15 && !IS_DEAD(boss)) {
        if (boss->state != 0) {
            func_8003DB00(boss, step.mats.aim);
            func_800105F8(step.mats.aim, &step.pose);
            vec3Subtract(turn, step.pose.angles, before);
            while (turn[0] < -180.0f) {
                turn[0] += 360.0f;
            }
            while (turn[0] > 180.0f) {
                turn[0] -= 360.0f;
            }
            vec3AddScaled(step.pose.angles, before, 0.5f, turn);
            func_80010B54(boss->matrix, &step.pose);
            WRAP_ANGLE_ONCE(boss->pose.angles[0])
            func_80010B54(boss->matrix, &boss->pose);
        } else {
            if (boss->aim.flatFacing > 0.99939) {
                D_800DF6EC = 0;
            } else {
                D_800DF6EC++;
            }
            func_8003DB00(boss, step.mats.aim);
            func_800105F8(step.mats.aim, &step.pose);
            if (D_800DF6EC >= BY_DIFFICULTY(15, 10, 5)) {
                NEAR_ANGLE_BELOW(step.pose.angles[0], before[0], 180.0f, 360.0f)
                NEAR_ANGLE_ABOVE(step.pose.angles[0], before[0], 180.0f, 360.0f)
                vec3Subtract(turn, step.pose.angles, before);
                vec3AddScaled(step.pose.angles, before, 0.5f, turn);
                func_80010B54(boss->matrix, &step.pose);
                func_800105F8(boss->matrix, &boss->pose);
                WRAP_ANGLE_ONCE(boss->pose.angles[0])
                func_80010B54(boss->matrix, &boss->pose);
            }
        }
    }
    func_800105F8(boss->matrix, &step.pose);
    if (boss->state != 10 && boss->state != 9 && !IS_DEAD(boss) && boss->state != 15) {
        /* guess: 20 and 20.0f. The original keeps the constants of the two tests apart. */
        if (step.pose.angles[1] > 20) {
            step.pose.angles[1] = 20;
        }
        if (step.pose.angles[1] < 20.0f) {
            step.pose.angles[1] = 20.0f;
        }
        LIMIT_CHANGE(step.pose.angles[1], D_800DF6F0, 5.0 * D_80190068)
        NEAR_ANGLE_ABOVE(step.pose.angles[0], D_800DF6F4, 180.0, 360.0)
        NEAR_ANGLE_BELOW(step.pose.angles[0], D_800DF6F4, 180.0, 360.0)
        LIMIT_CHANGE(step.pose.angles[0], D_800DF6F4, (20.0f + 5.0f * (DIFFICULTY - 1)) * D_80190068)
        LIMIT_CHANGE(step.pose.position[2], D_800DF6F8, 4.0 * D_80190068)
        D_800DF6F4 = step.pose.angles[0];
        D_800DF6F0 = step.pose.angles[1];
        D_800DF6F8 = step.pose.position[2];
    } else {
        D_800DF6F4 = step.pose.angles[0];
        D_800DF6F0 = step.pose.angles[1];
        D_800DF6F8 = step.pose.position[2];
    }
    func_80010B54(boss->matrix, &step.pose);
    func_800105F8(boss->matrix, &boss->pose);
    WRAP_ANGLE_ONCE(boss->pose.angles[0])
    func_80010B54(boss->matrix, &boss->pose);
    D_800DF6F4 = boss->pose.angles[0];
    if (boss->aim.target != 0 && !IS_DEAD(boss)) {
        func_80010F10(step.mats.gun);
        vec3Set(step.mats.gun[3], 0.0f, 5.0f, -20.0f);
        mat4PostMultiply(step.mats.gun, boss->matrix);
        vec3Copy(turn, boss->aim.target->matrix[3]);
        turn[2] += boss->aim.target->bottom + (boss->aim.target->top - boss->aim.target->bottom) / 2;
        angle = func_8000511C(step.mats.gun[3], step.mats.gun[2], step.mats.gun[1], boss->matrix[0], turn);
        tilt = angle - 90.0f;
        boss->partAngles[0][1] = step.pose.angles[1] + tilt;
        mat4Copy(step.mats.aim, boss->matrix);
        func_800105F8(step.mats.aim, &step.pose);
        boss->partAngles[0][1] -= step.pose.angles[1] - 180.0f;
        boss->partAngles[0][0] = 0.0f;
        boss->partAngles[0][2] = 0.0f;
        elevation = 90.0f - step.pose.angles[1];
        boss->partAngles[3][1] = 0.0f;
        boss->partAngles[1][1] = elevation;
        boss->partAngles[2][1] = elevation;
    }
    func_80010AF8(step.mats.aim, boss->partAngles[0][0], boss->partAngles[0][1], boss->partAngles[0][2]);
    vec3Set(step.mats.aim[3], 0.0f, 5.0f, -20.0f);
    mat4Copy(boss->parts[0], step.mats.aim);
    switch (boss->state) {
    case 0:
        cosine = boss->aim.flatFacing;
        if (ABS(cosine) > 0.866f || cosine + 1.0f > 0.866f) {
            boss->shots.time -= D_80190068;
            if (boss->shots.time <= 0.0f) {
                boss->shots.step++;
                if (boss->shots.step >= SHOT_STEPS_SLAV) {
                    boss->shots.step = 0;
                }
                boss->shots.time = D_800DE3A0[boss->shots.step];
                seen = SEES_PLAYER(boss);
                if (seen && boss->aim.distance < 100.0f && D_800DF6E8 <= 0.0f) {
                    mat4PostMultiply(step.mats.aim, boss->matrix);
                    func_8003DDFC(step.mats.aim, D_800DE320[3], boss->home->area, 1.0f, 150.0f, 10.0f,
                                  BY_DIFFICULTY(5, 9, 15), 0x200, (Actor *)boss);
                    func_8003DDFC(step.mats.aim, D_800DE360[3], boss->home->area, 1.0f, 150.0f, 10.0f,
                                  BY_DIFFICULTY(5, 9, 15), 0x200, (Actor *)boss);
                    mat4Copy(step.mats.gun, step.mats.aim);
                    mat4PreMultiply(step.mats.aim, D_800DE320);
                    func_800649A8(step.mats.aim[3], 0, 0, 1.0f, 0.2f);
                    mat4PreMultiply(step.mats.gun, D_800DE360);
                    func_800649A8(step.mats.gun[3], 0, 0, 1.0f, 0.2f);
                    func_8000743C(0xB, 4, 0.25f, 18000, step.mats.aim[3], 0);
                }
            }
        }
        break;
    case 9:
        break;
    }
    func_80010AF8(step.mats.aim, boss->partAngles[1][0], boss->partAngles[1][1], boss->partAngles[1][2]);
    vec3Set(step.mats.aim[3], 0.0f, -1.0f, 0.0f);
    mat4Copy(boss->parts[1], step.mats.aim);
    func_80010AF8(step.mats.aim, boss->partAngles[2][0], boss->partAngles[2][1], boss->partAngles[2][2]);
    vec3Set(step.mats.aim[3], -0.0f, -1.0f, 0.0f);
    mat4Copy(boss->parts[2], step.mats.aim);
    func_80010AF8(step.mats.aim, boss->partAngles[3][0], boss->partAngles[3][1], boss->partAngles[3][2]);
    mat4Copy(boss->parts[3], step.mats.aim);
    width = 1.0f;
    height = 1.01f;
    depth = 1;                  /* guess: not 1.0f, the original loads the two ones separately */
    func_8000A204(camera);
    facing = boss->matrix[1][0] * camera[1][0] + boss->matrix[1][1] * camera[1][1]
             + boss->matrix[1][2] * camera[1][2];
    if (facing < 0.6) {
        height = facing = 0.01f;
    }
    facing = facing * facing;
    across = width * facing;
    along = depth * facing;
    func_80010BBC(step.mats.stretch, across, height, along);
    for (i = FIRST_LAMP; i <= LAST_LAMP; i++) {
        part = i - 3;
        mat4Copy(step.mats.gun, boss->parts[part]);
        func_80010F10(step.mats.aim);
        step.mats.aim[3][1] -= 0.5;
        mat4PostMultiply(step.mats.gun, step.mats.aim);
        mat4Copy(boss->parts[i], step.mats.gun);
        mat4PostMultiply(step.mats.gun, boss->matrix);
        mat4Copy(boss->parts[i], step.mats.gun);
        if (boss->nodes[i] != 0) {
            func_80011378(boss->nodes[i], step.mats.gun);
        }
    }
    if (!IS_DEAD(boss)) {
        for (i = FIRST_LAMP; i <= LAST_LAMP; i++) {
            if (boss->nodes[i] != 0) {
                func_8001193C(boss->nodes[i], 0, 0xFFFF, 0, 0);
            }
        }
    } else {
        for (i = FIRST_LAMP; i <= LAST_LAMP; i++) {
            if (boss->nodes[i] != 0) {
                func_8001193C(boss->nodes[i], 0, 0, 0, 0);
            }
            boss->nodes[i] = 0;
        }
    }
    vec3Copy(boss->heading, boss->matrix[1]);
}

/* Brings an angle back to 0 in steps of 3 degrees. */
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
 * Moves 'load', turns the gun to the target and lets it shoot with one of its two arms.
 * guess: tone and lift. The original keeps a word in both places, the instructions are the same without the names.
 */
void func_8004F084(Boss *boss)
{
    BossStep step;
    float x;
    float y;
    float recoil;
    float pitch;
    float (*body)[4];
    float yaw;
    float tone;                 /* pitch of the engine */
    Vec3 place;
    Vec3 way;
    float lift;                 /* half of the recoil */

    if (IS_DEAD(boss)) {
        return;
    }
    if (boss->state == 11) {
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
    func_80010F10(step.mats.gun);
    if (boss->stage == 0) {
        step.mats.gun[3][0] = -5.3f;
    } else {
        step.mats.gun[3][0] = 5.3f;
    }
    step.mats.gun[3][2] += 5.0f;
    mat4Copy(step.mats.aim, step.mats.gun);
    mat4PostMultiply(step.mats.aim, boss->matrix);
    func_8003DB00(boss, step.mats.aim);
    func_800105F8(step.mats.aim, &step.pose);
    pitch = -step.pose.angles[1];
    yaw = step.pose.angles[0];
    step.pose.angles[1] = 0.0f;
    step.pose.angles[2] = 0.0f;
    step.pose.position[0] = 0.0f;
    step.pose.position[1] = 0.0f;
    step.pose.position[2] = 3.0f;
    step.pose.angles[0] = 0.0f;
    func_80010B54(boss->parts[1], &step.pose);
    func_800105F8(boss->matrix, &step.pose);
    step.pose.angles[0] = yaw;
    func_80010B54(boss->matrix, &step.pose);
    if (boss->state == 5 && boss->parts[0][3][2] != 6.5 && boss->partActors[LOAD_BODY_INDEX] != 0
        && boss->partActors[LOAD_BODY_INDEX]->actor.radius < 0.0f) {
        boss->partActors[LOAD_BODY_INDEX]->actor.radius = -boss->partActors[LOAD_BODY_INDEX]->actor.radius;
    }
    if (boss->state == 0 && boss->parts[0][3][2] == 6.5f && boss->partActors[LOAD_BODY_INDEX] != 0
        && boss->partActors[LOAD_BODY_INDEX]->actor.radius > 0.0f) {
        boss->partActors[LOAD_BODY_INDEX]->actor.radius = -boss->partActors[LOAD_BODY_INDEX]->actor.radius;
    }
    if (D_800DF704 > 0 && !IS_DEAD(boss)) {
        body = boss->parts[0];
        func_800105F8(boss->parts[12], &step.pose);
        func_800049E0(&boss->aim, boss->matrix);
        step.pose.angles[1] = 0.0f;
        if (D_800DF70C > 0.0f) {
            /* guess: 0.25f. The original does not share it with the 0.25 of the sounds below. */
            recoil = (15 - D_800DF704) * D_800DF70C;
            lift = recoil / 2;
            step.pose.position[2] = lift + 2.0;
            body[3][2] = recoil + 6.5;
            func_800072C0(0x7A, 5, (boss->parts[0][3][2] - 5.5) * 0.25f, 24000, 1);
        } else {
            recoil = D_800DF704 * -D_800DF70C;
            lift = recoil / 2;
            step.pose.position[2] = lift + 2.0;
            body[3][2] = recoil + 6.5;
            func_800072C0(0x7A, 5, (boss->parts[0][3][2] - 5.5) * 0.25f, 24000, 1);
        }
        func_80010B54(boss->parts[12], &step.pose);
        D_800DF704--;
    }
    switch (boss->state) {
    case 10:
        boss->shots.pause += D_80190068;
        vec3Copy(place, boss->home->position);
        place[0] -= 10.0f;
        place[1] -= 15.0f;
        place[2] += 3.485f;
        vec3Set(way, 157.0f, 13.0f, 2.0f);
        vec3Subtract(way, way, place);
        vec3AddScaled(D_8018F2D0, place, boss->shots.pause / 6.0f, way);
        break;
    case 5:
        if (boss->stage == 0) {
            mat4Copy(step.mats.aim, boss->parts[7]);
            func_800105F8(step.mats.aim, &step.pose);
            TURN_BACK(boss->unk75C)
            step.pose.angles[1] = boss->unk75C;
            func_80010B54(step.mats.aim, &step.pose);
            mat4Copy(boss->parts[7], step.mats.aim);
            func_8003EDD0(boss, &boss->unk750, &boss->unk590, &boss->unk594, 2, pitch);
        } else {
            mat4Copy(step.mats.aim, boss->parts[2]);
            func_800105F8(step.mats.aim, &step.pose);
            TURN_BACK(boss->unk758)
            step.pose.angles[1] = boss->unk758;
            func_80010B54(step.mats.aim, &step.pose);
            mat4Copy(boss->parts[2], step.mats.aim);
            func_8003EDD0(boss, &boss->unk754, &boss->unk59C, &boss->unk5A0, 7, pitch);
        }
        tone = (RANDOM() * 0.25 + 0.75) * 0.25;
        func_8000743C(0x7B, 6, tone, 24000, POSITION(boss), 1);
        break;
    case 0:
        tone = (RANDOM() * 0.25 + 1.25) * 0.25;
        func_8000743C(0x7B, 6, tone, 24000, POSITION(boss), 1);
        break;
    }
}

/*
 * The boss 'glad', the turret of the last 'ATST' and the choice between the bosses.
 * guess: all names.
 */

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

#define PART_HEAD 8             /* guess: the part with the beam */
#define STEP_ANGLE 6.0f

extern double D_80190078;       /* time of the game */

/* Goes on along row 1 of the matrix. */
#define ADVANCE(boss) \
    vec3AddScaled(POSITION(boss), POSITION(boss), (boss)->jumpSpeed * D_80190068, (boss)->matrix[1])

#define GOAL_DIRECTION(tasks) \
    vec3Copy(D_8018EB28, (tasks)->toGoal); \
    D_8018EB28[2] = 0.0f; \
    vec3Normalize(D_8018EB28)

/* The angle to the goal and how far the boss has to turn. */
#define GOAL_ANGLE(boss, turn) \
    angle = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]); \
    func_800105F8((boss)->matrix, &(boss)->pose); \
    turn = angle - (boss)->pose.angles[0]; \
    if (turn > 180.0f) { \
        turn -= 360; \
    } \
    if (turn < -180.0f) { \
        turn += 360; \
    }

/* Fires at the target from one of the arms. */
#define FIRE_SHOT(boss, from, sound, pitch, kind) \
    vec3Copy(muzzle, from); \
    mat4TransformPoint(muzzle, muzzle, (boss)->matrix); \
    vec3Copy(velocity, (boss)->aim.target->matrix[3]); \
    vec3Subtract(velocity, velocity, muzzle); \
    vec3Normalize(velocity); \
    velocity[0] *= (boss)->aim.distance * 1.25; \
    velocity[1] *= (boss)->aim.distance * 1.25; \
    velocity[2] *= (boss)->aim.distance * 1.25; \
    func_8000743C(sound, 4, pitch, 28000, muzzle, 1); \
    func_80064ED4(DIFFICULTY + (kind), muzzle, 0, velocity, 0x80, (boss)->area, boss)

/* One frame of 'glad': its arms and its movement, by stage. */
/* guess: one integer follows the state names in the object, before smokeTime.
 * A float or two shorts also fit the zero word at 800DF818. */
int D_800DF818 = 0;

void func_8004F858(Boss *boss)
{
    static float smokeTime = 0.0f;    /* guess: time to the next smoke effect */
    BossStep step;
    Vec3 toGoal;
    Vec3 velocity;
    /* guess: left, right, elevation, phase, sight, chance, distance and scatter. The original's frame has eight words at
     * these places and gives no other trace of them. The values are used below, but which one is where is not proven. */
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
    double elapsed;                 /* guess: name */
    float turn;
    float move;
    float z;                        /* first the angle left to turn, then a kept height */
    float distance;
    float scatter;
    TaskList *tasks = &boss->tasks;

    switch (boss->stage) {
    case 0:
    case 1:
    case 2:
        if (boss->state == 10 || IS_DEAD(boss)) {
            break;
        }
        if (boss->stage == 0 && (boss->state == 8 || boss->state == 5) && boss->shots.gun == 0) {
            break;
        }
        func_800105F8(boss->matrix, &boss->pose);
        mat4Copy(step.mats.aim, boss->matrix);
        step.mats.aim[3][2] += 20.0f;
        func_8003DB00(boss, step.mats.aim);
        step.mats.aim[3][2] -= 20.0f;
        func_800105F8(step.mats.aim, &step.pose);
        step.pose.angles[1] = 0.0f;
        if (boss->state != 7) {
            func_80010B54(boss->matrix, &step.pose);
        }
        break;
    }
    if (boss->stage == 1) {
        if (smokeTime >= 0.0) {
            smokeTime -= D_80190068;
        } else {
            smokeTime = 0.04f;
            COPY_ROW(step.mats.aim[0], boss->matrix[0]);
            COPY_ROW(step.mats.aim[1], boss->matrix[1]);
            COPY_ROW(step.mats.aim[2], boss->matrix[2]);
            COPY_ROW(step.mats.aim[3], boss->matrix[3]);
            func_80010F10(step.mats.gun);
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
            func_80010EC0(step.mats.aim, 20.0f, 1.0f, 0, 0.0f, step.mats.aim);
            switch (boss->state) {
            case 0:
            case 7:
                func_80064B50(step.mats.aim[3], step.mats.aim[1], 0, 3.0f, 0.1f, 0xFF, 0x89, 0, 0x40, 1);
                step.mats.aim[3][0] = step.mats.aim[3][0] + step.mats.aim[2][0] * -0.1;
                step.mats.aim[3][1] = step.mats.aim[3][1] + step.mats.aim[2][1] * -0.1;
                step.mats.aim[3][2] = step.mats.aim[3][2] + step.mats.aim[2][2] * -0.1;
                func_80064B50(step.mats.aim[3], step.mats.aim[1], 0, 4.0f, 0.2f, 100, 200, 0xFF, 0x54, 1);
                break;
            case 10:
                break;
            default:
                func_80064B50(step.mats.aim[3], step.mats.aim[1], 0, 3.0f, 0.1f, 0xFF, 0x89, 0, 0x40, 1);
                break;
            }
        }
    }
    toGoal[0] = tasks->goal[0] - boss->matrix[3][0];
    toGoal[1] = tasks->goal[1] - boss->matrix[3][1];
    toGoal[2] = tasks->goal[2] - boss->matrix[3][2];
    switch (boss->state) {
    case 5:
    case 8:
        func_800105F8(boss->parts[PART_HEAD], &step.pose);
        step.pose.angles[1] = -20.0f;
        step.pose.angles[0] = 0.0f;
        func_80010B54(boss->parts[PART_HEAD], &step.pose);
        switch (boss->shots.gun) {
        case 0:
            if (D_8018F2F8 <= 0.0f) {
                if (boss->aim.flatFacing > 0.5f) {
                    boss->shots.time -= D_80190068;
                    if (boss->shots.time <= 0.0f) {
                        NEXT_STEP(boss);
                        boss->shots.time = D_800DE85C[boss->shots.step];
                        if (CLIP_ENDS(boss->motion.current)) {
                            D_8018F2F8 = 4.0f;
                            D_8018F304 = boss->pose.angles[0];
                            chance = RANDOM();
                            if (chance > 0.5) {
                                D_8018F2FC = D_8018F304 + 30.0f;
                                D_8018F300 = -40.0f;
                            } else {
                                D_8018F2FC = D_8018F304 - 30.0f;
                                D_8018F300 = 40.0f;
                            }
                            D_8018F314 = RANDOM_SIGNED() * BY_DIFFICULTY(3.0f, 2.0f, 1.0f);
                            func_80010F10(step.mats.aim);
                            vec3Copy(step.mats.aim[3], D_800DE8BC);
                            mat4PostMultiply(step.mats.aim, boss->matrix);
                            vec3Copy(D_8018F308, step.mats.aim[3]);
                        }
                    }
                }
            } else {
                D_8018F304 = boss->pose.angles[0];
                func_80010F10(step.mats.aim);
                vec3Copy(step.mats.aim[3], D_8018F308);
                vec3Subtract(toGoal, boss->aim.target->matrix[3], D_8018F308);
                if (boss->stage == 2) {
                    toGoal[2] += 4.0;
                }
                vec3Normalize(toGoal);
                func_800105F8(step.mats.aim, &step.pose);
                step.pose.angles[0] = D_8018F2FC;
                elevation = asinDegrees(toGoal[2]);
                tilt = elevation + D_8018F314;
                switch (boss->stage) {
                case 0:
                    if (tilt < -60.0f) {
                        tilt = -60.0f;
                    }
                    break;
                case 1:
                    if (tilt < -60.0f) {
                        tilt = -60.0f;
                    }
                    break;
                case 2:
                    break;
                }
                if (tilt > 60.0f) {
                    tilt = 60.0f;
                }
                step.pose.angles[1] = tilt;
                func_80010B54(step.mats.aim, &step.pose);
                func_800105F8(boss->parts[PART_HEAD], &step.pose);
                step.pose.angles[1] = -20.0f;
                step.pose.angles[0] = 0.0f;
                func_80010B54(boss->parts[PART_HEAD], &step.pose);
                D_8018F2FC += D_8018F300 * D_80190068;
                left = D_8018F304 - 30.0f;
                if (D_8018F2FC < left) {
                    D_8018F2FC = left;
                    D_8018F300 = 40.0f;
                }
                right = D_8018F304 + 30.0f;
                if (D_8018F2FC > right) {
                    D_8018F2FC = right;
                    D_8018F300 = -40.0f;
                }
                D_8018F2F8 -= D_80190068;
                if (D_8018F2F8 <= 0.0f) {
                    boss->timer = 0;
                } else {
                    boss->timer = 10000;
                }
                vec3Set(D_800DF6D4, 0.0f, 0.0f, 0.0f);
                func_800324B0(step.mats.aim, D_800DF6D4, boss->home->area, 0.01f, 0.0f, 150.0f, BY_DIFFICULTY(1, 3, 5),
                              0x210, (Actor *)boss);
                func_800072C0(0x17, 5, 0.25f, 32000, 1);
            }
            break;
        case 1:
            if (boss->aim.flatFacing > 0.5f && CLIP_ENDS(boss->motion.current)) {
                boss->shots.time -= D_80190068;
                if (boss->shots.time <= 0.0f) {
                    NEXT_STEP(boss);
                    boss->shots.time = D_800DE880[boss->shots.step];
                }
                if (boss->shots.step & 1) {
                    FIRE_SHOT(boss, D_800DE8A4, 0x2A, 0.05f, 0x13);
                } else {
                    FIRE_SHOT(boss, D_800DE8B0, 0x2A, 0.05f, 0x13);
                }
            }
            break;
        case 2:
            boss->shots.time -= D_80190068;
            if (boss->shots.time <= 0.0f) {
                NEXT_STEP(boss);
                if (CLIP_ENDS(boss->motion.current)) {
                    boss->shots.time = D_800DE85C[boss->shots.step];
                    vec3Copy(muzzle, D_800DE8A4);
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
                    func_80010AF8(step.mats.gun, boss->pose.angles[0] + RANDOM_SIGNED() * 20.0f, tilt, 0.0f);
                    vec3Copy(step.mats.gun[3], muzzle);
                    vec3Set(D_800DF6D4, 0.0f, 0.0f, 0.0f);
                    func_8007ED74(step.mats.gun, D_800DF6D4, DIFFICULTY * 10 + 20, 3.0f, 5, boss);
                    vec3Copy(muzzle, D_800DE8B0);
                    mat4TransformPoint(muzzle, muzzle, boss->matrix);
                    func_80010AF8(step.mats.gun, boss->pose.angles[0] + RANDOM_SIGNED() * 20.0f, tilt, 0.0f);
                    vec3Copy(step.mats.gun[3], muzzle);
                    vec3Set(D_800DF6D4, 0.0f, 0.0f, 0.0f);
                    func_8007ED74(step.mats.gun, D_800DF6D4, DIFFICULTY * 10 + 20, 3.0f, 5, boss);
                }
            }
            break;
        case 3:
            if (boss->aim.flatFacing > 0.5f && CLIP_ENDS(boss->motion.current)) {
                boss->shots.time -= D_80190068;
                if (boss->shots.time <= 0.0f) {
                    NEXT_STEP(boss);
                    boss->shots.time = D_800DE85C[boss->shots.step];
                    if (boss->shots.step & 1) {
                        FIRE_SHOT(boss, D_800DE8A4, 0x12, 0.25f, 0x22);
                    } else {
                        FIRE_SHOT(boss, D_800DE8B0, 0x12, 0.25f, 0x22);
                    }
                }
            }
            break;
        }
        break;
    case 0:
        switch (boss->stage) {
        case 0:
            if (!IS_DEAD(boss) & (boss->jumpSpeed > 0.0f)) {
                ADVANCE(boss);
            }
            break;
        case 1:
            do {
                if (tasks->goalDistance < tasks->unkEC) {
                    GOAL_DIRECTION(tasks);
                    cross = D_8018EB28[0] * boss->matrix[1][1] - D_8018EB28[1] * boss->matrix[1][0];
                    angle = atan2Degrees(-D_8018EB28[0], D_8018EB28[1]);
                    func_800105F8(boss->matrix, &boss->pose);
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
                    if (tasks->unkEC < tasks->goalDistance) {
                        break;
                    }
                    func_80010B54(boss->matrix, &boss->pose);
                    move = boss->jumpSpeed * D_80190068;
                    if (move >= 1.0f) {
                        move = 0.9f;
                    }
                    vec3Copy(old, POSITION(boss));
                    vec3AddScaled(POSITION(boss), POSITION(boss), move, boss->matrix[1]);
                    if (D_8018EB0C > 63.0f && D_8018EB10 < 0.0f) {
                        vec3Subtract(toGoal, POSITION(boss), D_800DE850);
                        toGoal[2] = 0.0f;
                        vec3Normalize(toGoal);
                        z = boss->matrix[3][2];
                        vec3AddScaled(POSITION(boss), D_800DE850, 63.0f, toGoal);
                        boss->matrix[3][2] = z;
                    }
                    vec3Subtract(toGoal, tasks->goal, D_800DE850);
                    toGoal[2] = 0.0f;
                    distance = vec3Length(toGoal);
                    if (distance >= 63.0f) {
                        vec3Normalize(toGoal);
                        z = tasks->goal[2];
                        vec3AddScaled(tasks->goal, D_800DE850, 61.0f, toGoal);
                        tasks->goal[2] = z;
                    }
                    break;
                }
            } while (0);
            func_80004B40((PointRay *)tasks->goal, POSITION(boss));
            break;
        case 2:
            GOAL_DIRECTION(tasks);
            GOAL_ANGLE(boss, z);
            if (tasks->unkEC < tasks->goalDistance) {
                if (ABS(z) > 18.0f) {
                    func_80040478(boss, 7);
                }
            } else {
                boss->pose.angles[0] = angle;
                func_80010B54(boss->matrix, &boss->pose);
                move = boss->jumpSpeed * D_80190068;
                if (move >= 1.0f) {
                    move = 0.9f;
                }
                vec3AddScaled(POSITION(boss), POSITION(boss), move, boss->matrix[1]);
            }
            func_80004B40((PointRay *)tasks->goal, POSITION(boss));
            break;
        }
        break;
    case 7:
        switch (boss->stage) {
        case 0:
            ADVANCE(boss);
            break;
        case 1:
            if (func_8003E168(boss, 0)) {
                vec3Copy(tasks->goal, boss->aim.target->matrix[3]);
                func_80004B40((PointRay *)tasks->goal, POSITION(boss));
                func_80040478(boss, 0);
            }
        case 2:
            if (func_8003E168(boss, 0)) {
                func_80040478(boss, 5);
            } else {
                GOAL_DIRECTION(tasks);
                GOAL_ANGLE(boss, turn);
                if (ABS(turn) < 18.0f) {
                    boss->pose.angles[0] = angle;
                    func_80010B54(boss->matrix, &boss->pose);
                    func_80040478(boss, 0);
                } else {
                    GOAL_DIRECTION(tasks);
                    cross = D_8018EB28[0] * boss->matrix[1][1] - D_8018EB28[1] * boss->matrix[1][0];
                    boss->pose.angles[0] += cross < 0.0f ? 18.0f : -18.0f;
                    WRAP_ONCE(boss->pose.angles[0]);
                    after = angle - boss->pose.angles[0];
                    WRAP_ANGLE(after);
                    func_80010B54(boss->matrix, &boss->pose);
                    if ((turn < 0.0f && after >= 0.0f) || (turn >= 0.0f && after < 0.0f)) {
                        boss->pose.angles[0] = angle;
                        func_80040478(boss, 0);
                    }
                    func_80010B54(boss->matrix, &boss->pose);
                }
            }
            func_80004B40((PointRay *)tasks->goal, POSITION(boss));
            break;
        }
        break;
    case 10:
        if (boss->stage == 0) {
            elapsed = D_80190068;
            vec3AddScaled(POSITION(boss), POSITION(boss), boss->jumpSpeed * elapsed, boss->matrix[1]);
        }
        break;
    }
    if (D_800DE72C >= 0.0f) {
        D_800DE72C -= D_80190068;
    }
    switch (boss->stage) {
    case 0:
        boss->pose.position[2] = boss->matrix[3][2] = 123.0f;
        break;
    case 1:
        D_800DE728.descent += D_80190068 / 60.0;
        if (D_800DE728.descent > 1.0) {
            D_800DE728.descent = 1.0f;
        }
        height = D_800DE728.descent * -8.0f + 123.0f;
        if (D_800DF6E8 > 0.0f) {
            height += 2.5;
        }
        phase = D_80190078 * 90.0;
        sinCosDegrees(phase, &sine, &cosine);
        height += sine * 1.0 * D_800DE728.descent;
        boss->pose.position[2] = boss->matrix[3][2] = height;
        sight = height + 20.0f;
        D_8018F308[2] = sight;
        break;
    case 2:
        D_800DE728.descent += D_80190068 / 20.0;
        if (D_800DE728.descent > 1.0) {
            D_800DE728.descent = 1.0f;
        }
        height = D_800DE728.descent * -13.0f + 115.0f;
        phase = D_80190078 * 90.0;
        sinCosDegrees(phase, &sine, &cosine);
        height += sine * 3.0 * D_800DE728.descent;
        boss->pose.position[2] = boss->matrix[3][2] = height;
        sight = height + 20.0f;
        D_8018F308[2] = sight;
        break;
    }
}

float D_800DF820[] = { 200.0f, -1.0f };

/* Shows either the whole 'ATST' or its turret. guess: all names. */
void func_800518E4(Boss *boss)
{
    if (!IS_DEAD(boss)) {
        if (boss->state != 1 && boss->state != 14 && boss->state != 10) {
            if (boss->nodes[GUN_NODE] != 0) {
                func_80011378(boss->nodes[GUN_NODE], boss->turret);
                func_8001193C(boss->nodes[GUN_NODE], 0, 0xFFFF, 0, 0);
                func_800BA5C8(boss->turret[3], boss->nodes[GUN_NODE], D_800DF820, DETAIL_CHILDREN);
            }
            HIDE_NODE(boss->nodes[0]);
        } else {
            if (boss->nodes[GUN_NODE] != 0) {
                func_80011378(boss->nodes[GUN_NODE], boss->turret);
            }
            func_8001193C(boss->nodes[GUN_NODE], 0, 0, 0, 0);
            if (boss->nodes[0] != 0) {
                func_8001193C(boss->nodes[0], 0, 0xFFFF, 0, 0);
                func_800BA5C8(POSITION(boss), boss->nodes[0], D_800DF820, DETAIL_CHILDREN);
            }
        }
    } else {
        HIDE_NODE(boss->nodes[GUN_NODE]);
        SHOW_NODE(boss->nodes[0]);
    }
}

typedef struct EndMessage {
    int kind;                   /* 'LEnd' */
} EndMessage;

/* guess: both timer updates use a statement macro. The comparison is in
 * float. PAL widens the old value at 0x80051AD4 and 0x80051B04. */
#define COUNT_DOWN_BOSS_TIMER(clock) { \
    float *timer = &(clock); \
    float remaining = *timer; \
    if (remaining > 0.0f) { \
        double previous = remaining; \
        *timer = previous - D_80190068; \
    } \
}

/* One frame of a boss: aims, counts its times, runs its tasks and lets it decide. */
void func_80051A44(Boss *boss)
{
    /* guess: the active test keeps one pointer to the home record. */
    BossHome *home;
    TaskList *tasks;
    int name;
    float health;

    const int aboutToDie = 11;
    const float minimumHealth = 1.0f;
    const float landingHeight = 1.0f;

    Aim *aim;
    Vec4 *matrix;
    PointRay *goal;
    const float *position;

    if (boss != 0 && (home = boss->home) != 0 && home->unk84 != 0 && (home->unk68 & 2)
        && !(home->flags & HOME_STOPPED)) {
        aim = &boss->aim;
        matrix = boss->matrix;
        func_800049E0(aim, matrix);
        goal = (PointRay *)boss->tasks.goal;
        position = POSITION(boss);
        func_80004B40(goal, position);
        COUNT_DOWN_BOSS_TIMER(boss->cooldown);
        COUNT_DOWN_BOSS_TIMER(boss->unk6F8);

        switch (boss->state) {
        case 11:
            break;
        case 4:
            name = boss->name;
            if (name == NAME_IG88 || name == NAME_GLAD || name == NAME_SLAV) {
                EndMessage message;

                message.kind = 'LEnd';
                func_800267BC(KIND_PLAYER, &message);
            }
            break;
        case 1:
        default:
            if (boss->health < minimumHealth && !IS_DEAD(boss)) {
                func_80040478(boss, aboutToDie);
            } else {
                tasks = &boss->tasks;
                func_8000547C(boss, tasks, D_80190068);
            }
            break;
        case 9:
        case 13:
            health = boss->health;
            if (health < minimumHealth && boss->name == NAME_BOBA) {
                func_80040478(boss, aboutToDie);
            } else if (health < minimumHealth && !IS_DEAD(boss) && boss->drop < landingHeight) {
                func_80040478(boss, aboutToDie);
            } else {
                tasks = &boss->tasks;
                func_8000547C(boss, tasks, D_80190068);
            }
            break;
        }

        switch (boss->name) {
        case NAME_ATST:
            func_8004736C(boss);
            break;
        case NAME_IG88:
            func_80048060(boss);
            break;
        case NAME_BOBA:
            func_800492F0(boss);
            break;
        case NAME_SLAV:
            func_80049B5C(boss);
            break;
        case NAME_LOAD:
            func_80049DC4(boss);
            break;
        case NAME_GLAD:
            func_8004A1B0(boss);
            break;
        }
    }
}

#undef COUNT_DOWN_BOSS_TIMER

/* After each decision, update the nodes, the floor and the movement. guess: all names. */

void func_80046CEC(Boss *boss);
int func_800470A8(Boss *boss);

#define UPDATE_ACTION(boss, actions) \
    action = &(boss)->action; \
    motion = &(boss)->motion; \
    func_80018E44(action, motion, actions); \
    func_800186B0(motion)

#define UPDATE_PARTS(boss) \
    for (i = 0; i < PART_COUNT; i++) { \
        if ((boss)->nodes[i] != 0) { \
            partMatrix = (boss)->parts[i]; \
            func_800113E8((boss)->nodes[i], partMatrix); \
            node = (boss)->nodes[i]; \
            func_8001193C(node, 0, visible, 0, 0); \
        } \
    }

/* Moves the boss on towards its goal. */
#define APPROACH_GOAL(boss, tasks) \
    goal = (tasks)->goal; \
    offset[0] = goal[0] - (boss)->matrix[3][0]; \
    offset[1] = goal[1] - (boss)->matrix[3][1]; \
    offset[2] = goal[2] - (boss)->matrix[3][2]; \
    if ((boss)->jumpSpeed > stopped && (tasks)->reach > minReach) { \
        vec3AddScaled(position, position, (boss)->jumpSpeed / (tasks)->reach * D_80190068, offset); \
    }

#define FIND_FLOOR(boss) \
    do { \
        vec3Set(base, baseX, baseY, baseZ); \
        areaHint = (boss)->area; \
        groundArea = func_8000C570(areaHint, D_8018EB00, base, 0, tell); \
        (boss)->area = groundArea; \
    } while (0)

#define PLACE_SHADOW(boss) \
    do { \
        m[3][2] = D_8018EB00[2] + shadowLift; \
        func_800105F8(m, &shadow); \
        shadow.angles[1] = shadowPitch; \
        shadow.angles[2] = shadowRoll; \
        func_80010B54(m, &shadow); \
        shadowNode = (boss)->unkB4; \
        func_80011378(shadowNode, m); \
    } while (0)

void func_80051D84(Boss *boss)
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

    /* State labels from the table copied in func_80040478. */
    const int ASLEEP = 1, STANDING = 8, LIFTOFF = 9;
    const int STARTUP = 10, LANDING = 13, THINKING = 14;
    Action *walkerActions = D_800DE5CC;
    Action *bobaActions = D_800DF1B8;
    Action *igActions = D_800DF4E8;
    Action *gladActions = D_800DE730;

    const int forwardRow = 1;
    const float cycleStart = 0.0f, maxStride = 1.0f;
    const float modelScale = 1.0f, neutralHead = 0.0f;
    const float turretHeight = 3.0f, turretTurn = 180.0f;
    const float upX = 0.0f, upY = 0.0f, upZ = 1.0f;
    float *headTravel;
    float *heading;
    Vec4 *pivot;
    Vec4 *turret;
    Vec4 *matrix;
    Node *node;
    Vec4 *partMatrix;
    const int visible = 0xFFFF;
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
        oldPosition = D_8018EB18;
        vec3Copy(oldPosition, position);
        if (boss->state == ASLEEP) {
            if (boss->name == NAME_ATST) {
                UPDATE_ACTION(boss, walkerActions);
            }
            return;
        }
        pose = &boss->pose;
        matrix = boss->matrix;
        func_800105F8(matrix, pose);
        if (boss->motion.current != 0) {
            time = boss->motion.current->time;
        }
        kind = boss->name;
        switch (kind) {
        case NAME_ATST:
            old = boss->pose;
            heading = boss->heading;
            turret = boss->turret;
            mat4GetRow3(turret, forwardRow, heading);
            if (boss->state != STANDING) {
                UPDATE_ACTION(boss, walkerActions);
            }
            if (boss->motion.current != 0 && boss->head != 0) {
                func_800113E8(boss->head, m);
                headTravel = &m[3][1];
                vec3Set(move, 0, *headTravel - boss->headHeight, 0);
                boss->headHeight = *headTravel;
                *headTravel = neutralHead;
                func_80011378(boss->head, m);
                if (!IS_DEAD(boss) && boss->state != THINKING && boss->state != STARTUP
                    && boss->state != STANDING) {
                    if (move[1] < cycleStart) {
                        move[1] += boss->unkAC;
                    }
                    if (move[1] <= maxStride) {
                        mat4Rotate(move, move, matrix);
                        boss->pose.position[0] = old.position[0] + move[0];
                        boss->pose.position[1] = old.position[1] + move[1];
                        boss->pose.position[2] = old.position[2] + move[2];
                        boss->matrix[3][0] = boss->pose.position[0];
                        boss->matrix[3][1] = boss->pose.position[1];
                        boss->matrix[3][2] = boss->pose.position[2];
                    }
                }
                COPY_ROW(m[0], boss->matrix[0]);
                COPY_ROW(m[1], boss->matrix[1]);
                COPY_ROW(m[2], boss->matrix[2]);
                COPY_ROW(m[3], boss->matrix[3]);
                func_80010FB4(m, modelScale, modelScale, modelScale, m);
                func_800113E8(boss->head, other);
                mat4PreMultiply(m, other);
                func_80010F10(other);
                other[3][2] = turretHeight;
                mat4PreMultiply(m, other);
                pivot = boss->parts[0];
                mat4Copy(other, pivot);
                mat4PreMultiply(m, other);
                func_80010EC0(m, turretTurn, upX, upY, upZ, m);
                func_80010FB4(turret, 1, 1, 1, m);
            }
            break;
        case NAME_BOBA:
            UPDATE_ACTION(boss, bobaActions);
            break;
        case NAME_IG88:
            UPDATE_ACTION(boss, igActions);
            break;
        case NAME_GLAD:
            UPDATE_ACTION(boss, gladActions);
            break;
        }
        if (boss->motion.current != 0) {
            boss->unkA8 = time;
        }
        kind = boss->name;
        switch (kind) {
        case NAME_ATST:
            if (boss->state != STANDING) {
                UPDATE_PARTS(boss);
            }
            break;
        case NAME_BOBA:
        case NAME_GLAD:
            UPDATE_PARTS(boss);
            break;
        case NAME_LOAD:
            tasks = &boss->tasks;
            if (boss->jumpSpeed > stopped && boss->aim.flatFacing >= loaderFacing
                && tasks->goalDistance < tasks->reach) {
                APPROACH_GOAL(boss, tasks);
            }
            UPDATE_PARTS(boss);
            break;
        default:
            tasks = &boss->tasks;
            if (boss->jumpSpeed > stopped && tasks->goalDistance < tasks->reach) {
                APPROACH_GOAL(boss, tasks);
            }
            UPDATE_PARTS(boss);
            break;
        case NAME_IG88:
            break;
        }
        D_8018EB00[0] = boss->matrix[3][0];
        D_8018EB00[1] = boss->matrix[3][1];
        D_8018EB00[2] = boss->matrix[3][2];
        if (boss->name == NAME_GLAD) {
            D_8018EB00[2] += 30.0f;
        } else {
            D_8018EB00[2] += 8.5;
        }
        base = D_800DF6D4;
        FIND_FLOOR(boss);
        height = &boss->matrix[3][2];
        boss->drop = *height - D_8018EB00[2];
        if (boss->drop < level && boss->state != LANDING && boss->state != LIFTOFF && boss->name != NAME_GLAD) {
            boss->drop = level;
            if (boss->name == NAME_GLAD) {
                D_8018EB00[2] += 30.0f;
            } else {
                D_8018EB00[2] += 8.5;
            }
            FIND_FLOOR(boss);
            *height = D_8018EB00[2];
        }
        kind = boss->name;
        switch (kind) {
        case NAME_ATST:
            func_8004BAFC(boss);
            break;
        case NAME_IG88:
            func_8004C418(boss);
            break;
        case NAME_BOBA:
            func_8004CDC0(boss);
            break;
        case NAME_SLAV:
            func_8004E2DC(boss);
            break;
        case NAME_LOAD:
            func_8004F084(boss);
            break;
        case NAME_GLAD:
            func_8004F858(boss);
            break;
        }
        if (boss->unkB4 != 0 && IS_ACTIVE(boss)) {
            if (boss->name == NAME_ATST) {
                if (boss->nodes[GUN_NODE] != 0) {
                    turret = boss->turret;
                    mat4Copy(m, turret);
                    PLACE_SHADOW(boss);
                }
            } else {
                func_80010F10(m);
                shadowOffset = boss->shadow;
                shadowPosition = m[3];
                mat4TransformPoint(shadowPosition, shadowOffset, matrix);
                PLACE_SHADOW(boss);
            }
        }
        func_80046CEC(boss);
        func_800470A8(boss);
    }
}

/* Evaluate the node once and only fetch a part transform when the node exists. */
#define SET_VISIBILITY(source, mask) \
    { \
        Node *part = (source); \
        if (part != 0) { \
            int visibility = (mask); \
            func_8001193C(part, 0, visibility, 0, 0); \
        } \
    }

#define PLACE_NODE(source, transform) \
    { \
        Node *part = (source); \
        if (part != 0) { \
            Vec4 *matrix = (transform); \
            func_80011378(part, matrix); \
        } \
    }

/* Gives the nodes of the boss their places, or hides them. */
void func_800528E8(Boss *boss)
{
    int kind;
    /* State labels from the table copied in func_80040478. */
    const int ASLEEP = 1, DEAD = 4, VISIBLE = 15;
    const int HIDE = 0, SHOW = 0xFFFF;
    int waits = 0;              /* the boss is to be seen before it begins */
    int i;

    if (!IS_DEAD(boss)) {
        kind = boss->name;
        switch (kind) {
        case NAME_ATST:
        case NAME_LOAD:
            waits = 1;
            break;
        case NAME_SLAV:
            if (boss->state == VISIBLE) {
                waits = 1;
            }
            break;
        }
    }
    if (!IS_ACTIVE(boss) || (boss->state == ASLEEP && !waits)) {
        SET_VISIBILITY(boss->node, HIDE);
        SET_VISIBILITY(boss->unkB4, HIDE);
        if (boss->name == NAME_ATST) {
            SET_VISIBILITY(boss->nodes[GUN_NODE], HIDE);
        }
    } else if (boss->state == DEAD && (boss->name == NAME_GLAD || boss->name == NAME_LOAD)) {
        SET_VISIBILITY(boss->node, HIDE);
        SET_VISIBILITY(boss->unkB4, HIDE);
        for (i = 0; i < PART_COUNT; i++) {
            SET_VISIBILITY(boss->nodes[i], HIDE);
        }
    } else {
        for (i = 0; i < PART_COUNT; i++) {
            PLACE_NODE(boss->nodes[i], boss->parts[i]);
        }
        SET_VISIBILITY(boss->unkB4, SHOW);
        PLACE_NODE(boss->node, boss->matrix);
        if (boss->name == NAME_ATST) {
            func_800518E4(boss);
        }
    }
}

/* Messages to a boss, codes of four letters */
#define MESSAGE_SHOT 0x73686F74 /* 'shot' */
#define MESSAGE_START 0x4D737431 /* 'Mst1' */
#define MESSAGE_SLEEP 0x7A7A7A7A /* 'zzzz' */
#define MESSAGE_PUSH 0x70757368 /* 'push' */
#define MESSAGE_WAKE 0x77616B65 /* 'wake' */
#define MESSAGE_VIEW 0x76696577 /* 'view' */
#define MESSAGE_HIDE 0x68696465 /* 'hide' */
#define MESSAGE_LOAD 0x4C6F6164 /* 'Load' */
#define MESSAGE_RECOVER 0x5265636F /* 'Reco' */

#define SHOT_HITS_PART 0x20     /* guess */

#define IS_SOLID(actor) ((actor) != 0 && (actor)->radius > 0.0f)
#define DAMAGE(scale) damage = hit->strength * (scale)

/* What is left of the health. Less counts on the lower levels. */
#define HEALTH_LEFT(boss, levels) \
    if (DIFFICULTY == 0) { \
        left = (boss)->health / MAX_HEALTH; \
    } else { \
        left = (boss)->health / MAX_HEALTH * ((float)DIFFICULTY / (levels)); \
    }

#define REVIVE(boss) \
    if ((boss) != 0) { \
        (boss)->flags &= ~TARGET_IGNORED; \
    } \
    (boss)->health = (DIFFICULTY - 1) * extraHealth + baseHealth

/* What a boss does with a message, mostly with a shot that has hit it. */
void func_80052B6C(Boss *boss, ShotMessage *message, ShotMessage *hit)
{
    /* guess: part damage settings. The loader's body multiplier is single precision. */
    const double walkerPart0 = 0.5, walkerPart1 = 1.5, walkerParts5And6 = 0.05;
    const double shipParts1And2 = 1.5;
    const double gladPart = 0.3, gladPart1 = 0.6;
    const double loaderPart = 0.5;
    const float loaderBody = 6.0f;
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
    PartActor *part;

    switch (message->kind) {
    case MESSAGE_SHOT:
        if (D_800DF6E8 > 0.0f) {
            return;
        }
        if (boss->health >= minHealth) {
            switch (boss->name) {
            case NAME_ATST:
                if (func_80026684(KIND_BOSS) != 1) {
                    if (boss->state == 1
                        && func_80065DF0(boss->aim.target->matrix[3], POSITION(boss), boss->area, &actor, &area,
                                         shotRadius, traceActors) <= 0.0f) {
                        answer.kind = MESSAGE_START;
                        func_80026744((Actor *)boss, &answer);
                        return;
                    }
                    if (boss->state == 10) {
                        func_80040478(boss, 0);
                        return;
                    }
                }
                break;
            }
        }
        if ((Actor *)boss == message->sender || boss->state == 1 || boss->state == 10 || boss->health <= 0.0f
            || IS_DEAD(boss) || boss->cooldown > 0.0f) {
            return;
        }
        switch (boss->name) {
        case NAME_ATST:
            hit->strength *= BY_DIFFICULTY(1.0, 0.75, 0.5);
            break;
        case NAME_LOAD:
            hit->strength *= BY_DIFFICULTY(0.4, 0.4, 0.33);
            break;
        case NAME_BOBA:
            hit->strength *= BY_DIFFICULTY(0.85, 0.5, 1.0);
            break;
        case NAME_SLAV:
            hit->strength *= BY_DIFFICULTY(0.75, 0.5, 0.35);
            break;
        case NAME_GLAD:
            hit->strength *= BY_DIFFICULTY(1.0, 0.75, 0.5);
            break;
        case NAME_IG88:
            hit->strength *= BY_DIFFICULTY(0.4, 0.4, 1.4);
            break;
        }
        vec3Copy(point, message->position);
        offset[0] = boss->matrix[3][0] - point[0];
        offset[1] = boss->matrix[3][1] - point[1];
        offset[2] = boss->matrix[3][2] - point[2];
        if (vec3Dot(boss->matrix[1], offset) >= 0.0f) {
            if (boss->name == NAME_GLAD || boss->name == NAME_LOAD) {
                hit->strength *= gladLoadScale + gladLoadStep * (DIFFICULTY - 1);
            }
        } else if (boss->name == NAME_SLAV) {
            hit->strength *= shipScale + shipStep * (DIFFICULTY - 1);
        }
        if (message->flags & SHOT_HITS_PART) {
            if (message->part != 0) {
                for (i = 0; i < PART_COUNT; i++) {
                    if (boss->partActors != 0 && boss->partHealth[i] > 0.0f
                        && (Actor *)(part = boss->partActors[i]) == message->part
                        && part != 0 && part->actor.radius > 0.0f) {
                        switch (boss->name) {
                        case NAME_ATST:
                            switch (i) {
                            case 0:
                                DAMAGE(walkerPart0);
                                break;
                            case 1:
                                DAMAGE(walkerPart1);
                                break;
                            case 5:
                            case 6:
                                DAMAGE(walkerParts5And6);
                                break;
                            case 2:
                            case 3:
                            case 4:
                                break;
                            }
                            if (boss->state == 14) {
                                func_80040478(boss, 0);
                            }
                            break;
                        case NAME_SLAV:
                            switch (i) {
                            case 0:
                                DAMAGE(1.0);
                                break;
                            case 1:
                            case 2:
                                DAMAGE(shipParts1And2);
                                break;
                            case 3:
                                DAMAGE(1.0);
                                break;
                            case 4:
                            case 5:
                            case 6:
                                DAMAGE(2.0);
                                break;
                            default:
                                DAMAGE(1.0);
                                break;
                            }
                            if (boss->partHealth[i] <= 0.0f && i >= 4 && i < 7) {
                                HIDE_NODE(boss->nodes[i + 3]);
                            }
                            break;
                        case NAME_GLAD:
                            switch (i) {
                            default:
                                DAMAGE(gladPart);
                                break;
                            case 1:
                                DAMAGE(gladPart1);
                                break;
                            case 8:
                                DAMAGE(2.0);
                                break;
                            }
                            break;
                        case NAME_LOAD:
                            switch (i) {
                            default:
                                DAMAGE(loaderPart);
                                break;
                            case 1:
                                DAMAGE(loaderPart);
                                break;
                            case 12:
                                DAMAGE(loaderBody);
                                break;
                            }
                            break;
                        }
                        break;
                    }
                }
            } else if (IS_SOLID(boss)) {
                switch (boss->name) {
                default:
                    damage = hit->strength;
                    break;
                case NAME_BOBA:
                    damage = hit->strength;
                    HEALTH_LEFT(boss, 2);
                    if (boss->state != 6 && !IS_DEAD(boss) && boss->unk6F8 <= 0.0f && boss->state != 9) {
                        if (left < RANDOM()) {
                            func_80040478(boss, 6);
                        } else if (RANDOM() < left / 2) {
                            func_80040478(boss, 9);
                        } else {
                            func_80040478(boss, 5);
                        }
                    }
                    break;
                case NAME_IG88:
                    damage = hit->strength;
                    if (!IS_DEAD(boss) && boss->state != 9 && boss->state != 13 && boss->unk6F8 <= 0.0f
                        && boss->state != 6 && D_800DF6FC < 0) {
                        HEALTH_LEFT(boss, 3);
                        random = func_800B9750();
                        if (boss->aim.distance < closeRange && left < random / 2147483648.0f && boss->state != 16
                            && boss->unk6F8 <= 0.0f) {
                            func_80040478(boss, 6);
                        } else if ((boss->state == 0 || boss->state == 5 || boss->state == 8)
                                   && boss->aim.flatFacing >= minFacing && func_8003E168(boss, 0)) {
                            if (boss->aim.distance < closeRange) {
                                func_80040478(boss, 5);
                            } else {
                                func_80040478(boss, 0);
                            }
                        }
                    }
                    break;
                }
            }
        }
        if (damage > boss->damage) {
            boss->damage = damage;
        }
        if (boss->name == NAME_GLAD) {
            switch (boss->stage) {
            case 1:
            case 2:
                if (boss->state != 5) {
                    func_80040478(boss, 5);
                }
                break;
            }
        }
        break;
    case MESSAGE_START:
        if (boss->state == 1) {
            boss->aim.target = func_800266CC(KIND_PLAYER, 0);
            boss->timer = 0;
            boss->unk590 = 0;
            boss->unk594 = 0.0f;
            boss->shots.time = 0.0f;
            boss->shots.step = 0;
            boss->unk6F8 = 0.0f;
            boss->stage = 0;
            boss->damage = 0.0f;
            func_8001193C(boss->node, 0, 0xFFFF, 0, 0);
            REVIVE(boss);
            func_80040478(boss, 10);
        }
        break;
    case MESSAGE_SLEEP:
        func_80040478(boss, 1);
        break;
    case MESSAGE_PUSH:
        if (boss->name == NAME_LOAD && D_800DF700 != boss->stage) {
            D_800DF700 = boss->stage;
            if (boss->stage == 0) {
                if (boss->unk750 < 16) {
                    boss->unk750 = 32 - boss->unk750;
                    boss->unk594 = -boss->unk594;
                } else if (boss->unk754 < 16) {
                    boss->unk754 = 32 - boss->unk754;
                    boss->unk5A0 = -boss->unk5A0;
                }
            }
        }
        break;
    case MESSAGE_WAKE:
        if (boss->name == NAME_SLAV) {
            func_80040478(boss, 9);
        }
        break;
    case MESSAGE_VIEW:
        func_80040478(boss, 15);
        break;
    case MESSAGE_HIDE:
        func_80040478(boss, 1);
        break;
    case MESSAGE_LOAD:
        boss->aim.target = func_800266CC(KIND_PLAYER, 0);
        boss->timer = 0;
        boss->unk590 = 0;
        boss->unk594 = 0.0f;
        boss->shots.time = 0.0f;
        boss->shots.step = 0;
        boss->unk6F8 = 0.0f;
        boss->stage = 0;
        boss->damage = 0.0f;
        boss->cooldown = 0.0f;
        REVIVE(boss);
        vec3Copy(boss->pose.position, boss->home->position);
        vec3Copy(boss->pose.angles, boss->home->angles);
        func_80010B54(boss->matrix, &boss->pose);
        func_80010F10(boss->turret);
        vec3Copy(boss->patrol[0], boss->home->position);
        switch (boss->name) {
        case NAME_IG88:
            func_80040478(boss, 10);
            break;
        case NAME_LOAD:
            func_80040478(boss, 1);
            part = boss->partActors[LOAD_BODY_INDEX];
            vec3Set(part->offset, 0.0f, 0.0f, 10.0f);
            boss->parts[0][3][1] = 0.0f;
            boss->parts[0][3][2] = 6.5f;
            func_80011378(boss->nodes[0], boss->parts[0]);
            boss->parts[1][3][2] = 3.0f;
            boss->partActors[1]->offset[2] -= 1.0f;
            func_80011378(boss->nodes[1], boss->parts[1]);
            boss->parts[12][3][1] = 0.0f;
            boss->parts[12][3][2] = 2.0f;
            func_80011378(boss->nodes[12], boss->parts[12]);
            D_800DF704 = 0;
            D_800DF710 = 0;
            D_800DF708 = D_800DE6BC[0];
            D_800DF70C = 0.06f;
            func_8003ECCC(boss);
            break;
        case NAME_GLAD:
            vec3Copy(boss->patrol[0], boss->home->position);
            vec3Copy(boss->pose.position, boss->patrol[0]);
            func_80010B54(boss->matrix, &boss->pose);
            break;
        case NAME_SLAV:
            boss->patrol[0][2] = boss->minZ = shipAltitude;
            break;
        }
        break;
    case MESSAGE_RECOVER:
        if (boss->state != 1 && !IS_DEAD(boss) && !IS_DEAD(boss) && !(boss->health <= minHealth)) {
            switch (boss->name) {
            case NAME_GLAD:
                switch (boss->stage) {
                case 0:
                    boss->pose.position[0] = gladX;
                    boss->pose.position[1] = gladY;
                    boss->pose.position[2] = boss->patrol[0][2];
                    vec3Set(boss->pose.angles, 0.0f, 0.0f, 0.0f);
                    func_80010B54(boss->matrix, &boss->pose);
                    func_80040478(boss, 0);
                    break;
                case 1:
                    boss->pose.position[0] = gladX;
                    boss->pose.position[1] = gladY;
                    boss->pose.position[2] = boss->patrol[0][2];
                    vec3Set(boss->pose.angles, 0.0f, 0.0f, 0.0f);
                    func_80010B54(boss->matrix, &boss->pose);
                    func_80040478(boss, 0);
                    break;
                case 2:
                    func_80040478(boss, 0);
                    break;
                }
                break;
            case NAME_BOBA:
                vec3Copy(boss->pose.position, D_800DF428);
                vec3Set(boss->pose.angles, 0.0f, 0.0f, 0.0f);
                func_80010B54(boss->matrix, &boss->pose);
                func_80040478(boss, 8);
                break;
            case NAME_SLAV:
                vec3Copy(boss->pose.position, boss->patrol[0]);
                vec3Set(boss->pose.angles, shipYaw, 0.0f, 0.0f);
                func_80010B54(boss->matrix, &boss->pose);
                func_80040478(boss, 0);
                break;
            case NAME_LOAD:
                vec3Copy(boss->pose.position, boss->home->position);
                vec3Copy(boss->pose.angles, boss->home->angles);
                func_80010B54(boss->matrix, &boss->pose);
                func_80040478(boss, 0);
                func_8003ECCC(boss);
                break;
            case NAME_ATST:
                vec3Copy(boss->pose.position, boss->home->position);
                vec3Copy(boss->pose.angles, boss->home->angles);
                func_80010B54(boss->matrix, &boss->pose);
                func_80040478(boss, 14);
                break;
            case NAME_IG88:
                break;
            }
        }
        break;
    }
}

/* guess: unused detail distances, the same pair as D_800DF820. No indexed user is known. */
float D_800DF834[] = { 200.0f, -1.0f };
