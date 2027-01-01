#include "distance.h"
#include "frame_time.h"
#include "level_state.h"
#include "random.h"
#include "scene.h"
#include "scheduler.h"
#include "screen.h"
#include "transform.h"
#include "view_setup.h"
#include "os/processor.h"

/*
 * The clock of the frame and random numbers, then calculations for planes, triangles and what the camera sees.
 *
 * guess: the clock and view calculations share a file. Their constants meet at 800EEDA8, inside a 16-byte alignment
 * unit.
 */

/* Frame durations are in seconds. The scheduler uses microseconds. */

double gFixedFrameTime = -1.0;
int gResetFrameTime = 0;        /* when nonzero, frameTimeMeasure resets the clock on the next frame */
unsigned char gRandomSeeded = 0;    /* nonzero once randomNumber has initialized its seed from the cycle counter */
/* guess: an unused pointer to the most recent counter sample.
 * The address is known. Nothing establishes the original pointer type. */
unsigned long long *D_800E7FA0 = &gTimeCounter;

unsigned long long gTimeCounter;
double gFrameSeconds;
double gTime;
double gPreviousTime;
int gFrameNumber;

/* Returns a random integer. The first call takes the seed from the counter.
 * The low 32 bits wrap. Negating the most negative 32-bit integer leaves its bit pattern unchanged. */
int randomNumber(void)
{
    static int seed;            /* 0x80190084 */

    if (!gRandomSeeded) {
        seed = counterRead();
        gRandomSeeded = 1;
    }
    seed = (int)(seed * 1103515245U + 12345U);
    if (seed < 0) {
        return (int)(0U - seed);
    }
    return seed;
}

double gLastTimeRead;           /* seconds value computed and returned by the last timeRead call */

/* The time in seconds. */
double timeRead(void)
{
    gTimeCounter = counterRead();
    gLastTimeRead = (float)CYCLES_TO_USEC(gTimeCounter) / 1000000.0f;
    return gLastTimeRead;
}

/* Starts the frame count and gives the first frame a duration. */
void frameTimeStart(void)
{
    if (gFixedFrameTime <= 0.0) {
        gFrameSeconds = 0.05f;
        gTime = timeRead();
        gPreviousTime = gTime - gFrameSeconds;
    } else {
        gFrameSeconds = gFixedFrameTime;
    }
    gFrameNumber = 0;
}

/* Fixes the frame duration in seconds; non-positive values restore real-time measurement. */
void frameTimeFix(double duration)
{
    gFixedFrameTime = duration;
}

/* Once per frame: how long it took, at least 20 ms, or the fixed step. After gResetFrameTime the clock starts again.
 * Measured steps have no upper limit here. sequence.c fixes the step and level loading restores the clock. */
void frameTimeMeasure(void)
{
    if (gResetFrameTime) {
        counterResetHigh();
        gAudioNextTime = gSchedulerPreviousTime = gSchedulerTime = CYCLES_TO_USEC(counterRead());
        gPreviousTime = gTime = timeRead();
        gFrameSeconds = 0.02;
        gResetFrameTime = 0;
    } else if (gFixedFrameTime <= 0.0) {
        gTime = timeRead();
        gFrameSeconds = gTime - gPreviousTime;
        if (gFrameSeconds < 0.02) {
            gFrameSeconds = 0.02;
        }
        gPreviousTime = gTime;
    } else {
        gFrameSeconds = gFixedFrameTime;
        gPreviousTime = gTime;
        gTime += gFrameSeconds;
    }
    gFrameNumber++;
}

/* Empty in PAL. bossSeesTarget and bossSetState pass an actor kind or boss name. */
void debugPrintTag(int unused)
{
}

/* The point of a plane that is nearest to point. The plane is a unit normal and its dot product with a point on it. */
void planeNearestPoint(const Vec4 plane, const Vec3 point, Vec3 foot)
{
    float dot, distance;

    dot = point[0] * plane[0] + point[1] * plane[1] + point[2] * plane[2];
    distance = plane[3] - dot;
    foot[0] = plane[0] * distance;
    foot[1] = plane[1] * distance;
    foot[2] = plane[2] * distance;
    foot[0] += point[0];
    foot[1] += point[1];
    foot[2] += point[2];
}

