#ifndef SOTE_AIM_WORK_H
#define SOTE_AIM_WORK_H

#include "matrix.h"

/* guess: shared groups of vectors and matrices. Offsets are relative to the incoming stack pointer. */

/* probeAim (0x800829C0) uses all five vectors. The two walkers skip position. */
typedef struct AimPositions {
    Vec3 toTarget;              /* -0x3C */
    Vec3 forward;               /* -0x30 */
    Vec3 start;                 /* -0x24 */
    Vec3 position;              /* -0x18 */
    Vec3 targetPosition;        /* -0x0C */
} AimPositions;

/* atatAimTurret (0x800B7938) uses localDir. atstAimTurret (0x80056684) writes center. */
typedef struct TurretVectors {
    Vec3 localDir;              /* -0x54 */
    Vec3 center;                /* -0x48 */
} TurretVectors;

/* atstFire (0x80056AAC) and gunUpdate (0x80086158) use the pair. atstUpdate (0x80056E10) uses m. */
typedef struct MatrixPair {
    Mat4 other;                 /* -0x80 */
    Mat4 m;                     /* -0x40 */
} MatrixPair;

/* guess: shared target search layout. Both routines pass forward at
 * sp+0x24 and position at sp+0x3C. The probe offsets its search origin
 * along the forward axis, while the gun raises position in place. */
typedef struct TargetSearch {
    Vec3 forward;
    Vec3 start;
    Vec3 position;
} TargetSearch;

#endif
