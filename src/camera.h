#ifndef SOTE_CAMERA_H
#define SOTE_CAMERA_H

#include "view_transform.h"

/*
 * The cameras and the move from one to another, see camera.c.
 * guess: all names here, they come from what the functions do.
 */
#define CAMERA_COUNT 10
#define NO_CAMERA -1            /* D_800D1388 during a move */

/* Camera.kind. guess: kind 1 is never compared, it has a subject and does not look at anything. */
#define VIEW_OFF 0
#define VIEW_LOOK_2 2
#define VIEW_LOOK_3 3           /* also writes the result back to the subject */
#define VIEW_LOOK_4 4           /* looks further ahead the more lookAt points up or down */

/* What Camera.subject and Camera.lookAt point to. A pose as lookAt is used for its position only. */
#define PLACE_MATRIX 0
#define PLACE_POSE 1
#define PLACE_NODE_2 2          /* read with func_800113E8 */
#define PLACE_NODE_3 3          /* read with func_80011468 */

typedef struct Camera {
    int active;
    short kind;                 /* 0x04 */
    short subjectKind;          /* 0x06 */
    void *subject;              /* 0x08, what the camera is attached to */
    short lookKind;             /* 0x0C */
    void *lookAt;               /* 0x10 */
    Mat4 matrix;                /* 0x14 */
    Vec3 offset;                /* 0x54, from the subject, along its axes */
    Vec3 turn;                  /* 0x60, angles added to those of the subject */
    Vec3 lookOffset;            /* 0x6C */
    struct Area **area;         /* guess: dereferenced before func_8000C820 */
    Node *node;                 /* 0x7C, hidden or shown by a move */
} Camera;

typedef struct CameraMove {
    int unk0;
    short from;                 /* 0x04, numbers of the two cameras */
    short to;
    Vec3 fromAngles;            /* 0x08 */
    Vec3 toAngles;              /* 0x14 */
    float time;                 /* 0x20 */
    float duration;             /* 0x24 */
    Mat4 matrix;                /* 0x28 */
    Vec3 unk68;
    char unk74[0xC];
    short lookKind;             /* 0x80 */
    void *lookAt;               /* 0x84 */
} CameraMove;

extern Camera *D_800D1380;
extern Camera *D_800D1384;      /* camera in use */
extern int D_800D1388;          /* its number */
extern int D_800D138C;          /* guess: set once the camera in use has been drawn */
extern Vec3 D_80112D00;         /* subtracted from the position in every view */
extern CameraMove D_80112D20;
extern double D_80190068;       /* guess: time since the last frame */

/* camera.c */
void func_800095D0(void);
void func_800096C0(short index, short kind, void *subject, short subjectKind);
void func_80009708(short index, float x, float y, float z, float turnX, float turnY, float turnZ);
void func_80009788(short index, float x, float y, float z);
void func_800097D8(short index, void *lookAt, short lookKind);
void func_80009810(short index, Node *node);
void func_80009834(short index, struct Area **area);
int func_80009858(short index);
void func_8000987C(short index, float duration);
void func_80009998(short index);

void func_80009A18(const Vec3 from, const Vec3 to, Mat4 out, Pose *pose, float roll);
void func_80009B88(ViewTransform *output);
void func_8000A204(Mat4 out);

void func_8000A370(ViewTransform *output);
void func_8000AB00(short on);
void func_8000ABB8(int *value);
void func_8000AFAC(void);
void func_8000B160(const Vec3 offset);

/* These stand on few lines because IDO orders the stores by line. */
#define COPY3(out, v) \
    (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]

#define SUBTRACT3(out, a, b) \
    (out)[0] = (a)[0] - (b)[0]; (out)[1] = (a)[1] - (b)[1]; (out)[2] = (a)[2] - (b)[2]

#define COPY_ROW(out, m, row) \
    (out)[row][0] = (m)[row][0]; (out)[row][1] = (m)[row][1]; \
    (out)[row][2] = (m)[row][2]; (out)[row][3] = (m)[row][3]

#define COPY_MATRIX(out, m) \
    COPY_ROW(out, m, 0); COPY_ROW(out, m, 1); COPY_ROW(out, m, 2); COPY_ROW(out, m, 3)

#endif