/* The point of the line from a to b that is nearest to point. If the two are almost one, that is a. */
void segmentNearestPoint(const Vec3 point, const Vec3 a, const Vec3 b, Vec3 nearest)
{
    float lengthSquared;
    Vec3 edge;
    float pointDot, startDot;
    float t;

    edge[0] = b[0] - a[0];
    edge[1] = b[1] - a[1];
    edge[2] = b[2] - a[2];
    pointDot = point[0] * edge[0] + point[1] * edge[1] + point[2] * edge[2];
    startDot = a[0] * edge[0] + a[1] * edge[1] + a[2] * edge[2];
    lengthSquared = edge[0] * edge[0] + edge[1] * edge[1] + edge[2] * edge[2];
    if (lengthSquared <= 0.001) {
        nearest[0] = a[0];
        nearest[1] = a[1];
        nearest[2] = a[2];
        return;
    }
    t = (pointDot - startDot) / lengthSquared;
    if (t <= 0.0f) {
        nearest[0] = a[0];
        nearest[1] = a[1];
        nearest[2] = a[2];
    } else if (t >= 1.0f) {
        nearest[0] = b[0];
        nearest[1] = b[1];
        nearest[2] = b[2];
    } else {
        nearest[0] = edge[0] * t;
        nearest[1] = edge[1] * t;
        nearest[2] = edge[2] * t;
        nearest[0] = nearest[0] + a[0];
        nearest[1] = nearest[1] + a[1];
        nearest[2] = nearest[2] + a[2];
    }
}

/* Signed distance from the point to the plane along its unit normal. */
float planeDistance(const Vec4 plane, const Vec3 point)
{
    float dot;

    dot = point[0] * plane[0] + point[1] * plane[1] + point[2] * plane[2];
    return plane[3] - dot;
}

/* Height of a plane at the x and y of point. */
float planeHeightAt(const Vec4 plane, const Vec3 point)
{
    float dot, height;

    dot = point[0] * plane[0] + point[1] * plane[1] + point[2] * plane[2];
    height = (plane[3] - dot) / plane[2];
    return point[2] + height;
}

float vec2Cross(const Vec2 a, const Vec2 b)
{
    return a[0] * b[1] - a[1] * b[0];
}

/* Tells whether a point lies in a triangle seen along the z axis, for either winding. */
int pointInTriangleXY(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c)
{
    Vec3 ab, bc, ca;
    Vec3 toA, toB, toC;
    float sideAB, sideBC, sideCA;

    ab[0] = b[0] - a[0];
    ab[1] = b[1] - a[1];
    ab[2] = b[2] - a[2];
    bc[0] = c[0] - b[0];
    bc[1] = c[1] - b[1];
    bc[2] = c[2] - b[2];
    ca[0] = a[0] - c[0];
    ca[1] = a[1] - c[1];
    ca[2] = a[2] - c[2];
    toA[0] = a[0] - point[0];
    toA[1] = a[1] - point[1];
    toA[2] = a[2] - point[2];
    toB[0] = b[0] - point[0];
    toB[1] = b[1] - point[1];
    toB[2] = b[2] - point[2];
    toC[0] = c[0] - point[0];
    toC[1] = c[1] - point[1];
    toC[2] = c[2] - point[2];
    sideAB = vec2Cross(ab, toA);
    sideBC = vec2Cross(bc, toB);
    sideCA = vec2Cross(ca, toC);

    if (sideAB > 0.0f) {
        if (sideBC >= 0.0f && sideCA >= 0.0f) {
            return 1;
        }
        return 0;
    }
    if (sideAB < 0.0f) {
        if (sideBC <= 0.0f && sideCA <= 0.0f) {
            return 1;
        }
        return 0;
    }
    if (sideBC > 0.0f) {
        if (sideCA >= 0.0f) {
            return 1;
        }
        return 0;
    }
    if (sideBC < 0.0f) {
        if (sideCA <= 0.0f) {
            return 1;
        }
        return 0;
    }
    return 1;
}

