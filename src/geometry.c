#include "angles.h"
#include "numbers.h"
#include "render_nodes.h"
#include "resource.h"
#include "transform.h"
#include "view_transform.h"

/*
 * Vectors, matrices and angles, and access to the nodes and meshes of a level.
 *
 * guess: a single object for 0x8000EA00..0x80011987. After 0x8000EC80 and before 0x80010EC0 no object
 * can begin, because at every function the code or its constants are unaligned. The other aligned starts lie within
 * groups of related functions.
 */

#define PI 3.14159265358979323846
#define NEAR_ZERO(x) ((x) < 0.0001f && (x) >= -0.0001f)

/* Angles in degrees. */

void sinCosDegrees(float angle, float *sine, float *cosine)
{
    float radians = angle * PI / 180.0;

    *cosine = cosFloat(radians);
    *sine = sinFloat(radians);
}

/* Returns the arcsine of x in degrees using a polynomial approximation. */
float asinDegrees(float x)
{
    float unitRemainder;
    float original;
    float angle;
    float x2, x3, x5, x7, x9;
    int complement;

    if (x > 0.999999f) {
        return 90.0f;
    }
    if (x < -0.999999f) {
        return -90.0f;
    }

    if (x < 0.70710678f && x > -0.70710678f) {
        complement = 0;
    } else {
        complement = 1;
        original = x;
        if (x < 0.0f) {
            unitRemainder = 1.0f - x * x;
            x = -sqrtf(unitRemainder);
        } else {
            unitRemainder = 1.0f - x * x;
            x = sqrtf(unitRemainder);
        }
    }

    if (x < 0.001f && x > -0.001f) {
        angle = x;
    } else {
        x2 = x * x;
        x3 = x * x2;
        x5 = x3 * x2;
        x7 = x5 * x2;
        x9 = x7 * x2;
        angle = x + x3 * (1.0f / 6.0f) + x5 * 0.075f + x7 * (5.0f / 112.0f) + x9 * 0.047446f;
    }
    angle = angle * 180.0f / PI;
    if (complement) {
        if (original < 0.0f) {
            angle = -90.0f - angle;
        } else {
            angle = 90.0f - angle;
        }
    }
    return angle;
}

float acosDegrees(float x)
{
    return 90.0f - asinDegrees(x);
}

/* The angle of (x, y) in degrees, all the way round. x near 0 is tested first, so (0, 0) gives 90. */
float atan2Degrees(float y, float x)
{
    float angle;
    float ax, ay, t;
    float t2, t3, t5, t7, t9;
    int complement;

    if (NEAR_ZERO(x)) {
        angle = 90.0f;
    } else if (NEAR_ZERO(y)) {
        angle = 0.0f;
    } else {
        complement = 0;
        ay = y < 0 ? -y : y;
        ax = x < 0 ? -x : x;
        if (ay > ax) {
            complement = 1;
            t = ax / ay;
        } else {
            t = ay / ax;
        }
        if (NEAR_ZERO(t)) {
            angle = 0.0f;
        } else {
            t2 = t * t;
            t3 = t * t2;
            t5 = t3 * t2;
            t7 = t5 * t2;
            t9 = t7 * t2;
            angle = (t - t3 * (1.0f / 3.0f) + t5 * 0.2f - t7 * (1.0f / 7.0f) + t9 * 0.063235f)
                    * 180.0f / PI;
        }
        if (complement) {
            angle = 90.0f - angle;
        }
    }
    if (x < -0.0001f) {
        angle = 180.0f - angle;
    }
    if (y < -0.0001f) {
        angle = -angle;
    }
    return angle;
}

/* Vectors. */

void vec2Scale(Vec2 out, float scale, const Vec2 v)
{
    out[0] = v[0] * scale;
    out[1] = v[1] * scale;
}

float vec2Length(const Vec2 v)
{
    return sqrtf(v[0] * v[0] + v[1] * v[1]);
}

/* Normalizes a 2D vector in place if its length is at least 0.0001. */
void vec2Normalize(Vec2 v)
{
    float length = vec2Length(v);

    if (length >= 0.0001f) {
        v[0] /= length;
        v[1] /= length;
    }
}

float vec2DistanceSquared(const Vec2 a, const Vec2 b)
{
    float dx = a[0] - b[0];
    float dy = a[1] - b[1];

    return dx * dx + dy * dy;
}

void vec3Set(Vec3 v, float x, float y, float z)
{
    v[0] = x;
    v[1] = y;
    v[2] = z;
}

