/* Conversion between floating point and pairs of integer registers. */
typedef unsigned long long U64;
typedef long long S64;

S64 func_800C3300(double value)
{
    return (S64)value;
}

S64 func_800C331C(float value)
{
    return (S64)value;
}

U64 func_800C3338(double value)
{
    return (U64)value;
}

U64 func_800C33D8(float value)
{
    return (U64)value;
}

double func_800C3474(S64 value)
{
    return (double)value;
}

float func_800C348C(S64 value)
{
    return (float)value;
}

double func_800C34A4(U64 value)
{
    return (double)value;
}

float __ull_to_f(U64 value)
{
    return (float)value;
}
