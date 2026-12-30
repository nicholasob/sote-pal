#include "actor.h"
#include "transform.h"

/*
 * Shield ('EShd') updates, message forwarding and targeting.
 * guess: local names and message/shield layouts.
 */

typedef struct ParticleShotMessage {
    int kind;                   /* 'shot' or 'frez' */
    void *owner;                /* 0x04 */
    int options;                /* 0x08 */
    float *position;            /* 0x0C */
    float *normal;              /* 0x10 */
    float damage;               /* 0x14 */
    void *shield;               /* 0x18 */
    float *direction;           /* 0x1C */
} ParticleShotMessage;

typedef struct Shield {
    Actor actor;
    int flags;                  /* 0x70 */
    Vec3 offset;                /* 0x74 */
    Actor *owner;               /* 0x80 */
} Shield;

extern ActorList D_80114468;    /* list of 'EShd' shields */

void func_800673F0(Shield *shield)
{
    Mat4 local;

    if ((shield->flags & 1) && shield->owner != 0) {
        func_80010F10(local);
        vec3Copy(local[3], shield->offset);
        mat4Multiply(shield->actor.matrix, local, shield->owner->matrix);
    }
}

void func_8006745C(Shield *shield, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case 'shot':
        ((ParticleShotMessage *)message)->shield = shield;
    case 'plow':
        func_80026744(shield->owner, message);
        break;
    }
}

Vec4 *func_800674AC(const Vec3 origin, const Vec3 direction, int ignoredKind, float *height, int unused,
                    float minFacing, float maxDistance, Shield **hitShield)
{
    Shield *shield;
    Vec4 *found;
    float distance;
    float bestDistance;
    float facing;
    float invDistance;
    float minDistance;
    Vec3 offset;
    short i;

    bestDistance = maxDistance * maxDistance;
    minDistance = 0.5f;
    found = 0;
    if (hitShield != 0) {
        *hitShield = 0;
    }
    shield = (Shield *)D_80114468.actors;
    for (i = 0; i < D_80114468.count; i++) {
        if (shield != 0 && shield->owner != 0 && ignoredKind != shield->owner->kind && shield->actor.radius > 0.0f) {
            offset[0] = shield->actor.matrix[3][0] - origin[0];
            offset[1] = shield->actor.matrix[3][1] - origin[1];
            offset[2] = shield->actor.matrix[3][2] - origin[2];
            distance = vec3Length(offset);
            if (distance > minDistance) {
                invDistance = 1.0f / distance;
                vec3Scale(offset, invDistance, offset);
                facing = offset[0] * direction[0] + offset[1] * direction[1] + offset[2] * direction[2];
                if (distance < bestDistance && facing > minFacing) {
                    found = shield->actor.matrix;
                    if (height != 0) {
                        *height = (shield->actor.top + shield->actor.bottom) / 2;
                    }
                    bestDistance = distance;
                    if (hitShield != 0) {
                        *hitShield = shield;
                    }
                }
            }
        }
        shield = (Shield *)NEXT_ACTOR(shield, &D_80114468);
    }
    return found;
}