void vec3Copy(Vec3 out, const Vec3 v)
{
    out[0] = v[0];
    out[1] = v[1];
    out[2] = v[2];
}

void vec3Negate(Vec3 out, const Vec3 v)
{
    out[0] = -v[0];
    out[1] = -v[1];
    out[2] = -v[2];
}

int vec3Equal(const Vec3 a, const Vec3 b)
{
    if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2]) {
        return 1;
    }
    return 0;
}

void vec3Add(Vec3 out, const Vec3 a, const Vec3 b)
{
    out[0] = a[0] + b[0];
    out[1] = a[1] + b[1];
    out[2] = a[2] + b[2];
}

void vec3Subtract(Vec3 out, const Vec3 a, const Vec3 b)
{
    out[0] = a[0] - b[0];
    out[1] = a[1] - b[1];
    out[2] = a[2] - b[2];
}

float vec3Dot(const Vec3 a, const Vec3 b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

float vec3Length(const Vec3 v)
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

float vec3DistanceSquared(const Vec3 a, const Vec3 b)
{
    float dx = a[0] - b[0];
    float dy = a[1] - b[1];
    float dz = a[2] - b[2];

    return dx * dx + dy * dy + dz * dz;
}

float vec2Distance(const Vec2 a, const Vec2 b)
{
    Vec2 delta;

    delta[0] = b[0] - a[0];
    delta[1] = b[1] - a[1];
    return sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
}

float vec3Distance(const Vec3 a, const Vec3 b)
{
    Vec3 delta;

    delta[0] = b[0] - a[0];
    delta[1] = b[1] - a[1];
    delta[2] = b[2] - a[2];
    return sqrtf(delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2]);
}

/* Normalizes a 3D vector in place if its length is at least 0.0001. */
void vec3Normalize(Vec3 v)
{
    float length = vec3Length(v);

    if (length >= 0.0001f) {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
}

/* The temporary lets out alias either input. */
void vec3Cross(Vec3 out, const Vec3 a, const Vec3 b)
{
    Vec3 result;

    result[0] = a[1] * b[2] - a[2] * b[1];
    result[1] = a[2] * b[0] - a[0] * b[2];
    result[2] = a[0] * b[1] - a[1] * b[0];
    out[0] = result[0];
    out[1] = result[1];
    out[2] = result[2];
}

void vec3Scale(Vec3 out, float scale, const Vec3 v)
{
    out[0] = v[0] * scale;
    out[1] = v[1] * scale;
    out[2] = v[2] * scale;
}

/* Computes base + scale * v. */
void vec3AddScaled(Vec3 out, const Vec3 base, float scale, const Vec3 v)
{
    out[0] = base[0] + v[0] * scale;
    out[1] = base[1] + v[1] * scale;
    out[2] = base[2] + v[2] * scale;
}

/* Matrices. */

/* Writes the first three entries of row in a 4x4 matrix. */
void mat4SetRowVec3(Mat4 m, int row, const Vec3 v)
{
    m[row][0] = v[0];
    m[row][1] = v[1];
    m[row][2] = v[2];
}

/* Reads the first three entries of row from a 4x4 matrix. */
void mat4GetRowVec3(const Mat4 m, int row, Vec3 v)
{
    v[0] = m[row][0];
    v[1] = m[row][1];
    v[2] = m[row][2];
}

void mat4Copy(Mat4 out, const Mat4 m)
{
    int i, j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            out[i][j] = m[i][j];
        }
    }
}

/* The multiply routines expand every row and copy the inputs that may alias out. In place that is only m. */

#define PRODUCT(a, b, r, c) \
    ((b)[0][c] * (a)[r][0] + (b)[1][c] * (a)[r][1] + \
     (b)[2][c] * (a)[r][2] + (b)[3][c] * (a)[r][3])

#define MULTIPLY_ROW(out, a, b, r) \
    (out)[r][0] = PRODUCT(a, b, r, 0); \
    (out)[r][1] = PRODUCT(a, b, r, 1); \
    (out)[r][2] = PRODUCT(a, b, r, 2); \
    (out)[r][3] = PRODUCT(a, b, r, 3)

#define MULTIPLY(out, a, b) \
    MULTIPLY_ROW(out, a, b, 0); MULTIPLY_ROW(out, a, b, 1); \
    MULTIPLY_ROW(out, a, b, 2); MULTIPLY_ROW(out, a, b, 3)

/* Multiplies two 4x4 matrices (a * b); out may alias either input. */
void mat4Multiply(Mat4 out, const Mat4 a, const Mat4 b)
{
    Mat4 left, right;

    COPY_MATRIX(left, a);
    COPY_MATRIX(right, b);
    MULTIPLY(out, left, right);
}

