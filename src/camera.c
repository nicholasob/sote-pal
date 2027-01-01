#include "angles.h"
#include "camera.h"
#include "frame_time.h"
#include "input.h"
#include "numbers.h"
#include "render.h"
#include "transform.h"
#include "trooper.h"
#include "view_setup.h"

/*
 * The cameras of a level, the move from one to another, and the camera that the player turns by hand.
 *
 * guess: the camera pointers, indices and manual control flag belong here.
 */

Camera *gCameras = 0;
Camera *gCamera = 0;
int gCameraIndex = 0;
int gCameraUpdated = 0;         /* set once the selected camera supplies a view after a switch */
short gOrbitCameraOn = 0;

/* The origin of the view, the camera that is turned by hand, and the movement from one camera to another. */
Vec3 gViewOrigin;
float gOrbitCameraDistance;     /* orbit distance from subject in manual camera mode, clamped to 10..300 */
short gOrbitCameraIndex;        /* camera slot controlled by the manual orbit mode (CAMERA_AROUND) */
float gOrbitCameraYaw;          /* yaw angle in degrees of the manual orbit camera */
float gOrbitCameraPitch;        /* pitch angle in degrees of the manual orbit camera, clamped to -85..85 */
CameraMove gCameraMove;         /* active camera transition state between two cameras */

/* Snapshot made by cameraSaveState and restored by cameraRestoreState. */
int gCameraSavedActive[CAMERA_COUNT];
Mat4 gCameraSavedMatrices[CAMERA_COUNT];
CameraMove gCameraSavedMove;
int gCameraSavedIndex;
int gCameraSavedUpdated;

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

/* Resets camera state, transition state and view origin after loading a level. */
void cameraReset(void)
{
    short i;

    /* Disable slots that have no subject in the loaded level. */
    for (i = 0; i < CAMERA_COUNT; i++) {
        if (gCameras[i].subject == 0) {
            gCameras[i].kind = VIEW_OFF;
        }
    }
    gCamera = gCameras;
    gCameraIndex = 0;
    gCameraMove.unk0 = 0;
    gCameraMove.from = 0;
    gCameraMove.to = 0;
    gCameraMove.time = 0.0f;
    gCameraMove.duration = 10.0f;
    MAT4_IDENTITY(gCameraMove.matrix);
    gCameraMove.unk68[0] = 0.0f;
    gCameraMove.unk68[1] = 0.0f;
    gCameraMove.unk68[2] = 0.0f;
    gCameraMove.lookKind = PLACE_MATRIX;
    gCameraMove.lookAt = 0;
    gViewOrigin[0] = 0.0f;
    gViewOrigin[1] = 0.0f;
    gViewOrigin[2] = 0.0f;
}

/* Attaches a camera slot to a subject transform and sets its tracking mode (VIEW_*). */
void cameraSetSubject(short index, short kind, void *subject, short subjectKind)
{
    gCameras[index].subjectKind = subjectKind;
    gCameras[index].kind = kind;
    gCameras[index].subject = subject;
}

/* Sets the place of a camera along the axes of its subject, and a rotation on top of the subject's. */
void cameraSetOffset(short index, float x, float y, float z, float yaw, float pitch, float roll)
{
    gCameras[index].offset[0] = x;
    gCameras[index].offset[1] = y;
    gCameras[index].offset[2] = z;
    gCameras[index].turn[0] = yaw;
    gCameras[index].turn[1] = pitch;
    gCameras[index].turn[2] = roll;
}

/* Sets the world-space offset added to a camera's look-at target point. */
void cameraSetLookOffset(short index, float x, float y, float z)
{
    gCameras[index].lookOffset[0] = x;
    gCameras[index].lookOffset[1] = y;
    gCameras[index].lookOffset[2] = z;
}

/* Assigns the look-at target and its storage kind (PLACE_*) for a camera slot. */
void cameraSetTarget(short index, void *lookAt, short lookKind)
{
    gCameras[index].lookKind = lookKind;
    gCameras[index].lookAt = lookAt;
}

/* Sets the node that this camera hides. It is shown while the view moves from or to this camera. */
void cameraSetHiddenNode(short index, Node *node)
{
    gCameras[index].node = node;
}

/* Points a camera slot at an area pointer so cameraUpdate tracks that area. */
void cameraSetArea(short index, struct Area **area)
{
    gCameras[index].area = area;
}

int cameraIsActive(short index)
{
    return gCameras[index].active;
}

#define LOOKS_AT_SOMETHING(camera) ((camera).kind == VIEW_LOOK_2 || (camera).kind == VIEW_LOOK_3)