/* The same for four corners, as the triangles abd and bcd. */
int pointInQuadXY(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c, const Vec3 d)
{
    int inside;

    inside = pointInTriangleXY(point, a, b, d) || pointInTriangleXY(point, b, c, d);
    return inside;
}

/* Order of two strings: -1, 0 or 1. */
int stringCompare(const unsigned char *a, const unsigned char *b)
{
    while (*a != 0) {
        if (*b == 0) {
            return 1;
        }
        if (*a < *b) {
            return -1;
        }
        if (*a > *b) {
            return 1;
        }
        a++;
        b++;
    }
    if (*b == 0) {
        return 0;
    }
    return -1;
}

/* guess: a macro. The loads at 0x800BA118 match only if the three assignments stand on one line. */
#define VEC3_COPY(out, v) ((out)[0] = (v)[0], (out)[1] = (v)[1], (out)[2] = (v)[2])

/* Tells whether a sphere can be outside the view, and hides or shows its node. */
int nodeCullSphere(const Vec3 point, float radius, Node *node)
{
    return nodeCullSphereAngle(point, radius, node, 0, 0.342f); /* cos(70 deg) */
}

/*
 * Returns 0 and shows the node if the sphere is nearer to the camera than three radii, whatever the height, or if its
 * center, left or right edge is within the angle whose cosine is limit. Otherwise returns 1 and hides the node.
 */
int nodeCullSphereAngle(const Vec3 point, float radius, Node *node, int unused, float limit)
{
    Mat4 camera;
    Vec3 toCenter;
    Vec3 direction;
    Vec3 forward;
    Vec3 up;
    Vec3 side;
    int outside = 1;
    float distanceSquared;

    if (radius < 0.0) {
        radius = -radius;
    }
    mat4FromPose(camera, &gLevelState.camera);
    toCenter[0] = point[0] - camera[3][0];
    toCenter[1] = point[1] - camera[3][1];
    toCenter[2] = point[2] - camera[3][2];
    VEC3_COPY(forward, camera[1]);
    vec3Normalize(forward);
    up[0] = 0.0f;
    up[1] = 0.0f;
    up[2] = 1.0f;
    vec3Cross(side, forward, up);
    vec3Normalize(side);

    distanceSquared = vec2DistanceSquared(point, camera[3]);
    if (distanceSquared < (radius * 3.0f) * (radius * 3.0f)) {
        outside = 0;
    }
    if (outside) {
        VEC3_COPY(direction, toCenter);
        if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > 0.0) {
            vec3Normalize(direction);
            if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > limit) {
                outside = 0;
            }
        }
    }
    if (outside) {
        vec3AddScaled(direction, toCenter, radius, side);
        if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > 0.0) {
            vec3Normalize(direction);
            if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > limit) {
                outside = 0;
            }
        }
    }
    if (outside) {
        vec3AddScaled(direction, toCenter, -radius, side);
        if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > 0.0) {
            vec3Normalize(direction);
            if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > limit) {
                outside = 0;
            }
        }
    }

    if (node != 0) {
        if (outside) {
            HIDE_NODE(node);
        } else {
            SHOW_NODE(node);
        }
    }
    return outside;
}

/*
 * Shows one of the detail levels below a node. The levels are the last children that are groups with a
 * single mesh node; the children before them are searched in turn.
 */