/* Replaces m with left * m. */
void mat4PreMultiply(Mat4 m, const Mat4 left)
{
    Mat4 right;

    COPY_MATRIX(right, m);
    MULTIPLY(m, left, right);
}

/* Replaces m with m * right. */
void mat4PostMultiply(Mat4 m, const Mat4 right)
{
    Mat4 left;

    COPY_MATRIX(left, m);
    MULTIPLY(m, left, right);
}

/* Invert a rigid transform into a separate matrix. Transpose the rotation and undo the translation. */
void mat4InverseRigid(Mat4 out, const Mat4 m)
{
    float x, y, z;

    out[0][1] = m[1][0];
    out[0][2] = m[2][0];
    out[1][2] = m[2][1];
    out[1][0] = m[0][1];
    out[2][0] = m[0][2];
    out[2][1] = m[1][2];
    out[0][0] = m[0][0];
    out[1][1] = m[1][1];
    out[2][2] = m[2][2];
    out[0][3] = out[1][3] = out[2][3] = 0.0f;
    out[3][3] = 1.0f;

    x = m[3][0];
    y = m[3][1];
    z = m[3][2];
    out[3][0] = -(x * m[0][0] + y * m[0][1] + m[0][2] * z);
    out[3][1] = -(x * m[1][0] + y * m[1][1] + m[1][2] * z);
    out[3][2] = -(x * m[2][0] + y * m[2][1] + m[2][2] * z);
}

#define DOT_XY(v, m, c) ((m)[0][c] * (v)[0] + (m)[1][c] * (v)[1])

/* Transforms a 3D direction vector by the upper 3x3 part of m; out may alias v. */
void mat4TransformDirection(Vec3 out, const Vec3 v, const Mat4 m)
{
    Vec3 result;

    result[0] = DOT_XY(v, m, 0) + m[2][0] * v[2];
    result[1] = DOT_XY(v, m, 1) + m[2][1] * v[2];
    result[2] = DOT_XY(v, m, 2) + m[2][2] * v[2];
    out[0] = result[0];
    out[1] = result[1];
    out[2] = result[2];
}

/* Transforms a 3D point by m, including translation; out may alias v. */
void mat4TransformPoint(Vec3 out, const Vec3 v, const Mat4 m)
{
    Vec3 result;

    result[0] = DOT_XY(v, m, 0) + m[2][0] * v[2] + m[3][0];
    result[1] = DOT_XY(v, m, 1) + m[2][1] * v[2] + m[3][1];
    result[2] = DOT_XY(v, m, 2) + m[2][2] * v[2] + m[3][2];
    out[0] = result[0];
    out[1] = result[1];
    out[2] = result[2];
}

void vec4Set(Vec4 v, float x, float y, float z, float w)
{
    v[0] = x;
    v[1] = y;
    v[2] = z;
    v[3] = w;
}

void vec4Scale(Vec4 out, float scale, const Vec4 v)
{
    out[0] = v[0] * scale;
    out[1] = v[1] * scale;
    out[2] = v[2] * scale;
    out[3] = v[3] * scale;
}

#define DOT_COLUMN4(v, m, c) \
    ((m)[0][c] * (v)[0] + (m)[1][c] * (v)[1] + (m)[2][c] * (v)[2] + (m)[3][c] * (v)[3])

/* Multiplies row vector v by 4x4 matrix m; out may alias v. */
void mat4Transform4(Vec4 out, const Vec4 v, const Mat4 m)
{
    Vec4 result;

    result[0] = DOT_COLUMN4(v, m, 0);
    result[1] = DOT_COLUMN4(v, m, 1);
    result[2] = DOT_COLUMN4(v, m, 2);
    result[3] = DOT_COLUMN4(v, m, 3);
    out[0] = result[0];
    out[1] = result[1];
    out[2] = result[2];
    out[3] = result[3];
}