/* Starts a move from the camera in use to another one. */
void cameraMoveTo(short index, float duration)
{
    if (gCameraIndex != NO_CAMERA && index != gCameraIndex) {
        gCameras[index].active = 1;
        gCameraMove.from = gCameraIndex;
        gCameraMove.to = index;
        gCameraMove.time = 0.0f;
        gCameraMove.duration = duration;
        gCameraIndex = NO_CAMERA;
        mat4Copy(gCameraMove.matrix, gCameras[gCameraMove.from].matrix);
        gCameraMove.lookAt = 0;
        if (LOOKS_AT_SOMETHING(gCameras[gCameraMove.from])
            && LOOKS_AT_SOMETHING(gCameras[gCameraMove.to])
            && gCameras[gCameraMove.from].lookAt == gCameras[gCameraMove.to].lookAt) {
            gCameraMove.lookAt = gCameras[gCameraMove.from].lookAt;
            gCameraMove.lookKind = gCameras[gCameraMove.from].lookKind;
        }
    }
}

/* Switches to a camera at once, or to none. */
void cameraSwitch(short index)
{
    if (gCameraIndex != NO_CAMERA) {
        gCameras[gCameraIndex].active = 0;
    }
    if (index == NO_CAMERA) {
        gCameraIndex = index;
        return;
    }
    gCameraIndex = index;
    gCamera = &gCameras[index];
    gCameras[gCameraIndex].active = 1;
    gCameraUpdated = 0;
}

/* Looks from one point to another. Nothing but the position changes if they are the same. */
void cameraLookAt(const Vec3 from, const Vec3 to, Mat4 out, Pose *pose, float roll)
{
    float length;
    Vec3 direction;
    /* guess: normalization and direction thresholds named separately in the 0x50-byte frame. */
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
        mat4FromPose(out, pose);
    }
}

/* Advances the move by one frame and sets the view. */
void cameraUpdateMove(ViewTransform *output)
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

    mat4ToPose(gCameras[gCameraMove.from].matrix, &from);
    mat4ToPose(gCameras[gCameraMove.to].matrix, &to);
    COPY3(fromTurn, gCameras[gCameraMove.from].turn);
    COPY3(toTurn, gCameras[gCameraMove.to].turn);
    part = gCameraMove.time / gCameraMove.duration;
    mat4ToPose(gCameraMove.matrix, &pose);
    SUBTRACT3(pose.position, to.position, from.position);
    vec3AddScaled(pose.position, from.position, part, pose.position);
    /* Either blend Euler angles smoothly or keep aiming at a target shared by both cameras. */
    if (gCameraMove.lookAt == 0) {
        if (part > 0.0f) {
            SUBTRACT3(difference, from.angles, gCameraMove.fromAngles);
            /* Keep each endpoint's yaw and roll continuous across the wrap from one frame to the next. */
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
            SUBTRACT3(difference, to.angles, gCameraMove.toAngles);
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
        COPY3(gCameraMove.fromAngles, from.angles);
        COPY3(gCameraMove.toAngles, to.angles);
        SUBTRACT3(pose.angles, to.angles, from.angles);
        vec3AddScaled(pose.angles, from.angles, part, pose.angles);
        mat4FromPose(gCameraMove.matrix, &pose);
    } else if (gCameraMove.lookKind == PLACE_POSE) {
        cameraLookAt(pose.position, gCameraMove.lookAt, gCameraMove.matrix, &pose, pose.angles[2]);
    } else if (gCameraMove.lookKind == PLACE_MATRIX) {
        COPY_MATRIX(look, (*(Mat4 *)gCameraMove.lookAt));
        cameraLookAt(pose.position, look[3], gCameraMove.matrix, &pose, pose.angles[2]);
    } else {
        if (gCameraMove.lookKind == PLACE_NODE_3) {
            nodeCopyMatrix(gCameraMove.lookAt, look);
        } else {
            nodeCopyMatrix(gCameraMove.lookAt, look);
        }
        cameraLookAt(pose.position, look[3], gCameraMove.matrix, &pose, pose.angles[2]);
    }

    areaSetCurrentAt(gCameraMove.matrix[3]);
    COPY_MATRIX(view, gCameraMove.matrix);
    SUBTRACT3(view[3], view[3], gViewOrigin);
    viewSetLocalMatrix(output, view);
    if (gCameras[gCameraMove.from].node != 0) {
        SHOW_NODE(gCameras[gCameraMove.from].node);
    }
    if (gCameras[gCameraMove.to].node != 0) {
        SHOW_NODE(gCameras[gCameraMove.to].node);
    }

    gCameraMove.time += gFrameSeconds;
    if (gCameraMove.time >= gCameraMove.duration) {
        gRefreshAreas = 1;
        if (gCameras[gCameraMove.to].node != 0) {
            HIDE_NODE(gCameras[gCameraMove.to].node);
        }
        cameraSwitch(gCameraMove.to);
        gCameras[gCameraMove.from].active = 0;
    }
}

