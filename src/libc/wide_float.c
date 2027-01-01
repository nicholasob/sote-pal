/* Conversion between floating point and pairs of integer registers. */
typedef unsigned long long U64;
typedef long long S64;

/* Converts a double-precision float to a signed 64-bit integer. */
S64 wideSignedFromDouble(double value)
{
    return (S64)value;
}

/* Converts a single-precision float to a signed 64-bit integer. */
S64 wideSignedFromFloat(float value)
{
    return (S64)value;
}

/* Converts a double-precision float to an unsigned 64-bit integer. */
U64 wideUnsignedFromDouble(double value)
{
    return (U64)value;
}

/* Converts a single-precision float to an unsigned 64-bit integer. */
U64 wideUnsignedFromFloat(float value)
{
    return (U64)value;
}

/* Converts a signed 64-bit integer to a double-precision float. */
double wideSignedToDouble(S64 value)
{
    return (double)value;
}

/* Converts a signed 64-bit integer to a single-precision float. */
float wideSignedToFloat(S64 value)
{
    return (float)value;
}

/* Converts an unsigned 64-bit integer to a double-precision float. */
double wideUnsignedToDouble(U64 value)
{
    return (double)value;
}

/* Converts an unsigned 64-bit integer to a single-precision float (compiler runtime helper). */
float __ull_to_f(U64 value)
{
    return (float)value;
}