/* Splits m into a position and three angles in degrees, the input of mat4FromPose. */
void mat4ToPose(const Mat4 m, Pose *placement)
{
    Vec3 row1, row2, negRow0, flat, side;
    float length;
    float angle;  /* also holds the cosine for the pitch and roll calculations */
    float sideLength;

    placement->position[0] = m[3][0];
    placement->position[1] = m[3][1];
    placement->position[2] = m[3][2];
    row1[0] = m[1][0];
    row1[1] = m[1][1];
    row1[2] = m[1][2];
    row2[0] = m[2][0];
    row2[1] = m[2][1];
    row2[2] = m[2][2];
    negRow0[0] = -m[0][0];
    negRow0[1] = -m[0][1];
    negRow0[2] = -m[0][2];

    flat[0] = row1[0];
    flat[1] = row1[1];
    flat[2] = 0.0f;
    length = vec3Length(flat);

    if (length < 0.001) {
        angle = acosDegrees(-negRow0[0]);
        if (negRow0[1] < 0.0f) {
            angle = -angle;
        }
        placement->angles[2] = angle;
        placement->angles[0] = 0.0f;
    } else {
        angle = acosDegrees(flat[1] / length);
        if (row1[0] > 0.0f) {
            angle = -angle;
        }
        placement->angles[0] = angle;
    }

    if (length < 0.001) {
        placement->angles[1] = 90.0f;
    } else {
        angle = (flat[0] * row1[0] + flat[1] * row1[1] + flat[2] * row1[2]) / length;
        if (angle >= 1.0f) {
            placement->angles[1] = 0.0f;
        } else {
            placement->angles[1] = acosDegrees(angle);
        }
    }
    if (row1[2] < 0.0f) {
        placement->angles[1] = -placement->angles[1];
    }

    side[0] = -flat[1];
    side[1] = flat[0];
    side[2] = 0.0f;
    sideLength = vec3Length(side);

    if (length >= 0.001) {
        angle = (side[0] * negRow0[0] + side[1] * negRow0[1] + side[2] * negRow0[2]) / sideLength;
        if (angle >= 1.0f) {
            placement->angles[2] = 0.0f;
        } else if (angle <= -1.0f) {
            placement->angles[2] = 180.0f;
        } else {
            placement->angles[2] = acosDegrees(angle);
        }
    }
    if (negRow0[2] < 0.0f) {
        placement->angles[2] = -placement->angles[2];
    }
}

/* Transforms and planes. */

/* Sets the upper 3x3 rotation from yaw, pitch and roll in degrees; row 3 and column 3 stay as they are. */
void mat4SetAngles(Mat4 out, float yaw, float pitch, float roll)
{
    float sinYaw, cosYaw;
    float sinPitch, cosPitch;
    float sinRoll, cosRoll;
    float cosYawCosRoll, cosYawSinRoll, sinYawCosRoll, sinYawSinRoll;

    sinCosDegrees(yaw, &sinYaw, &cosYaw);
    sinCosDegrees(pitch, &sinPitch, &cosPitch);
    sinCosDegrees(roll, &sinRoll, &cosRoll);

    cosYawCosRoll = cosYaw * cosRoll;
    cosYawSinRoll = cosYaw * sinRoll;
    sinYawCosRoll = sinYaw * cosRoll;
    sinYawSinRoll = sinYaw * sinRoll;

    out[0][0] = cosYawCosRoll - sinYawSinRoll * sinPitch;
    out[0][1] = cosYawSinRoll * sinPitch + sinYawCosRoll;
    out[0][2] = -sinRoll * cosPitch;
    out[1][0] = -sinYaw * cosPitch;
    out[1][1] = cosYaw * cosPitch;
    out[1][2] = sinPitch;
    out[2][0] = sinYawCosRoll * sinPitch + cosYawSinRoll;
    out[2][1] = sinYawSinRoll - cosYawCosRoll * sinPitch;
    out[2][2] = cosRoll * cosPitch;
}

/* Builds a 3x3 rotation matrix from yaw, pitch and roll in degrees. */
void mat3FromAngles(Mat3 out, float yaw, float pitch, float roll)
{
    float sinYaw, cosYaw;
    float sinPitch, cosPitch;
    float sinRoll, cosRoll;
    float cosYawCosRoll, cosYawSinRoll, sinYawCosRoll, sinYawSinRoll;

    sinCosDegrees(yaw, &sinYaw, &cosYaw);
    sinCosDegrees(pitch, &sinPitch, &cosPitch);
    sinCosDegrees(roll, &sinRoll, &cosRoll);

    cosYawCosRoll = cosYaw * cosRoll;
    cosYawSinRoll = cosYaw * sinRoll;
    sinYawCosRoll = sinYaw * cosRoll;
    sinYawSinRoll = sinYaw * sinRoll;

    out[0][0] = cosYawCosRoll - sinYawSinRoll * sinPitch;
    out[0][1] = cosYawSinRoll * sinPitch + sinYawCosRoll;
    out[0][2] = -sinRoll * cosPitch;
    out[1][0] = -sinYaw * cosPitch;
    out[1][1] = cosYaw * cosPitch;
    out[1][2] = sinPitch;
    out[2][0] = sinYawCosRoll * sinPitch + cosYawSinRoll;
    out[2][1] = sinYawSinRoll - cosYawCosRoll * sinPitch;
    out[2][2] = cosRoll * cosPitch;
}

