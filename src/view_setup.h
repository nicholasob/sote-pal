#ifndef SOTE_VIEW_SETUP_H
#define SOTE_VIEW_SETUP_H

#include "view_transform.h"

/* The view that is drawn. viewProjectPoint uses it too, for the place of a point on the screen. */
typedef struct View {
    ViewTransform transform;    /* 0x000 */
    Mat4 projection;            /* 0x0C0 */
    unsigned short wScale;      /* 0x100 */
    float fieldOfView;          /* 0x104, in degrees */
    float aspect;               /* 0x108 */
    float near;                 /* 0x10C */
    float far;                  /* 0x110 */
} View;

extern View gView;

/* Result codes of viewProjectPoint */
#define PROJECT_BEHIND 0        /* behind the camera, or just before it */
#define PROJECT_OFF_SCREEN 1    /* in front of the camera, outside the viewport */
#define PROJECT_ON_SCREEN 2     /* in front of the camera and inside the viewport, at any distance */

void starsDraw(const View *camera, unsigned short *picture);
void mat4TransformHomogeneous(Vec4 out, const Vec3 v, const Mat4 m);
int viewProjectPoint(const Vec3 point, Vec3 screen);
float viewPixelAspect(void);
void renderInit(void);
struct DrawNode *renderGetRoot(void);
void viewSetProjection(float fieldOfView, float aspect, float near, float far);
void mat4ToFixed(short *out, const Mat4 m);
void transformToFixed(short *out, const Mat4x3 m);
void mat4FromFixed(Mat4 out, short *in);
void func_800BB488(int unused0, int unused1, int unused2, int unused3);
void mat4Print(const Mat4 m);
void viewPackMatrices(View *view);
void viewUpdate(void);
void renderPackView(void);

#endif
