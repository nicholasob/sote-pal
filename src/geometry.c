#include "angles.h"
#include "vector.h"
#include "matrix.h"
#include "object.h"
#include "transform.h"
#include "view_transform.h"

/*
 * guess: the name, and a single object for 0x8000EA00..0x80011987. After 0x8000EC80 and
 * before 0x80010EC0 no object can begin, because at every function the code or its
 * constants are unaligned. The other aligned starts lie within groups of related functions.
 */

#define PI 3.14159265358979323846
#define NEAR_ZERO(x) ((x) < 0.0001f && (x) >= -0.0001f)

extern float sqrtf(float value);
extern float sinFloat(float radians);
extern float cosFloat(float radians);

/* guess: a separate record, only the word at 8 is known. */
typedef struct Unk800115C4 {
    char unk0[8];
    void *unk8;
} Unk800115C4;

extern void *D_8013E500;        /* guess: current vertex array */

/* Angles in degrees. */

void sinCosDegrees(float angle, float *sine, float *cosine)
{
    float radians = angle * PI / 180.0;

    *cosine = cosFloat(radians);
    *sine = sinFloat(radians);
}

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

void vec3Normalize(Vec3 v)
{
    float length = vec3Length(v);

    if (length >= 0.0001f) {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
}

void vec3Cross(Vec3 out, const Vec3 a, const Vec3 b)
{
    Vec3 temp;

    temp[0] = a[1] * b[2] - a[2] * b[1];
    temp[1] = a[2] * b[0] - a[0] * b[2];
    temp[2] = a[0] * b[1] - a[1] * b[0];
    out[0] = temp[0];
    out[1] = temp[1];
    out[2] = temp[2];
}

void vec3Scale(Vec3 out, float scale, const Vec3 v)
{
    out[0] = v[0] * scale;
    out[1] = v[1] * scale;
    out[2] = v[2] * scale;
}

void vec3AddScaled(Vec3 out, const Vec3 base, float scale, const Vec3 v)
{
    out[0] = base[0] + v[0] * scale;
    out[1] = base[1] + v[1] * scale;
    out[2] = base[2] + v[2] * scale;
}

/* Matrices. */

void mat4SetRow3(Mat4 m, int row, const Vec3 v)
{
    m[row][0] = v[0];
    m[row][1] = v[1];
    m[row][2] = v[2];
}

void mat4GetRow3(const Mat4 m, int row, Vec3 v)
{
    v[0] = m[row][0];
    v[1] = m[row][1];
    v[2] = m[row][2];
}

#define COPY_ROW(out, m, r) \
    (out)[r][0] = (m)[r][0]; \
    (out)[r][1] = (m)[r][1]; \
    (out)[r][2] = (m)[r][2]; \
    (out)[r][3] = (m)[r][3]

void mat4Copy(Mat4 out, const Mat4 m)
{
    int i, j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            out[i][j] = m[i][j];
        }
    }
}

/* The multiply routines expand every row and copy the inputs that may alias out. */
#define COPY_MATRIX(out, m) \
    COPY_ROW(out, m, 0); COPY_ROW(out, m, 1); \
    COPY_ROW(out, m, 2); COPY_ROW(out, m, 3)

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

void mat4Multiply(Mat4 out, const Mat4 a, const Mat4 b)
{
    Mat4 left, right;

    COPY_MATRIX(left, a);
    COPY_MATRIX(right, b);
    MULTIPLY(out, left, right);
}

void mat4PreMultiply(Mat4 m, const Mat4 left)
{
    Mat4 right;

    COPY_MATRIX(right, m);
    MULTIPLY(m, left, right);
}

void mat4PostMultiply(Mat4 m, const Mat4 right)
{
    Mat4 left;

    COPY_MATRIX(left, m);
    MULTIPLY(m, left, right);
}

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