/* Builds a 4x4 rotation matrix from yaw, pitch and roll in degrees, with zero translation. */
void mat4FromAngles(Mat4 out, float yaw, float pitch, float roll)
{
    out[3][0] = 0.0f;
    out[3][1] = 0.0f;
    out[3][2] = 0.0f;
    out[0][3] = 0.0f;
    out[1][3] = 0.0f;
    out[2][3] = 0.0f;
    out[3][3] = 1.0f;
    mat4SetAngles(out, yaw, pitch, roll);
}

void mat4FromPose(Mat4 out, const Pose *placement)
{
    out[3][0] = placement->position[0];
    out[3][1] = placement->position[1];
    out[3][2] = placement->position[2];
    out[0][3] = 0.0f;
    out[1][3] = 0.0f;
    out[2][3] = 0.0f;
    out[3][3] = 1.0f;
    mat4SetAngles(out, placement->angles[0], placement->angles[1], placement->angles[2]);
}

void mat4Scaling(Mat4 out, float x, float y, float z)
{
    out[0][1] = 0.0f;
    out[0][2] = 0.0f;
    out[0][3] = 0.0f;
    out[1][0] = 0.0f;
    out[1][2] = 0.0f;
    out[1][3] = 0.0f;
    out[2][0] = 0.0f;
    out[2][1] = 0.0f;
    out[0][0] = x;
    out[1][1] = y;
    out[2][2] = z;
    out[2][3] = 0.0f;
    out[3][0] = 0.0f;
    out[3][1] = 0.0f;
    out[3][2] = 0.0f;
    out[3][3] = 1.0f;
}

void mat4Translation(Mat4 out, float x, float y, float z)
{
    out[0][0] = 1.0f;
    out[1][1] = 1.0f;
    out[2][2] = 1.0f;
    out[0][1] = 0.0f;
    out[0][2] = 0.0f;
    out[0][3] = 0.0f;
    out[1][0] = 0.0f;
    out[1][2] = 0.0f;
    out[1][3] = 0.0f;
    out[2][0] = 0.0f;
    out[2][1] = 0.0f;
    out[2][3] = 0.0f;
    out[3][0] = x;
    out[3][1] = y;
    out[3][2] = z;
    out[3][3] = 1.0f;
}

/* Rotation by angle degrees about the unit axis (x, y, z), so zz is 1 - xx - yy. An axis near z or -z counts as it. */
void mat4FromAxis(Mat4 out, float angle, float x, float y, float z)
{
    float cosine, sine;
    float versine;
    float xy, yz, zx;
    float xSine, ySine, zSine;
    float xx, yy, zz;
    float divisor;
    float yyCosine, xxCosine;

    sinCosDegrees(angle, &sine, &cosine);

    if (z >= 0.999f) {
        out[0][0] = cosine;
        out[1][1] = cosine;
        out[0][1] = sine;
        out[1][0] = -sine;
        out[0][2] = 0.0f;
        out[1][2] = 0.0f;
        out[2][0] = 0.0f;
        out[2][1] = 0.0f;
        out[2][2] = 1.0f;
    } else if (z <= -0.999f) {
        out[0][0] = cosine;
        out[1][1] = cosine;
        out[0][1] = -sine;
        out[1][0] = sine;
        out[0][2] = 0.0f;
        out[1][2] = 0.0f;
        out[2][0] = 0.0f;
        out[2][1] = 0.0f;
        out[2][2] = 1.0f;
    } else {
        versine = 1.0f - cosine;
        xy = x * y;
        yz = z * y;
        zx = z * x;
        xSine = sine * x;
        ySine = sine * y;
        zSine = sine * z;
        yy = y * y;
        xx = x * x;
        yyCosine = cosine * yy;
        xxCosine = cosine * xx;
        zz = 1.0f - xx - yy;
        divisor = 1.0f - zz;
        out[0][0] = (xxCosine * zz + yyCosine) / divisor + xx;
        out[1][1] = (yyCosine * zz + xxCosine) / divisor + yy;
        out[2][2] = zz + xxCosine + yyCosine;
        out[0][1] = versine * xy + zSine;
        out[1][0] = versine * xy - zSine;
        out[0][2] = versine * zx - ySine;
        out[1][2] = versine * yz + xSine;
        out[2][0] = versine * zx + ySine;
        out[2][1] = versine * yz - xSine;
    }

    out[3][0] = 0.0f;
    out[3][1] = 0.0f;
    out[3][2] = 0.0f;
    out[0][3] = 0.0f;
    out[1][3] = 0.0f;
    out[2][3] = 0.0f;
    out[3][3] = 1.0f;
}

