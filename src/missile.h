#ifndef SOTE_MISSILE_H
#define SOTE_MISSILE_H

#include "matrix.h"

/* guess: the same call launches the turret's and bosses' missiles. */
int func_8007ED74(const Mat4 matrix, const Vec3 offset, float strength, float scale, short kind, void *owner);

#endif
