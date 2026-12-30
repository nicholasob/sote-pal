#include "nan.h"

/* Coefficients of the odd polynomial, by power of the square. */
static const double coefficients[5] = {
    1.0,
    -0.16666659550427756,
    0.008333066246082155,
    -0.0001980960290193795,
    2.605780637968037e-06
};

/* IDO puts static const scalars into .data and aggregates into .rodata, where the original has these. */
typedef struct {
    double value;
} DoubleConstant;

typedef struct {
    float value;
} FloatConstant;

static const DoubleConstant inversePi = { 0.3183098861837907 };
static const DoubleConstant piHigh = { 3.1415926218032837 };
static const DoubleConstant piLow = { 3.178650954705639e-08 };
static const FloatConstant zero = { 0.0f };

/* Sign-free exponent and the top mantissa bit of a float. */
#define MAGNITUDE(x) ((*(int *)&(x) >> 22) & 0x1FF)
#define ROUND(x) ((x) >= 0.0 ? (int)((x) + 0.5) : (int)((x) - 0.5))
#define POLYNOMIAL(s) \
    (((coefficients[4] * (s) + coefficients[3]) * (s) + coefficients[2]) * (s) + coefficients[1])

float cosFloat(float x)
{
    double angle, square, sum, turns;
    float absolute;
    int halfTurns;
    int magnitude = MAGNITUDE(x);

    if (magnitude < 0x136) {
        absolute = x > 0.0f ? x : -x;
        angle = absolute;
        turns = angle * inversePi.value + 0.5;
        halfTurns = ROUND(turns);
        turns = halfTurns;
        turns -= 0.5;
        angle -= turns * piHigh.value;
        angle -= turns * piLow.value;
        square = angle * angle;
        sum = POLYNOMIAL(square);
        if ((halfTurns & 1) == 0) {
            return angle * square * sum + angle;
        }
        return -(float)(angle * square * sum + angle);
    }

    if (x != x) {
        return D_800EF1A0.value;
    }
    return zero.value;
}