/* Rotates by angle degrees about the unit axis (x, y, z) and then applies right. */
void mat4RotateFirst(Mat4 out, float angle, float x, float y, float z, const Mat4 right)
{
    Mat4 rotation;

    mat4FromAxis(rotation, angle, x, y, z);
    mat4Multiply(out, rotation, right);
}

void mat4Identity(Mat4 out)
{
    out[0][0] = 1.0f;
    out[1][1] = 1.0f;
    out[2][2] = 1.0f;
    out[3][3] = 1.0f;
    out[0][1] = 0.0f;
    out[0][2] = 0.0f;
    out[0][3] = 0.0f;
    out[1][0] = 0.0f;
    out[1][2] = 0.0f;
    out[1][3] = 0.0f;
    out[2][0] = 0.0f;
    out[2][1] = 0.0f;
    out[2][3] = 0.0f;
    out[3][0] = 0.0f;
    out[3][1] = 0.0f;
    out[3][2] = 0.0f;
}

/* Applies left and then rotates by angle degrees about the unit axis (x, y, z). */
void mat4RotateAfter(Mat4 out, const Mat4 left, float angle, float x, float y, float z)
{
    Mat4 rotation;

    mat4FromAxis(rotation, angle, x, y, z);
    mat4Multiply(out, left, rotation);
}

/* Scaling followed by m. */
void mat4ScaleFirst(Mat4 out, float x, float y, float z, const Mat4 m)
{
    out[0][0] = m[0][0] * x;
    out[0][1] = m[0][1] * x;
    out[0][2] = m[0][2] * x;
    out[0][3] = m[0][3] * x;
    out[1][0] = m[1][0] * y;
    out[1][1] = m[1][1] * y;
    out[1][2] = m[1][2] * y;
    out[1][3] = m[1][3] * y;
    out[2][0] = m[2][0] * z;
    out[2][1] = m[2][1] * z;
    out[2][2] = m[2][2] * z;
    out[2][3] = m[2][3] * z;
    out[3][0] = m[3][0];
    out[3][1] = m[3][1];
    out[3][2] = m[3][2];
    out[3][3] = m[3][3];
}

/* Translation followed by m. */
void mat4TranslateFirst(Mat4 out, float x, float y, float z, const Mat4 m)
{
    out[0][0] = m[0][0];
    out[0][1] = m[0][1];
    out[0][2] = m[0][2];
    out[0][3] = m[0][3];
    out[1][0] = m[1][0];
    out[1][1] = m[1][1];
    out[1][2] = m[1][2];
    out[1][3] = m[1][3];
    out[2][0] = m[2][0];
    out[2][1] = m[2][1];
    out[2][2] = m[2][2];
    out[2][3] = m[2][3];
    out[3][0] = x * m[0][0] + y * m[1][0] + z * m[2][0] + m[3][0];
    out[3][1] = x * m[0][1] + y * m[1][1] + z * m[2][1] + m[3][1];
    out[3][2] = x * m[0][2] + y * m[1][2] + z * m[2][2] + m[3][2];
    out[3][3] = x * m[0][3] + y * m[1][3] + z * m[2][3] + m[3][3];
}

/* Plane through three points: unit normal, then its dot product with a. The normal stays short if they are almost
 * on a line. */
void planeFromPoints(Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c)
{
    Vec3 ab, bc;
    float *normal = plane;
    float *distance = &plane[3];
    const float *point = a;

    ab[0] = b[0] - point[0];
    ab[1] = b[1] - point[1];
    ab[2] = b[2] - point[2];
    bc[0] = c[0] - b[0];
    bc[1] = c[1] - b[1];
    bc[2] = c[2] - b[2];
    vec3Cross(normal, ab, bc);
    vec3Normalize(normal);
    *distance = normal[0] * point[0] + normal[1] * point[1] + normal[2] * point[2];
}

/* Plane with the given normal through point. */
void planeThroughPoint(Vec4 plane, const Vec3 normal, const Vec3 point)
{
    plane[0] = normal[0];
    plane[1] = normal[1];
    plane[2] = normal[2];
    vec3Normalize(plane);
    plane[3] = plane[0] * point[0] + plane[1] * point[1] + plane[2] * point[2];
}