void nodeShowDetailBelow(Node *node, int level)
{
    Node *child;
    int i;
    int index;
    int failed;
    int levels;
    int count;

    if (node != 0 && (nodeGetType(node) & NODE_CHILDREN)) {
        count = nodeCountChildren(node);
        failed = 0;
        levels = 0;
        for (i = count - 1; i >= 0 && !failed; i--) {
            child = nodeGetChild(node, i);
            if (nodeGetType(child) == NODE_GROUP && nodeCountChildren(child) == 1 &&
                nodeGetType(nodeGetChild(child, 0)) == NODE_MESHES) {
                levels++;
            } else {
                failed = 1;
            }
        }
        if (levels >= 2 && level < levels) {
            for (i = 0; i < levels; i++) {
                index = count - levels + i;
                child = nodeGetChild(node, index);
                if (i == level) {
                    SHOW_NODE(child);
                } else {
                    HIDE_NODE(child);
                }
            }
        } else {
            levels = 0;
        }
        for (i = 0; i < count - levels; i++) {
            child = nodeGetChild(node, i);
            if (nodeGetType(child) & NODE_CHILDREN) {
                nodeShowDetailBelow(child, level);
            }
        }
    }
}

/* Finds the detail level for the distance to the camera and shows it. A negative distance ends the list. */
int nodeShowDetail(const Vec3 point, Node *node, const float *distances, int flags)
{
    float distanceSquared;
    int level;
    int count;
    int i;
    Node *child;

    if (distances == 0 || distances[0] < 0.0f) {
        return -1;
    }
    distanceSquared = vec3DistanceSquared(point, gLevelState.camera.position);
    level = 0;
    while (distances[level] >= 0.0f && distances[level] * distances[level] < distanceSquared) {
        level++;
    }
    if (node != 0) {
        if (flags & DETAIL_NESTED) {
            nodeShowDetailBelow(node, level);
        } else if (flags & DETAIL_CHILDREN) {
            if (nodeGetType(node) & NODE_CHILDREN) {
                count = nodeCountChildren(node);
                if (level >= count - 1) {
                    level = count - 1;
                }
                for (i = 0; i < count; i++) {
                    child = nodeGetChild(node, i);
                    if (i == level) {
                        SHOW_NODE(child);
                    } else {
                        HIDE_NODE(child);
                    }
                }
            }
        }
    }
    return level;
}

/* Selects a detail level in the node and in every selecting node below the part that it chooses. */
void nodeSelectBelow(Node *node, int level)
{
    int type;
    int count;
    int i;

    if (node == 0) {
        return;
    }
    type = nodeGetType(node);
    if (type & NODE_CHILDREN) {
        count = nodeCountChildren(node);
        if (count > 0) {
            if (type == NODE_CHOICE) {
                i = level;
                if (i >= count) {
                    i = count - 1;
                }
                nodeSelect(node, i);
                nodeSelectBelow(nodeGetChild(node, i), level);
            } else {
                for (i = 0; i < count; i++) {
                    nodeSelectBelow(nodeGetChild(node, i), level);
                }
            }
        }
    }
}

/* The same as nodeShowDetail for selecting nodes. */
int nodeSelectDetail(const Vec3 point, Node *node, const float *distances)
{
    float distanceSquared;
    int level;

    if (distances == 0 || distances[0] < 0.0f) {
        return -1;
    }
    distanceSquared = vec3DistanceSquared(point, gLevelState.camera.position);
    level = 0;
    while (distances[level] >= 0.0f && distances[level] * distances[level] < distanceSquared) {
        level++;
    }
    nodeSelectBelow(node, level);
    return level;
}

/* guess: 16 unused bytes between the double at 80190088 and the view
 * matrix. Four floats and two doubles occupy the same interval. */
unsigned char D_80190090[16];
Mat4 gViewProjectMatrix; /* camera-relative coordinates (with swapped axes) to clip space */

/* Transforms a point to homogeneous coordinates. */
void mat4TransformHomogeneous(Vec4 out, const Vec3 v, const Mat4 m)
{
    out[0] = m[0][0] * v[0] + m[1][0] * v[1] + m[2][0] * v[2] + m[3][0];
    out[1] = m[0][1] * v[0] + m[1][1] * v[1] + m[2][1] * v[2] + m[3][1];
    out[2] = m[0][2] * v[0] + m[1][2] * v[1] + m[2][2] * v[2] + m[3][2];
    out[3] = m[0][3] * v[0] + m[1][3] * v[1] + m[2][3] * v[2] + m[3][3];
}

