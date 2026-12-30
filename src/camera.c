#include "angles.h"
#include "input.h"
#include "area.h"
#include "camera.h"
#include "render.h"
#include "view_setup.h"
#include "target.h"
#include "troop.h"

/* guess: the camera pointers, indices and manual control flag belong here. */
Camera *D_800D1380 = 0;
Camera *D_800D1384 = 0;
int D_800D1388 = 0;
int D_800D138C = 0;
short D_800D1390 = 0;

/* Current position, angles and camera movement. */
Vec3 D_80112D00;
float D_80112D0C;               /* distance */
short D_80112D10;               /* number of the camera turned by hand */
float D_80112D14;               /* its angles */
float D_80112D18;
CameraMove D_80112D20;

/* Snapshot made by func_8000AFAC and restored by func_8000B160. */
int D_80112DA8[CAMERA_COUNT];
Mat4 D_80112DD0[CAMERA_COUNT];
CameraMove D_80113050;
int D_801130D8;
int D_801130DC;

/* guess: camera 5 is turned by hand while D_800D1390 is set, camera 7 is the usual one */
#define CAMERA_BY_HAND 5
#define CAMERA_USUAL 7
#define TOGGLE -1

extern float D_800E7378;        /* height added to its position */

#define ABS(x) ((x) < 0.0f ? -(x) : (x))
#define IS_ZERO(v) ((v)[0] == 0.0f && (v)[1] == 0.0f && (v)[2] == 0.0f)

/* Moves one part of the target along the second row, further the more that row points up or down. */
#define STRETCH(i) { \
    float slope = ABS(look[1][2]); \
    target[i] = target[i] + look[1][i] * (1.0 + 40.0 * slope); \
}

/* guess: camera initialization, poses and transitions shared a file
 * (80009A18, 80009B88 and 8000A204 are unaligned in .text and 800EA068 is
 * unaligned in .rodata. The starts 800096C0, 80009810, 8000AB00 and 8000B160 are 16-byte aligned). */
#define MAT4_IDENTITY(m) \
    (m)[0][0] = 1.0f; (m)[1][1] = 1.0f; (m)[2][2] = 1.0f; (m)[3][3] = 1.0f; \
    (m)[0][1] = 0; (m)[0][2] = 0; (m)[0][3] = 0; \
    (m)[1][0] = 0; (m)[1][2] = 0; (m)[1][3] = 0; \
    (m)[2][0] = 0; (m)[2][1] = 0; (m)[2][3] = 0; \
    (m)[3][0] = 0; (m)[3][1] = 0; (m)[3][2] = 0

void func_800095D0(void)
{
    short i;

    for (i = 0; i < CAMERA_COUNT; i++) {
        if (D_800D1380[i].subject == 0) {
            D_800D1380[i].kind = VIEW_OFF;
        }
    }
    D_800D1384 = D_800D1380;
    D_800D1388 = 0;
    D_80112D20.unk0 = 0;
    D_80112D20.from = 0;
    D_80112D20.to = 0;
    D_80112D20.time = 0.0f;
    D_80112D20.duration = 10.0f;
    MAT4_IDENTITY(D_80112D20.matrix);
    D_80112D20.unk68[0] = 0.0f;
    D_80112D20.unk68[1] = 0.0f;
    D_80112D20.unk68[2] = 0.0f;
    D_80112D20.lookKind = 0;
    D_80112D20.lookAt = 0;
    D_80112D00[0] = 0.0f;
    D_80112D00[1] = 0.0f;
    D_80112D00[2] = 0.0f;
}

void func_800096C0(short index, short kind, void *subject, short subjectKind)
{
    D_800D1380[index].subjectKind = subjectKind;
    D_800D1380[index].kind = kind;
    D_800D1380[index].subject = subject;
}

void func_80009708(short index, float x, float y, float z, float turnX, float turnY, float turnZ)
{
    D_800D1380[index].offset[0] = x;
    D_800D1380[index].offset[1] = y;
    D_800D1380[index].offset[2] = z;
    D_800D1380[index].turn[0] = turnX;
    D_800D1380[index].turn[1] = turnY;
    D_800D1380[index].turn[2] = turnZ;
}