/* Sets the rotation of a node from yaw, pitch and roll in degrees, leaving its position. */
void nodeSetAngles(Node *object, float yaw, float pitch, float roll)
{
    mat3FromAngles(object->state.transform, yaw, pitch, roll);
    object->flags |= NODE_TRANSFORM_CHANGED;
}

/* Nodes and meshes. */

/* Sets the translation row of a node's transform and marks it changed. */
void nodeSetPosition(Node *node, float x, float y, float z)
{
    node->state.transform[3][0] = x;
    node->state.transform[3][1] = y;
    node->state.transform[3][2] = z;
    node->flags |= NODE_TRANSFORM_CHANGED;
}

/* Copy the first three columns, including the translation row, and mark the transform changed. */
void nodeSetMatrix(Node *node, const Mat4 m)
{
    node->state.transform[0][0] = m[0][0];
    node->state.transform[0][1] = m[0][1];
    node->state.transform[0][2] = m[0][2];
    node->state.transform[1][0] = m[1][0];
    node->state.transform[1][1] = m[1][1];
    node->state.transform[1][2] = m[1][2];
    node->state.transform[2][0] = m[2][0];
    node->state.transform[2][1] = m[2][1];
    node->state.transform[2][2] = m[2][2];
    node->state.transform[3][0] = m[3][0];
    node->state.transform[3][1] = m[3][1];
    node->state.transform[3][2] = m[3][2];
    node->flags |= NODE_TRANSFORM_CHANGED;
}

/* The original holds this routine twice. */
#define GET_TRANSFORM_ROW(m, node, row, w) \
    (m)[row][0] = (node)->state.transform[row][0]; \
    (m)[row][1] = (node)->state.transform[row][1]; \
    (m)[row][2] = (node)->state.transform[row][2]; \
    (m)[row][3] = (w)

/* Copies a node's 4x3 transform into a 4x4 matrix. */
void nodeGetMatrix(const Node *node, Mat4 m)
{
    GET_TRANSFORM_ROW(m, node, 0, 0.0f);
    GET_TRANSFORM_ROW(m, node, 1, 0.0f);
    GET_TRANSFORM_ROW(m, node, 2, 0.0f);
    GET_TRANSFORM_ROW(m, node, 3, 1.0f);
}

/* Duplicate of nodeGetMatrix present in the original binary. */
void nodeCopyMatrix(const Node *node, Mat4 m)
{
    GET_TRANSFORM_ROW(m, node, 0, 0.0f);
    GET_TRANSFORM_ROW(m, node, 1, 0.0f);
    GET_TRANSFORM_ROW(m, node, 2, 0.0f);
    GET_TRANSFORM_ROW(m, node, 3, 1.0f);
}

/* Sets the active child index of a choice node. */
void nodeSelect(Node *node, int selected)
{
    node->state.selected = selected;
}

/* Returns the active child index of a choice node. */
int nodeGetSelected(const Node *node)
{
    return node->state.selected;
}

int nodeGetType(const Node *node)
{
    return node->type;
}

int nodeCountChildren(const Node *node)
{
    return node->count;
}

/* Returns the child node at index, or null if node is null. */
Node *nodeGetChild(const Node *node, int index)
{
    if (node == 0) {
        return 0;
    }
    return node->list.children[index];
}

/* Returns the number of primitives (triangles, quads or strips) in a mesh. */
int meshGetPrimitiveCount(const Mesh *mesh)
{
    return mesh->primitiveCount;
}

int meshGetPrimitiveType(const Mesh *mesh)
{
    return mesh->primitiveType;
}

/* Returns the array of vertex counts per strip for a strip mesh. */
int *meshGetStripLengths(const Mesh *mesh)
{
    return mesh->stripLengths;
}

/* guess: set selects a vertex set. Any value but 0 yields null pointers. */
void meshGetVertices(const Mesh *mesh, int set, void **vertices, unsigned short **indices)
{
    if (set == 0) {
        *vertices = gLevelVertices;
        *indices = mesh->indices;
    } else {
        *vertices = 0;
        *indices = 0;
    }
}

/* Copies a mesh's axis-aligned bounding box (minimum, then maximum) into bounds. */
void meshGetBounds(const Mesh *mesh, float bounds[2][3])
{
    bounds[0][0] = mesh->bounds[0][0];
    bounds[0][1] = mesh->bounds[0][1];
    bounds[0][2] = mesh->bounds[0][2];
    bounds[1][0] = mesh->bounds[1][0];
    bounds[1][1] = mesh->bounds[1][1];
    bounds[1][2] = mesh->bounds[1][2];
}

int nodeCountMeshes(const Node *node)
{
    return node->count;
}

