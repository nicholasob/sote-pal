#include "actor_lists.h"
#include "actor_message.h"
#include "message_kinds.h"
#include "shield.h"
#include "transform.h"

/* Shield ('EShd') updates, message forwarding and targeting. */

/* Keeps an attached shield at its place on the owner. */
void shieldUpdate(Shield *shield)
{
    Mat4 local;

    if ((shield->flags & SHIELD_ATTACHED) && shield->owner != 0) {
        mat4Identity(local);
        vec3Copy(local[3], shield->offset);
        mat4Multiply(shield->actor.matrix, local, shield->owner->matrix);
    }
}

/* Passes shots and rams on to the owner. A shot also tells which shield it hit. */
void shieldReceive(Shield *shield, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case MESSAGE_SHOT:
        ((ShotMessage *)message)->part = (Actor *)shield;
    case MESSAGE_RAM:
        actorSend(shield->owner, message);
        break;
    }
}

/* Finds the nearest shield within a cone around the direction. Returns its matrix, and its middle height and
 * the shield itself if asked. */
Vec4 *shieldNearDirection(const Vec3 origin, const Vec3 direction, int ignoredKind, float *height, int unused,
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

    bestDistance = maxDistance * maxDistance; /* original compares linear distance to this square */
    minDistance = 0.5f;
    found = 0;
    if (hitShield != 0) {
        *hitShield = 0;
    }
    shield = (Shield *)gShieldList.actors;
    for (i = 0; i < gShieldList.count; i++) {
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
        shield = (Shield *)NEXT_ACTOR(shield, &gShieldList);
    }
    return found;
}