void func_80009788(short index, float x, float y, float z)
{
    D_800D1380[index].lookOffset[0] = x;
    D_800D1380[index].lookOffset[1] = y;
    D_800D1380[index].lookOffset[2] = z;
}

void func_800097D8(short index, void *lookAt, short lookKind)
{
    D_800D1380[index].lookKind = lookKind;
    D_800D1380[index].lookAt = lookAt;
}

void func_80009810(short index, Node *node)
{
    D_800D1380[index].node = node;
}

void func_80009834(short index, struct Area **area)
{
    D_800D1380[index].area = area;
}

int func_80009858(short index)
{
    return D_800D1380[index].active;
}

#define LOOKS_AT_SOMETHING(camera) ((camera).kind == VIEW_LOOK_2 || (camera).kind == VIEW_LOOK_3)

/* Starts a move from the camera in use to another one. */
void func_8000987C(short index, float duration)
{
    if (D_800D1388 != NO_CAMERA && index != D_800D1388) {
        D_800D1380[index].active = 1;
        D_80112D20.from = D_800D1388;
        D_80112D20.to = index;
        D_80112D20.time = 0.0f;
        D_80112D20.duration = duration;
        D_800D1388 = NO_CAMERA;
        mat4Copy(D_80112D20.matrix, D_800D1380[D_80112D20.from].matrix);
        D_80112D20.lookAt = 0;
        if (LOOKS_AT_SOMETHING(D_800D1380[D_80112D20.from])
            && LOOKS_AT_SOMETHING(D_800D1380[D_80112D20.to])
            && D_800D1380[D_80112D20.from].lookAt == D_800D1380[D_80112D20.to].lookAt) {
            D_80112D20.lookAt = D_800D1380[D_80112D20.from].lookAt;
            D_80112D20.lookKind = D_800D1380[D_80112D20.from].lookKind;
        }
    }
}

/* Switches to a camera at once, or to none. */
void func_80009998(short index)
{
    if (D_800D1388 != NO_CAMERA) {
        D_800D1380[D_800D1388].active = 0;
    }
    if (index == NO_CAMERA) {
        D_800D1388 = index;
        return;
    }
    D_800D1388 = index;
    D_800D1384 = &D_800D1380[index];
    D_800D1380[D_800D1388].active = 1;
    D_800D138C = 0;
}

extern int D_800D13B0;          /* guess: set when a move has ended */

/* Looks from one point to another. Nothing but the position changes if they are the same. */
void func_80009A18(const Vec3 from, const Vec3 to, Mat4 out, Pose *pose, float roll)
{
    float length;
    Vec3 direction;
    /* guess: normalization and angular limits named separately in the 0x50-byte frame. */
    float inverseLength;
    float pitch;
    const double upper = 0.0001;
    const double lower = -0.0001;

    pose->position[0] = from[0];
    pose->position[1] = from[1];
    pose->position[2] = from[2];
    direction[0] = to[0] - from[0];
    direction[1] = to[1] - from[1];
    direction[2] = to[2] - from[2];
    length = vec3Length(direction);
    if (length > 0.0001f) {
        inverseLength = 1.0f / length;
        vec3Scale(direction, inverseLength, direction);
        pitch = asinDegrees(direction[2]);
        pose->angles[1] = pitch;
        pose->angles[2] = roll;
        if (direction[1] < upper && direction[1] > lower) {
            if (direction[0] < lower) {
                pose->angles[0] = 90.0f;
            } else if (direction[0] > upper) {
                pose->angles[0] = -90.0f;
            } else {
                pose->angles[0] = 0.0f;
            }
        } else {
            pose->angles[0] = atan2Degrees(-direction[0], direction[1]);
        }
        func_80010B54(out, pose);
    }
}

