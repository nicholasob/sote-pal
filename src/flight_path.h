#ifndef SOTE_FLIGHT_PATH_H
#define SOTE_FLIGHT_PATH_H

#include "human.h"

extern Action D_800E2394[];
extern ActionState D_800E27A8;    /* current player action */

/* D_800E236C and D_8018F4B8, how the player is seen. The camera is the one that func_8006AB64 turns on. */
#define VIEW_0 0                /* camera 4 */
#define VIEW_1 1                /* camera 7 */
#define VIEW_2 2                /* camera 5 */
#define VIEW_3 3
#define VIEW_FREE 4             /* camera 9, moves only when it has to */
#define VIEW_NEAR 5             /* camera 6, close behind the player */

#define CAMERA_NEAR 6
#define CAMERA_FREE 9

#define AREA_FIXED_CAMERA 0x400000  /* guess: the area says where the camera stands */

/* Player motion and camera modes in human_update.c */
void func_80068C70(Human *human, int unused);
void func_80068FFC(Human *human);
void func_8006952C(Human *human);
void func_80069694(Human *human, float part, float from, float to, int options);
int func_80069910(Human *human);
int func_80069A38(void);
void func_80069ACC(Human *human);
void func_80069D48(Human *unused, Vec3 unusedPush);
int func_80069D54(Human *human, float up, float back);
int func_80069F1C(Human *human);
void func_80069F98(Human *human, Vec3 direction, float distance, int isPlace);
void func_8006A494(Human *human, int again);
void func_8006AA8C(Human *human);
void func_8006AB64(Human *human, int mode, float duration);

/* Player view and weapons */
void func_8006ED60(Human *human, short direction);
void func_8006EF58(Human *human, short weapon);
void func_8006F008(Human *human, int unused);
void func_80070934(Human *human);

/* Player camera and checkpoints. See info_actor.h for moving scenery. */
void func_8007C52C(Human *human, const Vec3 refPos);
void func_8007C81C(Human *human, const Vec3 refPos);
void func_8007CA98(Human *human, int kind, float time, float step);
void func_8007CBD0(Actor *actor);

#endif
