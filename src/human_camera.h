#ifndef SOTE_HUMAN_CAMERA_H
#define SOTE_HUMAN_CAMERA_H

#include "human.h"

extern Action gHumanActions[];
extern ActionState gHumanAction;  /* current player action */
extern float gDollyDistance;            /* the usual distance */
extern float gDollyTurnKept;            /* part of the turn that is kept */
extern float gDollyMaxTurn;             /* most degrees off the back of the target */
extern float gDollySmallTurn;           /* below these degrees it turns faster */
extern Area *gFreeCameraArea;

/* gChosenView and gCurrentView, how the player is seen. The camera is the one that humanSetView turns on. */
#define VIEW_EYES 0             /* CAMERA_EYES */
#define VIEW_BEHIND 1           /* CAMERA_BEHIND */
#define VIEW_AROUND 2           /* CAMERA_AROUND */
#define VIEW_MISSILE 3          /* CAMERA_MISSILE, turned on by missileFire */
#define VIEW_FREE 4             /* CAMERA_FREE, moves only when it has to */
#define VIEW_NEAR 5             /* CAMERA_NEAR */

/* The ways that cameraPathStart moves the camera, places in gCameraPaths */
#define CAMERA_PATH_ECHO_BASE 0 /* the first look at a level, as 2 to 6 */
#define CAMERA_PATH_ECHO_BASE_END 1 /* after MESSAGE_LEVEL_END of LEVEL_ECHO_BASE_WALKER */
#define CAMERA_PATH_GALL 2
#define CAMERA_PATH_FREIGHTER 3
#define CAMERA_PATH_SEWERS 4
#define CAMERA_PATH_PALACE 5
#define CAMERA_PATH_IG88 6
#define CAMERA_PATH_LOADER_DEAD 7
#define CAMERA_PATH_SHIP_COMES 8 /* MESSAGE_SHIP_COMES */
#define CAMERA_PATH_ECHO_BASE_ATST 9 /* the AT-ST of Echo Base is dead */
#define CAMERA_PATH_GALL_ATST 10 /* the AT-ST on Gall is dead */
#define CAMERA_PATH_OWN 11      /* set by cameraPathSet before */

/* Player motion and camera modes in human.c */
void humanChooseArmTimes(Human *human, int unused);
void humanChangeArmPose(Human *human);
void humanMoveArm(Human *human);
void humanStartArmRecoil(Human *human, float part, float from, float to, int options);
int humanIsNearDrop(Human *human);
int levelCountChallengePoints(void);
void humanLoadAmmo(Human *human);
void humanTakePush(Human *unused, Vec3 unusedPush);
int humanPlaceNearCamera(Human *human, float up, float back);
int humanTryNearCamera(Human *human);
void humanPlaceFreeCamera(Human *human, Vec3 direction, float distance, int isPlace);
void humanUpdateFreeCamera(Human *human, int again);
void humanFixFreeCamera(Human *human);
void humanSetView(Human *human, int mode, float duration);

/* Player view and weapons */
void humanCycleWeapon(Human *human, short direction);
void humanSetWeapon(Human *human, short weapon);
void humanUpdateAim(Human *human, int unused);
void humanUpdateCamera(Human *human);

/* Player camera and checkpoints. See mover.h for moving scenery. */
void humanSaveState(Human *human, const Vec3 refPos);
void humanRestoreState(Human *human, const Vec3 refPos);
void cameraPathStart(Human *human, int kind, float time, float rest);
void cameraPathUpdate(Actor *actor);

#endif