/* Advances the move by one frame and sets the view. */
void func_80009B88(ViewTransform *output)
{
    Pose from;
    Pose to;
    Pose pose;
    Vec3 fromTurn;
    Vec3 toTurn;
    Vec3 difference;
    Mat4 view;
    Mat4 look;
    float part;

    func_800105F8(D_800D1380[D_80112D20.from].matrix, &from);
    func_800105F8(D_800D1380[D_80112D20.to].matrix, &to);
    COPY3(fromTurn, D_800D1380[D_80112D20.from].turn);
    COPY3(toTurn, D_800D1380[D_80112D20.to].turn);
    part = D_80112D20.time / D_80112D20.duration;
    func_800105F8(D_80112D20.matrix, &pose);
    SUBTRACT3(pose.position, to.position, from.position);
    vec3AddScaled(pose.position, from.position, part, pose.position);
    if (D_80112D20.lookAt == 0) {
        if (part > 0.0f) {
            SUBTRACT3(difference, from.angles, D_80112D20.fromAngles);
            /* The first and the last angle take the short way round. */
            if (difference[0] > 180.0f) {
                from.angles[0] -= 360.0f;
            }
            if (difference[0] < -180.0f) {
                from.angles[0] += 360.0f;
            }
            if (difference[2] > 180.0f) {
                from.angles[2] -= 360.0f;
            }
            if (difference[2] < -180.0f) {
                from.angles[2] += 360.0f;
            }
            SUBTRACT3(difference, to.angles, D_80112D20.toAngles);
            if (difference[0] > 180.0f) {
                to.angles[0] -= 360.0f;
            }
            if (difference[0] < -180.0f) {
                to.angles[0] += 360.0f;
            }
            if (difference[2] > 180.0f) {
                to.angles[2] -= 360.0f;
            }
            if (difference[2] < -180.0f) {
                to.angles[2] += 360.0f;
            }
        } else {
            SUBTRACT3(difference, to.angles, from.angles);
            if (difference[0] > 180.0f) {
                to.angles[0] -= 360.0f;
            }
            if (difference[0] < -180.0f) {
                to.angles[0] += 360.0f;
            }
            if (difference[2] > 180.0f) {
                to.angles[2] -= 360.0f;
            }
            if (difference[2] < -180.0f) {
                to.angles[2] += 360.0f;
            }
        }
        COPY3(D_80112D20.fromAngles, from.angles);
        COPY3(D_80112D20.toAngles, to.angles);
        SUBTRACT3(pose.angles, to.angles, from.angles);
        vec3AddScaled(pose.angles, from.angles, part, pose.angles);
        func_80010B54(D_80112D20.matrix, &pose);
    } else if (D_80112D20.lookKind == PLACE_POSE) {
        func_80009A18(pose.position, D_80112D20.lookAt, D_80112D20.matrix, &pose, pose.angles[2]);
    } else if (D_80112D20.lookKind == PLACE_MATRIX) {
        COPY_MATRIX(look, (*(Mat4 *)D_80112D20.lookAt));
        func_80009A18(pose.position, look[3], D_80112D20.matrix, &pose, pose.angles[2]);
    } else {
        if (D_80112D20.lookKind == PLACE_NODE_3) {
            func_80011468(D_80112D20.lookAt, look);
        } else {
            func_80011468(D_80112D20.lookAt, look);
        }
        func_80009A18(pose.position, look[3], D_80112D20.matrix, &pose, pose.angles[2]);
    }

    func_8000CD84(D_80112D20.matrix[3]);
    COPY_MATRIX(view, D_80112D20.matrix);
    SUBTRACT3(view[3], view[3], D_80112D00);
    func_8001187C(output, view);
    if (D_800D1380[D_80112D20.from].node != 0) {
        func_8001193C(D_800D1380[D_80112D20.from].node, 0, 0xFFFF, 0, 0);
    }
    if (D_800D1380[D_80112D20.to].node != 0) {
        func_8001193C(D_800D1380[D_80112D20.to].node, 0, 0xFFFF, 0, 0);
    }

    D_80112D20.time += D_80190068;
    if (D_80112D20.time >= D_80112D20.duration) {
        D_800D13B0 = 1;
        if (D_800D1380[D_80112D20.to].node != 0) {
            func_8001193C(D_800D1380[D_80112D20.to].node, 0, 0, 0, 0);
        }
        func_80009998(D_80112D20.to);
        D_800D1380[D_80112D20.from].active = 0;
    }
}

/* Matrix of the move, or of the camera in use. */
void func_8000A204(Mat4 out)
{
    if (D_800D1388 == NO_CAMERA) {
        COPY_MATRIX(out, D_80112D20.matrix);
    } else {
        COPY_MATRIX(out, D_800D1384->matrix);
    }
}

