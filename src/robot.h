#ifndef SOTE_ROBOT_H
#define SOTE_ROBOT_H

#include "actor_message.h"
#include "camera.h"
#include "particle_spawn.h"
#include "parts.h"
#include "racer_math.h"
#include "trace.h"

/* guess: shared target search layout. Both routines pass forward at
 * sp+0x24 and position at sp+0x3C. The probe offsets its search origin
 * along the forward axis, while the gun raises position in place. */
typedef struct TargetSearch {
    Vec3 forward;
    Vec3 start;
    Vec3 position;
} TargetSearch;

/* What the probe robots and the guns share. guess: all names here. */

#define MESSAGE_HURT 'Owww'     /* the answer to a hit */
#define SHOT_BY_PLAYER 0x40     /* guess */

/* 'dHIT', what the ship of the player hears about a hit */
typedef struct HitMessage {
    int kind;
    int isSmall;                /* 0x04, guess: 0 for a robot that is far out */
    int maxHealth;              /* 0x08, guess */
    float *health;              /* 0x0C */
} HitMessage;

/* An actor with a negative radius cannot be hit. */
#define MAKE_SOLID(robot) \
    if ((robot) != 0 && (robot)->radius < 0.0f) { \
        (robot)->radius = -(robot)->radius; \
    }

/* Moves a point by up to half the size in each direction. */
#define SCATTER(point, size) \
    point[0] += (RANDOM() - 0.5) * (size); \
    point[1] += (RANDOM() - 0.5) * (size); \
    point[2] += (RANDOM() - 0.5) * (size)

#define SMOKE(point) \
    func_80064A60(point, 0, 2, RANDOM() * 6.0f + 6.0, 0.5f, 10, 10, 10, 100, 0)

#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)

#endif
