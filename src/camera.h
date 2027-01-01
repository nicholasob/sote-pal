#ifndef SOTE_CAMERA_H
#define SOTE_CAMERA_H

#include "object.h"
#include "view_transform.h"

/* The cameras and the move from one to another, see camera.c. */
#define CAMERA_COUNT 10
#define NO_CAMERA -1            /* gCameraIndex during a move */

/* The cameras of a level. The data of the level sets them up, and actors change what some follow and look at. */
#define CAMERA_MISSILE 0        /* flies with the player's missile */
#define CAMERA_SCENE 3          /* for a beginning, an accident or a story */
#define CAMERA_EYES 4           /* through the eyes of the player, whose model is hidden */
#define CAMERA_AROUND 5         /* on foot turned by hand, in space around the ship */
#define CAMERA_NEAR 6           /* close behind the player */
#define CAMERA_BEHIND 7
#define CAMERA_CAR 8            /* at a hover train */
#define CAMERA_FREE 9           /* the code places it */

/* Camera.kind */
#define VIEW_OFF 0
#define VIEW_SUBJECT 1          /* takes pose from subject with offset and turn, without looking at lookAt */
#define VIEW_LOOK_2 2           /* looks at lookAt from subject */
#define VIEW_LOOK_3 3           /* looks at lookAt and writes the result back to a matrix, or its angles to a pose */
#define VIEW_LOOK_4 4           /* looks further ahead the more lookAt points up or down */

/* What Camera.subject and Camera.lookAt point to. A pose as lookAt is used for its position only. */
#define PLACE_MATRIX 0
#define PLACE_POSE 1
#define PLACE_NODE_2 2          /* read with nodeGetMatrix, in cameraUpdateMove as PLACE_NODE_3 */
#define PLACE_NODE_3 3          /* read with nodeCopyMatrix */

typedef struct Camera {
    int active;                 /* 0x00 */
    short kind;                 /* 0x04, VIEW_* */
    short subjectKind;          /* 0x06, PLACE_* */
    void *subject;              /* 0x08, what the camera is attached to */
    short lookKind;             /* 0x0C, PLACE_* */
    void *lookAt;               /* 0x10 */
    Mat4 matrix;                /* 0x14 */
    Vec3 offset;                /* 0x54, from the subject, along its axes */
    Vec3 turn;                  /* 0x60, yaw, pitch and roll on top of the subject's rotation */
    Vec3 lookOffset;            /* 0x6C */
    struct Area **area;         /* 0x78, pointer to the subject's Area *, dereferenced for areaSetCurrent */
    Node *node;                 /* 0x7C, hidden or shown by a move */
} Camera;

typedef struct CameraMove {
    int unk0;                   /* 0x00, cleared in cameraReset, never read */
    short from;                 /* 0x04, numbers of the two cameras */
    short to;                   /* 0x06 */
    Vec3 fromAngles;            /* 0x08 */
    Vec3 toAngles;              /* 0x14 */
    float time;                 /* 0x20 */
    float duration;             /* 0x24 */
    Mat4 matrix;                /* 0x28 */
    Vec3 unk68;                 /* 0x68, cleared in cameraReset, never read */
    char unk74[0xC];            /* 0x74 */
    short lookKind;             /* 0x80, PLACE_* */
    void *lookAt;               /* 0x84 */
} CameraMove;

/* For orbitCameraEnable */
#define ORBIT_CAMERA_OFF 0
#define ORBIT_CAMERA_ON 1
#define ORBIT_CAMERA_TOGGLE -1

extern Camera *gCameras;
extern Camera *gCamera;         /* last slot selected, which can differ from the view during a move */
extern int gCameraIndex;        /* selected slot or NO_CAMERA during a move */
extern int gCameraUpdated;      /* set on the first update of the selected slot; saved by cameraSaveState */
extern Vec3 gViewOrigin;        /* subtracted from the position in every view */
extern CameraMove gCameraMove;
extern Mat4 gFreeCameraMatrix;  /* what the free camera follows, placed by the player or the vehicle */
extern short gChosenCamera;     /* number of the camera chosen */

/* camera.c */
void cameraReset(void);
void cameraSetSubject(short index, short kind, void *subject, short subjectKind);
void cameraSetOffset(short index, float x, float y, float z, float yaw, float pitch, float roll);
void cameraSetLookOffset(short index, float x, float y, float z);
void cameraSetTarget(short index, void *lookAt, short lookKind);
void cameraSetHiddenNode(short index, Node *node);
void cameraSetArea(short index, struct Area **area);
int cameraIsActive(short index);
void cameraMoveTo(short index, float duration);
void cameraSwitch(short index);

void cameraLookAt(const Vec3 from, const Vec3 to, Mat4 out, Pose *pose, float roll);
void cameraUpdateMove(ViewTransform *output);
void cameraGetMatrix(Mat4 out);

void cameraUpdate(ViewTransform *output);
void orbitCameraEnable(short on);
void orbitCameraMove(int *area);
void cameraSaveState(void);
void cameraRestoreState(const Vec3 offset);

extern short gOrbitCameraOn;    /* the camera is turned by hand, see camera.c */
extern float gOrbitCameraDistance;  /* its distance */
extern short gCameraButtonDelay;    /* frames after the release until the camera button counts again */

#endif