/* Places every camera in use and sets the view from the current one. */
void func_8000A370(ViewTransform *output)
{
    short i;
    Camera *camera;
    Vec3 offset;
    Vec3 turn;
    Vec3 target;
    Mat4 *subjectMatrix;        /* guess: camera->subject by its kind */
    Pose *subjectPose;
    Node *subjectNode;
    Pose pose;
    Mat4 matrix;
    Mat4 look;

    for (i = 0; i < CAMERA_COUNT; i++) {
        camera = &D_800D1380[i];
        if (camera->kind != VIEW_OFF && camera->active) {
            if (camera->subjectKind == PLACE_MATRIX) {
                subjectMatrix = camera->subject;
                COPY_MATRIX(camera->matrix, (*subjectMatrix));
            } else if (camera->subjectKind == PLACE_POSE) {
                subjectPose = camera->subject;
                func_80010B54(camera->matrix, subjectPose);
            } else if (camera->subjectKind == PLACE_NODE_3) {
                subjectNode = camera->subject;
                func_80011468(subjectNode, camera->matrix);
            } else if (camera->subjectKind == PLACE_NODE_2) {
                subjectNode = camera->subject;
                func_800113E8(subjectNode, camera->matrix);
            }

            COPY3(offset, camera->offset);
            if (!IS_ZERO(offset)) {
                mat4Rotate(offset, offset, camera->matrix);
                camera->matrix[3][0] += offset[0];
                camera->matrix[3][1] += offset[1];
                camera->matrix[3][2] += offset[2];
            }
            COPY3(turn, camera->turn);
            if (!IS_ZERO(turn)) {
                func_80010AF8(matrix, turn[0], turn[1], turn[2]);
                mat4PreMultiply(camera->matrix, matrix);
            }

            if (camera->kind == VIEW_LOOK_2 || camera->kind == VIEW_LOOK_3 || camera->kind == VIEW_LOOK_4) {
                func_800105F8(camera->matrix, &pose);
                if (camera->lookKind == PLACE_POSE) {
                    target[0] = ((Pose *)camera->lookAt)->position[0] + camera->lookOffset[0];
                    target[1] = ((Pose *)camera->lookAt)->position[1] + camera->lookOffset[1];
                    target[2] = ((Pose *)camera->lookAt)->position[2] + camera->lookOffset[2];
                } else {
                    if (camera->lookKind == PLACE_MATRIX) {
                        COPY_MATRIX(look, (*(Mat4 *)camera->lookAt));
                    } else if (camera->lookKind == PLACE_NODE_3) {
                        func_80011468(camera->lookAt, look);
                    } else {
                        func_800113E8(camera->lookAt, look);
                    }
                    target[0] = look[3][0] + camera->lookOffset[0];
                    target[1] = look[3][1] + camera->lookOffset[1];
                    target[2] = look[3][2] + camera->lookOffset[2];
                    if (camera->kind == VIEW_LOOK_4) {
                        STRETCH(0);
                        STRETCH(1);
                        STRETCH(2);
                    }
                    if (D_800E7374 != 0) {
                        vec3Copy(target, D_800E7374->matrix[3]);
                        target[2] += D_800E7378;
                    }
                }
                func_80009A18(camera->matrix[3], target, camera->matrix, &pose, pose.angles[2]);
                if (camera->kind == VIEW_LOOK_3) {
                    if (camera->subjectKind == PLACE_MATRIX) {
                        COPY_MATRIX((*(Mat4 *)camera->subject), camera->matrix);
                    } else if (camera->subjectKind == PLACE_POSE) {
                        COPY3(((Pose *)camera->subject)->angles, pose.angles);
                    }
                }
            }
        }
    }

    if (D_800D1388 == NO_CAMERA) {
        func_80009B88(output);
    } else {
        if (D_800D138C == 0) {
            D_800D138C = 1;
        }
        if (D_800D1384->area != 0) {
            func_8000C820(*D_800D1384->area, D_800D1384->matrix[3]);
        } else {
            func_8000CD84(D_800D1384->matrix[3]);
        }
        COPY_MATRIX(matrix, D_800D1384->matrix);
        SUBTRACT3(matrix[3], matrix[3], D_80112D00);
        func_8001187C(output, matrix);
    }
}

