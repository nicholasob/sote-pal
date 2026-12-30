/* guess: the same sqrtf name that IDO retains for its intrinsic in
 * scenery.c. The pragma turns the expression below into sqrt.s.
 * A compiler that ignored the pragma would call this function recursively. */
#if !defined(__sgi) || defined(__GNUC__)
#error "Build this square root with the IDO intrinsic"
#endif
extern float sqrtf(float);
#pragma intrinsic (sqrtf)

float sqrtf(float value)
{
    return sqrtf(value);
}
