#ifndef SOTE_MISSILE_H
#define SOTE_MISSILE_H

#include "matrix.h"

/* Missile kinds passed to missileFire. */
#define MISSILE_OUTRIDER 0          /* Outrider or its turret, also the secret X-wing. Targets probes and fighters. */
#define MISSILE_OUTRIDER_LONG 1     /* No caller fires this variant with twice the lifetime and turn rates. */
#define MISSILE_AT_OUTRIDER 2       /* No caller fires this at an 'OutR' actor. */
#define MISSILE_AT_SHIP 3           /* No caller fires this at the player's ship ('Stft'). */
#define MISSILE_SEEKER 4            /* Dash fires a Seeker on foot at the nearest target ahead. */
#define MISSILE_AT_DASH 5           /* Boba Fett and the gladiator fire at Dash. */

extern int gActiveMissiles;

int missileFire(const Mat4 matrix, const Vec3 offset, float speed, float scale, short kind, void *owner);

#endif