/* Matrix of the move, or of the camera in use. */
void cameraGetMatrix(Mat4 out)
{
    if (gCameraIndex == NO_CAMERA) {
        COPY_MATRIX(out, gCameraMove.matrix);
    } else {
        COPY_MATRIX(out, gCamera->matrix);
    }
}

/* Places every camera in use and sets the view from the current one. */
void cameraUpdate(ViewTransform *output)
{
    short i;
    Camera *camera;
    Vec3 offset;
    Vec3 turn;
    Vec3 target;
    Mat4 *subjectMatrix;
    Pose *subjectPose;
    Node *subjectNode;
    Pose pose;
    Mat4 matrix;
    Mat4 look;

    for (i = 0; i < CAMERA_COUNT; i++) {
        camera = &gCameras[i];
        if (camera->kind != VIEW_OFF && camera->active) {
            if (camera->subjectKind == PLACE_MATRIX) {
                subjectMatrix = camera->subject;
                COPY_MATRIX(camera->matrix, (*subjectMatrix));
            } else if (camera->subjectKind == PLACE_POSE) {
                subjectPose = camera->subject;
                mat4FromPose(camera->matrix, subjectPose);
            } else if (camera->subjectKind == PLACE_NODE_3) {
                subjectNode = camera->subject;
                nodeCopyMatrix(subjectNode, camera->matrix);
            } else if (camera->subjectKind == PLACE_NODE_2) {
                subjectNode = camera->subject;
                nodeGetMatrix(subjectNode, camera->matrix);
            }

            COPY3(offset, camera->offset);
            if (!IS_ZERO(offset)) {
                mat4TransformDirection(offset, offset, camera->matrix);
                camera->matrix[3][0] += offset[0];
                camera->matrix[3][1] += offset[1];
                camera->matrix[3][2] += offset[2];
            }
            COPY3(turn, camera->turn);
            if (!IS_ZERO(turn)) {
                mat4FromAngles(matrix, turn[0], turn[1], turn[2]);
                mat4PreMultiply(camera->matrix, matrix);
            }

            /* Turn the cameras that look at something to their target or the watched trooper. */
            if (camera->kind == VIEW_LOOK_2 || camera->kind == VIEW_LOOK_3 || camera->kind == VIEW_LOOK_4) {
                mat4ToPose(camera->matrix, &pose);
                if (camera->lookKind == PLACE_POSE) {
                    target[0] = ((Pose *)camera->lookAt)->position[0] + camera->lookOffset[0];
                    target[1] = ((Pose *)camera->lookAt)->position[1] + camera->lookOffset[1];
                    target[2] = ((Pose *)camera->lookAt)->position[2] + camera->lookOffset[2];
                } else {
                    if (camera->lookKind == PLACE_MATRIX) {
                        COPY_MATRIX(look, (*(Mat4 *)camera->lookAt));
                    } else if (camera->lookKind == PLACE_NODE_3) {
                        nodeCopyMatrix(camera->lookAt, look);
                    } else {
                        nodeGetMatrix(camera->lookAt, look);
                    }
                    target[0] = look[3][0] + camera->lookOffset[0];
                    target[1] = look[3][1] + camera->lookOffset[1];
                    target[2] = look[3][2] + camera->lookOffset[2];
                    if (camera->kind == VIEW_LOOK_4) {
                        STRETCH(0);
                        STRETCH(1);
                        STRETCH(2);
                    }
                    if (gWatchedTrooper != 0) {
                        vec3Copy(target, gWatchedTrooper->matrix[3]);
                        target[2] += gWatchedHeightOffset;
                    }
                }
                cameraLookAt(camera->matrix[3], target, camera->matrix, &pose, pose.angles[2]);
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

    /* Apply either the active camera transition or the current camera to the view transform. */
    if (gCameraIndex == NO_CAMERA) {
        cameraUpdateMove(output);
    } else {
        if (gCameraUpdated == 0) {
            gCameraUpdated = 1;
        }
        if (gCamera->area != 0) {
            areaSetCurrent(*gCamera->area, gCamera->matrix[3]);
        } else {
            areaSetCurrentAt(gCamera->matrix[3]);
        }
        COPY_MATRIX(matrix, gCamera->matrix);
        SUBTRACT3(matrix[3], matrix[3], gViewOrigin);
        viewSetLocalMatrix(output, matrix);
    }
}

/* Enables, disables or toggles the manual orbit camera (CAMERA_AROUND, returning to CAMERA_BEHIND). */
void orbitCameraEnable(short on)
{
    short current = gOrbitCameraOn;

    if (on == ORBIT_CAMERA_TOGGLE) {
        on = !gOrbitCameraOn;
    }
    if (on != current) {
        gOrbitCameraOn = on;
        if (on) {
            gOrbitCameraIndex = CAMERA_AROUND;
            gOrbitCameraYaw = 0.0f;
            gOrbitCameraPitch = 75.0f;
            gOrbitCameraDistance = 100.0f;
            cameraSwitch(gOrbitCameraIndex);
        } else {
            cameraSwitch(CAMERA_BEHIND);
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

/* Orbits the manual overview camera around its subject with the D-pad (up/down pitch, left/right distance). */
void orbitCameraMove(int *area)
{
    Mat4 matrix;
    Vec3 offset;

    if (gOrbitCameraOn != 0) {
        if (KEY(PAD_UP)) {
            gOrbitCameraPitch += 90.0 * gFrameSeconds;
            CLAMP(gOrbitCameraPitch, -85.0f, 85.0f);
        }
        if (KEY(PAD_DOWN)) {
            gOrbitCameraPitch -= 90.0 * gFrameSeconds;
            CLAMP(gOrbitCameraPitch, -85.0f, 85.0f);
        }
        if (KEY(PAD_LEFT)) {
            gOrbitCameraDistance -= 100.0 * gFrameSeconds;
            CLAMP(gOrbitCameraDistance, 10.0f, 300.0f);
        }
        if (KEY(PAD_RIGHT)) {
            gOrbitCameraDistance += 100.0 * gFrameSeconds;
            CLAMP(gOrbitCameraDistance, 10.0f, 300.0f);
        }
        backgroundSetColor(0, 0, 0);
        cameraSetArea(gOrbitCameraIndex, area);
        mat4FromAngles(matrix, gOrbitCameraYaw, -gOrbitCameraPitch, 0.0f);
        offset[0] = matrix[1][0] * -gOrbitCameraDistance;
        offset[1] = matrix[1][1] * -gOrbitCameraDistance;
        offset[2] = matrix[1][2] * -gOrbitCameraDistance;
        offset[2] += 5.0;
        gCameras[gOrbitCameraIndex].offset[0] = offset[0];
        gCameras[gOrbitCameraIndex].offset[1] = offset[1];
        gCameras[gOrbitCameraIndex].offset[2] = offset[2];
        vec3Normalize(offset);
        offset[0] *= -1.0;
        offset[1] *= -1.0;
        offset[2] *= -1.0;
        gCameras[gOrbitCameraIndex].turn[0] = gOrbitCameraYaw;
        gCameras[gOrbitCameraIndex].turn[1] = -gOrbitCameraPitch;
        gCameras[gOrbitCameraIndex].turn[2] = 0.0f;
        viewSetProjection(-1.0f, -1.0f, -1.0f, -1.0f);
    }
}

/* Keeps the state of all cameras. */
void cameraSaveState(void)
{
    int i;

    for (i = 0; i < CAMERA_COUNT; i++) {
        gCameraSavedActive[i] = gCameras[i].active;
        COPY_MATRIX(gCameraSavedMatrices[i], gCameras[i].matrix);
    }
    gCameraSavedMove = gCameraMove;
    gCameraSavedIndex = gCameraIndex;
    gCameraSavedUpdated = gCameraUpdated;
}

/* Brings the cameras back, moved by an offset. */
void cameraRestoreState(const Vec3 offset)
{
    int i;

    for (i = 0; i < CAMERA_COUNT; i++) {
        gCameras[i].active = gCameraSavedActive[i];
        gCameraSavedMatrices[i][3][0] = gCameraSavedMatrices[i][3][0] + offset[0];
        gCameraSavedMatrices[i][3][1] = gCameraSavedMatrices[i][3][1] + offset[1];
        gCameraSavedMatrices[i][3][2] = gCameraSavedMatrices[i][3][2] + offset[2];
        COPY_MATRIX(gCameras[i].matrix, gCameraSavedMatrices[i]);
    }
    gCameraMove = gCameraSavedMove;
    if (gCameras[gCameraMove.from].lookAt == gCameras[gCameraMove.to].lookAt) {
        gCameraMove.lookAt = gCameras[gCameraMove.from].lookAt;
        gCameraMove.lookKind = gCameras[gCameraMove.from].lookKind;
    }
    gCameraIndex = gCameraSavedIndex;
    gCamera = &gCameras[gCameraIndex];
    gCameraUpdated = gCameraSavedUpdated;
}