void mat4Rotate(Vec3 out, const Vec3 v, const Mat4 m)
{
    Vec3 tmp;

    tmp[0] = DOT_XY(v, m, 0) + m[2][0] * v[2];
    tmp[1] = DOT_XY(v, m, 1) + m[2][1] * v[2];
    tmp[2] = DOT_XY(v, m, 2) + m[2][2] * v[2];
    out[0] = tmp[0];
    out[1] = tmp[1];
    out[2] = tmp[2];
}

void mat4TransformPoint(Vec3 out, const Vec3 v, const Mat4 m)
{
    Vec3 tmp;

    tmp[0] = DOT_XY(v, m, 0) + m[2][0] * v[2] + m[3][0];
    tmp[1] = DOT_XY(v, m, 1) + m[2][1] * v[2] + m[3][1];
    tmp[2] = DOT_XY(v, m, 2) + m[2][2] * v[2] + m[3][2];
    out[0] = tmp[0];
    out[1] = tmp[1];
    out[2] = tmp[2];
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

void mat4Transform4(Vec4 out, const Vec4 v, const Mat4 m)
{
    Vec4 tmp;

    tmp[0] = DOT_COLUMN4(v, m, 0);
    tmp[1] = DOT_COLUMN4(v, m, 1);
    tmp[2] = DOT_COLUMN4(v, m, 2);
    tmp[3] = DOT_COLUMN4(v, m, 3);
    out[0] = tmp[0];
    out[1] = tmp[1];
    out[2] = tmp[2];
    out[3] = tmp[3];
}

/* Position and angles of a matrix. */

/* Splits m into a position and three angles in degrees, the input of func_80010B54. */
void func_800105F8(const Mat4 m, Pose *placement)
{
    Vec3 row1, row2, negRow0, flat, side;
    float length;
    float angle;  /* holds the cosine before the call */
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

/* Row 3 and column 3 stay as they are. */
void func_800108D8(Mat4 out, float a, float b, float c)
{
    float sinA, cosA;
    float sinB, cosB;
    float sinC, cosC;
    float cosAcosC, cosAsinC, sinAcosC, sinAsinC;

    sinCosDegrees(a, &sinA, &cosA);
    sinCosDegrees(b, &sinB, &cosB);
    sinCosDegrees(c, &sinC, &cosC);

    cosAcosC = cosA * cosC;
    cosAsinC = cosA * sinC;
    sinAcosC = sinA * cosC;
    sinAsinC = sinA * sinC;

    out[0][0] = cosAcosC - sinAsinC * sinB;
    out[0][1] = cosAsinC * sinB + sinAcosC;
    out[0][2] = -sinC * cosB;
    out[1][0] = -sinA * cosB;
    out[1][1] = cosA * cosB;
    out[1][2] = sinB;
    out[2][0] = sinAcosC * sinB + cosAsinC;
    out[2][1] = sinAsinC - cosAcosC * sinB;
    out[2][2] = cosC * cosB;
}

void func_800109E8(Mat3 out, float a, float b, float c)
{
    float sinA, cosA;
    float sinB, cosB;
    float sinC, cosC;
    float cosAcosC, cosAsinC, sinAcosC, sinAsinC;

    sinCosDegrees(a, &sinA, &cosA);
    sinCosDegrees(b, &sinB, &cosB);
    sinCosDegrees(c, &sinC, &cosC);

    cosAcosC = cosA * cosC;
    cosAsinC = cosA * sinC;
    sinAcosC = sinA * cosC;
    sinAsinC = sinA * sinC;

    out[0][0] = cosAcosC - sinAsinC * sinB;
    out[0][1] = cosAsinC * sinB + sinAcosC;
    out[0][2] = -sinC * cosB;
    out[1][0] = -sinA * cosB;
    out[1][1] = cosA * cosB;
    out[1][2] = sinB;
    out[2][0] = sinAcosC * sinB + cosAsinC;
    out[2][1] = sinAsinC - cosAcosC * sinB;
    out[2][2] = cosC * cosB;
}

void func_80010AF8(Mat4 out, float a, float b, float c)
{
    out[3][0] = 0.0f;
    out[3][1] = 0.0f;
    out[3][2] = 0.0f;
    out[0][3] = 0.0f;
    out[1][3] = 0.0f;
    out[2][3] = 0.0f;
    out[3][3] = 1.0f;
    func_800108D8(out, a, b, c);
}

/* placement holds a position and then three angles. */
void func_80010B54(Mat4 out, const Pose *placement)
{
    out[3][0] = placement->position[0];
    out[3][1] = placement->position[1];
    out[3][2] = placement->position[2];
    out[0][3] = 0.0f;
    out[1][3] = 0.0f;
    out[2][3] = 0.0f;
    out[3][3] = 1.0f;
    func_800108D8(out, placement->angles[0], placement->angles[1], placement->angles[2]);
}

/* Scaling matrix. */
void func_80010BBC(Mat4 out, float x, float y, float z)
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

/* Translation matrix. */
void func_80010C1C(Mat4 out, float x, float y, float z)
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

/* Rotation by angle degrees about the unit axis (x, y, z), so zz is 1 - xx - yy. */
void func_80010C7C(Mat4 out, float angle, float x, float y, float z)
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

void func_80010EC0(Mat4 out, float angle, float x, float y, float z, const Mat4 right)
{
    Mat4 rotation;

    func_80010C7C(rotation, angle, x, y, z);
    mat4Multiply(out, rotation, right);
}

/* Identity matrix. */
void func_80010F10(Mat4 out)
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

void func_80010F60(Mat4 out, const Mat4 left, float angle, float x, float y, float z)
{
    Mat4 rotation;

    func_80010C7C(rotation, angle, x, y, z);
    mat4Multiply(out, left, rotation);
}

/* Scaling followed by m. */
void func_80010FB4(Mat4 out, float x, float y, float z, const Mat4 m)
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
void func_80011088(Mat4 out, float x, float y, float z, const Mat4 m)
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

/* Plane through three points: unit normal, then its dot product with a. */
void func_800111BC(Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c)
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
void func_80011290(Vec4 plane, const Vec3 normal, const Vec3 point)
{
    plane[0] = normal[0];
    plane[1] = normal[1];
    plane[2] = normal[2];
    vec3Normalize(plane);
    plane[3] = plane[0] * point[0] + plane[1] * point[1] + plane[2] * point[2];
}

void func_80011304(Node *object, float a, float b, float c)
{
    func_800109E8(object->state.transform, a, b, c);
    object->flags |= NODE_TRANSFORM_CHANGED;
}

/* Nodes and meshes. */

void func_8001134C(Node *node, float x, float y, float z)
{
    node->state.transform[3][0] = x;
    node->state.transform[3][1] = y;
    node->state.transform[3][2] = z;
    node->flags |= NODE_TRANSFORM_CHANGED;
}

void func_80011378(Node *node, const Mat4 m)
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

void func_800113E8(const Node *node, Mat4 m)
{
    GET_TRANSFORM_ROW(m, node, 0, 0.0f);
    GET_TRANSFORM_ROW(m, node, 1, 0.0f);
    GET_TRANSFORM_ROW(m, node, 2, 0.0f);
    GET_TRANSFORM_ROW(m, node, 3, 1.0f);
}

void func_80011468(const Node *node, Mat4 m)
{
    GET_TRANSFORM_ROW(m, node, 0, 0.0f);
    GET_TRANSFORM_ROW(m, node, 1, 0.0f);
    GET_TRANSFORM_ROW(m, node, 2, 0.0f);
    GET_TRANSFORM_ROW(m, node, 3, 1.0f);
}

void func_800114E8(Node *node, int selected)
{
    node->state.selected = selected;
}

int func_800114F0(const Node *node)
{
    return node->state.selected;
}

int func_800114F8(const Node *node)
{
    return node->type;
}

int func_80011500(const Node *node)
{
    return node->count;
}

Node *func_80011508(const Node *node, int index)
{
    if (node == 0) {
        return 0;
    }
    return node->list.children[index];
}

int func_80011530(const Mesh *mesh)
{
    return mesh->primitiveCount;
}

int func_80011538(const Mesh *mesh)
{
    return mesh->primitiveType;
}

int *func_80011540(const Mesh *mesh)
{
    return mesh->stripLengths;
}

/* guess: set selects a vertex set. Any value but 0 yields null pointers. */
void func_80011548(const Mesh *mesh, int set, void **vertices, unsigned short **indices)
{
    if (set == 0) {
        *vertices = D_8013E500;
        *indices = mesh->indices;
    } else {
        *vertices = 0;
        *indices = 0;
    }
}

void func_80011574(const Mesh *mesh, float bounds[2][3])
{
    bounds[0][0] = mesh->bounds[0][0];
    bounds[0][1] = mesh->bounds[0][1];
    bounds[0][2] = mesh->bounds[0][2];
    bounds[1][0] = mesh->bounds[1][0];
    bounds[1][1] = mesh->bounds[1][1];
    bounds[1][2] = mesh->bounds[1][2];
}

int func_800115A8(const Node *node)
{
    return node->count;
}

Mesh *func_800115B0(const Node *node, int index)
{
    return node->list.meshes[index];
}

void func_800115C4(Unk800115C4 *record, int index, void *value)
{
    if (index == 1) {
        record->unk8 = value;
    }
}

/* View transforms. */

/* Invert a rigid transform in place and turn its axes: y becomes -z, z becomes y. */
void func_800115DC(Mat4 m)
{
    float x, y, z;
    Mat4 tmp;

    COPY_MATRIX(tmp, m);
    m[1][0] = tmp[0][1];
    m[2][0] = tmp[0][2];
    m[0][2] = -tmp[1][0];
    m[1][2] = -tmp[1][1];
    m[2][2] = -tmp[1][2];
    m[0][1] = tmp[2][0];
    m[1][1] = tmp[2][1];
    m[2][1] = tmp[2][2];
    x = m[3][0];
    y = m[3][1];
    z = m[3][2];
    m[3][0] = -(x * m[0][0] + y * m[1][0] + m[2][0] * z);
    m[3][1] = -(x * m[0][1] + y * m[1][1] + m[2][1] * z);
    m[3][2] = -(x * m[0][2] + y * m[1][2] + m[2][2] * z);
}

void func_80011738(ViewTransform *transform, const Vec3 position, const Vec3 angles)
{
    func_80010AF8(transform->parent, angles[0], angles[1], angles[2]);
    mat4SetRow3(transform->parent, 3, position);
    mat4Multiply(transform->view, transform->parent, transform->local);
    func_800115DC(transform->view);
}

void func_800117A4(ViewTransform *transform, const Vec3 position, const Vec3 angles)
{
    func_80010AF8(transform->local, angles[0], angles[1], angles[2]);
    mat4SetRow3(transform->local, 3, position);
    mat4Multiply(transform->view, transform->parent, transform->local);
    func_800115DC(transform->view);
}

void func_80011810(const ViewTransform *transform, Vec3 position, Vec3 angles)
{
    Pose pose;

    func_800105F8(transform->local, &pose);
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

void func_8001187C(ViewTransform *transform, const Mat4 local)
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
    func_800115DC(view);
}

/*
 * Put the low byte of value into the high byte of the flags and return it there.
 * guess: every parameter but node and value is unused, and value is read through
 * the low half of its big-endian argument slot (0x80011940..0x80011958).
 * The camera passes a full word at 0x8007C9E8.
 */
short func_8001193C(Node *node, int index, int value, int unused3, int unused4)
{
    short bits;
    unsigned int address = (unsigned int)((unsigned char *)&value + sizeof(short));

    node->flags &= 0xFF;
    bits = (unsigned int)*(short *)address << 8;
    node->flags |= bits;
    return bits;
}

/* guess: index is ignored. */
short func_80011970(const Node *node, int index)
{
    short value = node->flags >> 8;

    return value;
}