/* Rotates by the transposed matrix, which is the inverse of a rotation. */
void mat4RotateTranspose(Vec4 out, const Vec3 v, const Mat4 m)
{
    out[0] = m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2];
    out[1] = m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2];
    out[2] = m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2];
    out[3] = 1.0f;
}

/* Projects a point to the screen and returns PROJECT_*. Behind the camera it leaves screen as it is. */
int viewProjectPoint(const Vec3 point, Vec3 screen)
{
    static float viewTime = -1000000.0f;    /* gPreviousTime rounded to float at the last matrix update */
    int width, height;
    int result;
    Vec4 clip;
    Vec3 offset;
    Mat4 view;
    Mat4 product;

    if (gPreviousTime > viewTime) {
        viewTime = gPreviousTime;
        mat4Multiply(product, gView.transform.parent, gView.transform.local);
        view[3][3] = 1.0f;
        view[0][0] = product[0][0];
        view[0][1] = product[2][0];
        view[0][2] = -product[1][0];
        view[1][0] = product[0][2];
        view[1][1] = product[2][2];
        view[1][2] = -product[1][2];
        view[2][0] = -product[0][1];
        view[2][1] = -product[2][1];
        view[2][2] = product[1][1];
        view[3][0] = 0.0f;
        view[3][1] = 0.0f;
        view[3][2] = 0.0f;
        view[0][3] = 0.0f;
        view[1][3] = 0.0f;
        view[2][3] = 0.0f;
        mat4Multiply(gViewProjectMatrix, view, gView.projection);
    }

    offset[0] = -point[0];
    offset[1] = -point[2];
    offset[2] = point[1];
    offset[0] += gLevelState.camera.position[0];
    offset[1] += gLevelState.camera.position[2];
    offset[2] -= gLevelState.camera.position[1];
    width = gScreenModes[gScreenMode].width;
    height = gScreenModes[gScreenMode].height;
    mat4TransformHomogeneous(clip, offset, gViewProjectMatrix);
    if (clip[3] < -0.01) {
        screen[0] = (clip[0] / clip[3] + 1.0f) * (width / 2);
        screen[1] = (1.0f - clip[1] / clip[3]) * (height / 2);
        screen[2] = clip[2] / clip[3];
        if (screen[0] <= 0 || screen[0] >= width || screen[1] <= 0 || screen[1] >= height) {
            return PROJECT_OFF_SCREEN;
        }
        return PROJECT_ON_SCREEN;
    }
    return PROJECT_BEHIND;
}

unsigned int gCounterHigh = 0;  /* upper 32 bits of the 64-bit cycle counter, incremented on 32-bit wrap */
unsigned int gCounterLastLow = 0;   /* previous 32-bit hardware count compared in counterRead to detect wraparound */

#pragma pack(1)
typedef struct Misaligned {
    char pad;
    int value;
} Misaligned;
#pragma pack()

/* guess: stops the game on purpose, by writing to address 1. */
void debugTrap(void)
{
    ((Misaligned *)0)->value = 1;
}

/* The counter with 64 bits. It must be read at least once per overflow of the lower half. */
unsigned long long counterRead(void)
{
    unsigned int count = cpuGetCount();
    unsigned int high;

    if (count < gCounterLastLow) {
        gCounterHigh++;
    }
    gCounterLastLow = count;
    high = gCounterHigh;
    return ((unsigned long long)high << 32) + count;
}

/* Resets the upper 32-bit overflow counter of the 64-bit cycle clock. */
void counterResetHigh(void)
{
    gCounterHigh = 0;
}

/* scale * |x| to the power, at most limit, with the sign of x. */
float signedPower(float x, int power, float scale, float limit)
{
    float result;
    int negative = 1;

    if (x > 0.0f) {
        negative = 0;
    } else {
        x = -x;
    }
    result = x;
    while (power > 1) {
        result *= x;
        power--;
    }
    result *= scale;
    if (result > limit) {
        result = limit;
    }
    if (negative) {
        return -result;
    }
    return result;
}