Mesh *nodeGetMesh(const Node *node, int index)
{
    return node->list.meshes[index];
}

/* All three callers pass 1. Other values leave the texture alone. */
void surfaceSetTexture(Surface *surface, int index, void *texture)
{
    if (index == 1) {
        surface->texture = texture;
    }
}

/* View transforms. */

/* Invert a rigid transform in place and turn its axes: y becomes -z, z becomes y. */
void mat4ToView(Mat4 m)
{
    float x, y, z;
    Mat4 copy;

    COPY_MATRIX(copy, m);
    m[1][0] = copy[0][1];
    m[2][0] = copy[0][2];
    m[0][2] = -copy[1][0];
    m[1][2] = -copy[1][1];
    m[2][2] = -copy[1][2];
    m[0][1] = copy[2][0];
    m[1][1] = copy[2][1];
    m[2][1] = copy[2][2];
    x = m[3][0];
    y = m[3][1];
    z = m[3][2];
    m[3][0] = -(x * m[0][0] + y * m[1][0] + m[2][0] * z);
    m[3][1] = -(x * m[0][1] + y * m[1][1] + m[2][1] * z);
    m[3][2] = -(x * m[0][2] + y * m[1][2] + m[2][2] * z);
}

/* Sets the parent placement of a view transform and updates its view matrix. */
void viewSetParentPose(ViewTransform *transform, const Vec3 position, const Vec3 angles)
{
    mat4FromAngles(transform->parent, angles[0], angles[1], angles[2]);
    mat4SetRowVec3(transform->parent, 3, position);
    mat4Multiply(transform->view, transform->parent, transform->local);
    mat4ToView(transform->view);
}

/* Sets the local placement of a view transform and updates its view matrix. */
void viewSetLocalPose(ViewTransform *transform, const Vec3 position, const Vec3 angles)
{
    mat4FromAngles(transform->local, angles[0], angles[1], angles[2]);
    mat4SetRowVec3(transform->local, 3, position);
    mat4Multiply(transform->view, transform->parent, transform->local);
    mat4ToView(transform->view);
}

/* Reads position and angles from the local matrix of a view transform. */
void viewGetLocalPose(const ViewTransform *transform, Vec3 position, Vec3 angles)
{
    Pose pose;

    mat4ToPose(transform->local, &pose);
    position[0] = pose.position[0];
    position[1] = pose.position[1];
    position[2] = pose.position[2];
    angles[0] = pose.angles[0];
    angles[1] = pose.angles[1];
    angles[2] = pose.angles[2];
}

/*
 * guess: the local view setter takes each source row once. Each column
 * selects both sides of one load/store pair (0x80011888..0x80011914).
 */
#define COPY_COORDINATE(out, in, index) \
    { \
        const int column = (index); \
        (out)[column] = (in)[column]; \
    }

#define SET_LOCAL_ROW(out, values) \
    { \
        const float *row = (values); \
        COPY_COORDINATE(out, row, 0); \
        COPY_COORDINATE(out, row, 1); \
        COPY_COORDINATE(out, row, 2); \
        COPY_COORDINATE(out, row, 3); \
    }

/* Copies a matrix into transform->local and updates its view matrix. */
void viewSetLocalMatrix(ViewTransform *transform, const Mat4 local)
{
    const Vec4 *parent;
    const Vec4 *placement;
    Vec4 *view = transform->view;

    SET_LOCAL_ROW(transform->local[0], local[0]);
    SET_LOCAL_ROW(transform->local[1], local[1]);
    SET_LOCAL_ROW(transform->local[2], local[2]);
    SET_LOCAL_ROW(transform->local[3], local[3]);

    parent = transform->parent;
    placement = transform->local;
    mat4Multiply(view, parent, placement);
    mat4ToView(view);
}

/*
 * Put the low byte of value into the high byte of the flags and return it there.
 * guess: every parameter but node and value is unused, and value is read through
 * the low half of its big-endian argument slot (0x80011940..0x80011958).
 * The camera passes a full word at 0x8007C9E8.
 */
short nodeSetVisible(Node *node, int index, int value, int unused3, int unused4)
{
    short bits;
    unsigned int address = (unsigned int)((unsigned char *)&value + sizeof(short));

    node->flags &= ~NODE_VISIBLE;
    bits = (unsigned int)*(short *)address << 8;
    node->flags |= bits;
    return bits;
}

/* Visibility occupies the high byte. guess: index was an argument in the original declaration. */
short nodeGetVisible(const Node *node, int index)
{
    short value = node->flags >> 8;

    return value;
}