/* Turns the camera that is moved by hand on or off. */
void func_8000AB00(short on)
{
    short current = D_800D1390;

    if (on == TOGGLE) {
        on = !D_800D1390;
    }
    if (on != current) {
        D_800D1390 = on;
        if (on) {
            D_80112D10 = CAMERA_BY_HAND;
            D_80112D14 = 0.0f;
            D_80112D18 = 75.0f;
            D_80112D0C = 100.0f;
            func_80009998(D_80112D10);
        } else {
            func_80009998(CAMERA_USUAL);
        }
    }
}

#define CLAMP(x, low, high) { \
    float limit = (low); \
    if ((x) < limit) { \
        (x) = limit; \
    } \
    limit = (high); \
    if ((x) > limit) { \
        (x) = limit; \
    } \
}

/* Moves that camera around its subject with four buttons. */
void func_8000ABB8(int *value)
{
    Mat4 matrix;
    Vec3 offset;

    if (D_800D1390 != 0) {
        if (D_80114668[0].button[PAD_UP]) {
            D_80112D18 += 90.0 * D_80190068;
            CLAMP(D_80112D18, -85.0f, 85.0f);
        }
        if (D_80114668[0].button[PAD_DOWN]) {
            D_80112D18 -= 90.0 * D_80190068;
            CLAMP(D_80112D18, -85.0f, 85.0f);
        }
        if (D_80114668[0].button[PAD_LEFT]) {
            D_80112D0C -= 100.0 * D_80190068;
            CLAMP(D_80112D0C, 10.0f, 300.0f);
        }
        if (D_80114668[0].button[PAD_RIGHT]) {
            D_80112D0C += 100.0 * D_80190068;
            CLAMP(D_80112D0C, 10.0f, 300.0f);
        }
        func_800BBD20(0, 0, 0);
        func_80009834(D_80112D10, value);
        func_80010AF8(matrix, D_80112D14, -D_80112D18, 0.0f);
        offset[0] = matrix[1][0] * -D_80112D0C;
        offset[1] = matrix[1][1] * -D_80112D0C;
        offset[2] = matrix[1][2] * -D_80112D0C;
        offset[2] += 5.0;
        D_800D1380[D_80112D10].offset[0] = offset[0];
        D_800D1380[D_80112D10].offset[1] = offset[1];
        D_800D1380[D_80112D10].offset[2] = offset[2];
        vec3Normalize(offset);
        offset[0] *= -1.0;
        offset[1] *= -1.0;
        offset[2] *= -1.0;
        D_800D1380[D_80112D10].turn[0] = D_80112D14;
        D_800D1380[D_80112D10].turn[1] = -D_80112D18;
        D_800D1380[D_80112D10].turn[2] = 0.0f;
        func_800BAFFC(-1.0f, -1.0f, -1.0f, -1.0f);
    }
}

/* Keeps the state of all cameras. */
void func_8000AFAC(void)
{
    int i;

    for (i = 0; i < CAMERA_COUNT; i++) {
        D_80112DA8[i] = D_800D1380[i].active;
        COPY_MATRIX(D_80112DD0[i], D_800D1380[i].matrix);
    }
    D_80113050 = D_80112D20;
    D_801130D8 = D_800D1388;
    D_801130DC = D_800D138C;
}

/* Brings the cameras back, moved by an offset. */
void func_8000B160(const Vec3 offset)
{
    int i;

    for (i = 0; i < CAMERA_COUNT; i++) {
        D_800D1380[i].active = D_80112DA8[i];
        D_80112DD0[i][3][0] = D_80112DD0[i][3][0] + offset[0];
        D_80112DD0[i][3][1] = D_80112DD0[i][3][1] + offset[1];
        D_80112DD0[i][3][2] = D_80112DD0[i][3][2] + offset[2];
        COPY_MATRIX(D_800D1380[i].matrix, D_80112DD0[i]);
    }
    D_80112D20 = D_80113050;
    if (D_800D1380[D_80112D20.from].lookAt == D_800D1380[D_80112D20.to].lookAt) {
        D_80112D20.lookAt = D_800D1380[D_80112D20.from].lookAt;
        D_80112D20.lookKind = D_800D1380[D_80112D20.from].lookKind;
    }
    D_800D1388 = D_801130D8;
    D_800D1384 = &D_800D1380[D_800D1388];
    D_800D138C = D_801130DC;
}
