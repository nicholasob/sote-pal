#ifndef SOTE_VIEW_SETUP_H
#define SOTE_VIEW_SETUP_H

#include "view_transform.h"
#include "math/fixed.h"

/* guess: the view that is drawn. camera.c and frame_time.c use the first three matrices as a ViewTransform. */
typedef struct View {
    ViewTransform transform;    /* 0x000 */
    Mat4 projection;            /* 0x0C0 */
    unsigned short wScale;      /* 0x100 */
    float fieldOfView;          /* 0x104, in degrees */
    float aspect;               /* 0x108 */
    float near;                 /* 0x10C */
    float far;                  /* 0x110 */
} View;

extern View D_801944E0;

void func_8001F740(const View *camera, unsigned short *picture);
void func_800BA908(Vec4 out, const Vec3 v, const Mat4 m);
float func_800BAE60(void);
void func_800BAE70(void);
struct DrawNode *func_800BAFF0(void);
void func_800BAFFC(float fieldOfView, float aspect, float near, float far);
void func_800BB1F0(short *out, const Mat4 m);
void func_800BB288(short *out, const Mat3 m);
void func_800BB3F0(Mat4 out, short *in);
void func_800BB488(int unused0, int unused1, int unused2, int unused3);
void func_800BB49C(const Mat4 m);
void func_800BB4E0(View *view);
void func_800BB588(void);
void func_800BB5D4(void);

#endif
