#include "scenery.h"
#include "node_state.h"
#include "actor_message.h"
#include "particle_spawn.h"
#include "frame_time.h"
#include "matrix.h"
#include "sound_driver.h"
#include "transform.h"
#include "vector.h"

void func_8007E958(Pose *pose, Area *area);

#define RANDOM() ((float)func_800B9750() / 2147483648.0f)
#define RANDOM_RANGE(low, high) (RANDOM() * ((high) - (low)) + (low))
#define MAX_VAL(a, b) ((a) < (b) ? (b) : (a))

extern float sqrtf(float);
#pragma intrinsic (sqrtf)

#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]

/* guess: the Boxx functions through 80055AFC share one file. A cut at 80054850
 * also fits. Neither 80054978 in the code nor 800EC234 in the constants can
 * start a separate object on a 16-byte boundary. */
void func_80053F30(Boxx *box, int state)
{
    box->state = state;
    box->dirty = 1;
    switch (state) {
        case 0:
        case 1:
        case 3:
            break;
        case 2:
            box->timer = 1.0f;
            break;
        default:
            func_80053F30(box, 0);
            break;
    }
}

void func_80053F80(Boxx *box, const Vec3 pos, Area *area)
{
    func_8005B5C4(box->prop, pos, area);
    mat4SetRow3(box->matrix, 3, pos);
    box->pose.position[0] = pos[0];
    box->pose.position[1] = pos[1];
    box->pose.position[2] = pos[2];
}

void func_80053FE4(Boxx *box)
{
    if (box->switchNode != 0) {
        if (box->damage < 5) {
            func_800114E8(box->switchNode, 0);
        } else if (box->damage < 10) {
            func_800114E8(box->switchNode, 1);
        } else if (box->damage < 15) {
            func_800114E8(box->switchNode, 2);
        } else {
            func_800114E8(box->switchNode, 3);
        }
    }
}

void func_80054070(Boxx *box)
{
    Vec3 offscreen = { 0.0f, 0.0f, -3000.0f };
    Vec3 pos;
    Vec3 normal;
    Vec3 zeroVel;
    Area *area;
    int i;

    normal[2] = 0.0f;
    normal[0] = 0.0f;
    normal[1] = 1.0f;
    pos[0] = box->matrix[3][0];
    pos[1] = box->matrix[3][1];
    pos[2] = box->matrix[3][2];
    pos[2] += 4.0;
    func_8000743C(0x48, 4, 0.2f, 31000, box->matrix[3], 0);
    func_80064D38(pos, normal, 0, RANDOM() * 3.0f + 12.0, 4, 0);
    zeroVel[0] = 0.0f;
    zeroVel[1] = 0.0f;
    zeroVel[2] = 0.0f;
    area = box->prop->area;
    func_80053F80(box, offscreen, 0);
    if (D_80113100.difficulty == 3) {
        func_80064ED4(7, pos, 0, zeroVel, 0x20, area, box);
        func_80064ED4(7, pos, 0, zeroVel, 0x20, area, box);
    }
    for (i = 0; i < D_80113FE8.count; i++) {
        Boxx *other = (Boxx *)((char *)D_80114010 + i * sizeof(Boxx));

        if (area == other->prop->area) {
            func_80053F30(other, 1);
        }
    }
}

void func_80054280(Boxx *box, float amount)
{
    box->damage += amount;
    func_8000743C(0x4B, 4, RANDOM_RANGE(0.55, 0.65), 20000, box->matrix[3], 0);
    if (box->damage > 20.0f) {
        func_80054070(box);
    } else {
        func_80053FE4(box);
    }
}

void func_80054364(Actor *actor)
{
    Boxx *box = (Boxx *)actor;

    switch (box->state) {
        case 0:
        case 1:
        case 3:
            break;
        case 2:
            box->timer -= D_80190068;
            if (box->timer < 0.0f) {
                func_80053F30(box, 0);
            }
            break;
        default:
            func_80053F30(box, 0);
            break;
    }
}

float func_800543F8(Boxx *box)
{
    Area *area = box->prop->area;
    Prop *prop;
    Boxx *other;
    float r2;
    float bestHeight;
    float z;

    if (area == 0) {
        return -1030.0f;
    }
    bestHeight = -1020.0f;
    r2 = box->halfSize * box->halfSize;
    z = box->pose.position[2];
    for (prop = func_80019038(area, ITEM_PROPS); prop != 0; prop = prop->next) {
        if (prop->actor != 0 && prop->actor->kind == 'Boxx') {
            float distSq;
            float otherSq;
            float cross;
            float sum;

            other = (Boxx *)prop->actor;
            distSq = vec2DistanceSquared(box->pose.position, other->pose.position);
            otherSq = other->halfSize * other->halfSize;
            cross = other->halfSize * 2 * box->halfSize;
            sum = r2 + otherSq + cross;

            if ((box->pose.angles[0] != other->pose.angles[0] && distSq < 2 * sum) ||
                distSq < sum) {
                float top = other->pose.position[2] + other->halfSize;

                if (top < z && bestHeight < top) {
                    bestHeight = top;
                }
            }
        }
    }
    return bestHeight;
}

/* Settle the box, apply its area motion and refresh the inverse used by the collision tests. */
void func_80054564(Actor *actor)
{
    Boxx *box = (Boxx *)actor;
    Prop *prop;
    /* guess: the settling and area motion paths have separate controls. */
    const double clearance = 0.05;
    const int BOX_FALLS = 8, BOX_FOLLOWS_AREA = 4;
    int state;
    float gap;
    Pose *pose;

    if (box->boxFlags & BOX_FALLS) {
        state = box->state;
        switch (state) {
            case 0:
                break;
            case 1:
            case 2:
                {
                    Vec3 newPos;
                    Area *newArea;
                    Vec3 floorPos;
                    Vec3 base;
                    int onPlatform;
                    int moving;

                    box->dirty = 1;
                    moving = 0;
                    prop = box->prop;
                    if (prop != 0 && prop->area != 0) {
                        floorPos[0] = box->pose.position[0];
                        floorPos[1] = box->pose.position[1];
                        floorPos[2] = box->pose.position[2];
                        newArea = func_8000C570(prop->area, floorPos, base, &onPlatform, 0);
                        /* PAL asks for the top of the other boxes again if it wins. */
                        floorPos[2] = MAX_VAL(func_800543F8(box), floorPos[2]);
                        floorPos[2] += box->halfSize;
                        floorPos[2] += clearance;
                        newPos[0] = box->pose.position[0];
                        newPos[1] = box->pose.position[1];
                        newPos[2] = box->pose.position[2];
                        gap = newPos[2] - floorPos[2];
                        box->velocity[2] -= D_80190068;
                        if (gap > 0.0 && -gap < box->velocity[2]) {
                            newPos[0] += box->velocity[0];
                            newPos[1] += box->velocity[1];
                            newPos[2] += box->velocity[2];
                        } else {
                            if (newPos[2] > floorPos[2] || box->velocity[0] != 0.0f || box->velocity[1] != 0.0f) {
                                moving = 1;
                            }
                            newPos[2] = floorPos[2];
                            if (box->state == 1) {
                                box->velocity[2] += D_80190068;
                            } else {
                                box->velocity[2] = 0.0f;
                            }
                            if (moving) {
                                func_80053F30(box, 1);
                            } else if (box->state != 2) {
                                func_80053F30(box, 2);
                            }
                        }
                        func_80053F80(box, newPos, newArea);
                    }
                }
                break;
            case 3:
                break;
            default:
                func_80053F30(box, 0);
                break;
        }
    }
    if (box->boxFlags & BOX_FOLLOWS_AREA) {
        box->dirty = 1;
        pose = &box->pose;
        func_8007E958(pose, box->prop->area);
        func_80010B54(box->matrix, pose);
    }
    if (box->dirty == 1) {
        mat4InverseRigid(box->invMatrix, box->matrix);
    }
}

void func_80054850(Actor *actor)
{
    Boxx *box = (Boxx *)actor;

    if (box->dirty || (box->boxFlags & 4)) {
        if (box->node != 0) {
            func_80011378(box->node, box->matrix);
            box->dirty = 0;
        }
    }
}

void func_800548A8(Actor *actor, void *message, void *sameMessage)
{
    Boxx *box = (Boxx *)actor;
    ShotMessage *msg = (ShotMessage *)message;
    ShotMessage *msg2 = (ShotMessage *)sameMessage;

    switch (msg->kind) {
        case 'shot':
            if (!(box->boxFlags & 1)) {
                if (msg->sender->kind != 'Boxx') {
                    if (msg2->strength > 59.0f) {
                        func_80054280(box, 10.0f);
                    } else {
                        func_80054280(box, 2.5f);
                    }
                }
            }
            break;
        case 'Done':
            if (box->boxFlags & 1) {
                func_800114E8(box->switchNode, 0);
                box->boxFlags |= 2;
            }
            break;
    }
}

float func_80054978(int axis, float plane, const Ray *ray, Vec3 hit)
{
    float orig = ray->origin[axis];
    float dir = ray->direction[axis];
    float t;

    if (dir >= -0.0001 && dir <= 0.0001) {
        return -1.0f;
    }
    t = (plane - orig) / dir;
    if (t < 0.0f) {
        return -1.0f;
    }
    if (t > ray->length) {
        return -1.0f;
    }
    hit[0] = ray->direction[0] * t;
    hit[1] = ray->direction[1] * t;
    hit[2] = ray->direction[2] * t;
    hit[0] += ray->origin[0];
    hit[1] += ray->origin[1];
    hit[2] += ray->origin[2];
    return t;
}

int func_80054A7C(Boxx *box, int axis1, int axis2, const Vec3 point)
{
    if (point[axis1] >= -box->halfSize && point[axis1] <= box->halfSize &&
        point[axis2] >= -box->halfSize && point[axis2] <= box->halfSize) {
        return 1;
    }
    return 0;
}

int func_80054AEC(Boxx *box, const Ray *ray, float *bestT, Vec3 hitPoint, Vec3 hitNormal)
{
    Ray localRay;
    int hit = 0;
    float t;
    Vec3 hitPos;

    mat4TransformPoint(localRay.origin, ray->origin, box->invMatrix);
    mat4Rotate(localRay.direction, ray->direction, box->invMatrix);
    localRay.length = ray->length;

    if (box->boxFlags & 1) {
        t = func_80054978(1, 0.0f, &localRay, hitPos);
        if (t > 0.0 && (*bestT < 0.0 || t < *bestT) &&
            hitPos[0] >= -box->halfSize && hitPos[0] <= box->halfSize &&
            hitPos[2] >= -box->halfHeight && hitPos[2] <= box->halfHeight &&
            localRay.direction[1] > 0.0f) {
            hitNormal[0] = 0.0f;
            hitNormal[2] = 0.0f;
            hitNormal[1] = -1.0f;
            *bestT = t;
            COPY3(hitPoint, hitPos);
            hit = 1;
        }
    } else {
        if (localRay.direction[0] > 0.0f) {
            t = func_80054978(0, -box->halfSize, &localRay, hitPos);
        } else {
            t = func_80054978(0, box->halfSize, &localRay, hitPos);
        }
        if (t > 0.0 && (*bestT < 0.0 || t < *bestT) && func_80054A7C(box, 1, 2, hitPos)) {
            *bestT = t;
            COPY3(hitPoint, hitPos);
            if (localRay.direction[0] > 0.0f) {
                hitNormal[1] = 0.0f;
                hitNormal[2] = 0.0f;
                hitNormal[0] = -1.0f;
            } else {
                hitNormal[1] = 0.0f;
                hitNormal[2] = 0.0f;
                hitNormal[0] = 1.0f;
            }
            hit = 1;
        }

        if (localRay.direction[1] > 0.0f) {
            t = func_80054978(1, -box->halfSize, &localRay, hitPos);
        } else {
            t = func_80054978(1, box->halfSize, &localRay, hitPos);
        }
        if (t > 0.0 && (*bestT < 0.0 || t < *bestT) && func_80054A7C(box, 0, 2, hitPos)) {
            *bestT = t;
            COPY3(hitPoint, hitPos);
            hit = 1;
            if (localRay.direction[1] > 0.0f) {
                hitNormal[0] = 0.0f;
                hitNormal[2] = 0.0f;
                hitNormal[1] = -1.0f;
            } else {
                hitNormal[0] = 0.0f;
                hitNormal[2] = 0.0f;
                hitNormal[1] = 1.0f;
            }
        }

        if (localRay.direction[2] > 0.0f) {
            t = func_80054978(2, -box->halfSize, &localRay, hitPos);
        } else {
            t = func_80054978(2, box->halfSize, &localRay, hitPos);
        }
        if (t > 0.0 && (*bestT < 0.0 || t < *bestT) && func_80054A7C(box, 0, 1, hitPos)) {
            *bestT = t;
            COPY3(hitPoint, hitPos);
            hit = 1;
            if (localRay.direction[2] > 0.0f) {
                hitNormal[0] = 0.0f;
                hitNormal[1] = 0.0f;
                hitNormal[2] = -1.0f;
            } else {
                hitNormal[0] = 0.0f;
                hitNormal[1] = 0.0f;
                hitNormal[2] = 1.0f;
            }
        }
    }

    if (hit) {
        mat4TransformPoint(hitPoint, hitPoint, box->matrix);
        mat4Rotate(hitNormal, hitNormal, box->matrix);
    }
    return hit;
}

float func_80055048(Area *area, const Ray *ray, Vec3 hitPoint, Vec3 hitNormal, Boxx **hitBox)
{
    float bestT = -1.0f;
    Boxx *best = 0;
    int i;

    for (i = 0; i < D_80113FE8.count; i++) {
        Boxx *box = (Boxx *)((char *)D_80114010 + i * sizeof(Boxx));

        if (area == box->prop->area && func_80054AEC(box, ray, &bestT, hitPoint, hitNormal)) {
            best = (Boxx *)((char *)D_80114010 + i * sizeof(Boxx));
        }
    }
    *hitBox = best;
    return bestT;
}

int func_80055148(Boxx *box, const Ray *ray, float *bestT)
{
    Ray localRay;
    int hit = 0;
    float t;
    Vec3 hitPos;

    mat4TransformPoint(localRay.origin, ray->origin, box->invMatrix);
    mat4Rotate(localRay.direction, ray->direction, box->invMatrix);
    localRay.length = ray->length;

    if (localRay.direction[1] > 0.0f) {
        t = func_80054978(1, 0, &localRay, hitPos);
    } else {
        t = -1.0f;
    }
    if (t > 0.0 && (*bestT < 0.0 || t < *bestT) &&
        hitPos[0] >= -box->halfSize && hitPos[0] <= box->halfSize &&
        hitPos[2] >= -box->halfHeight && hitPos[2] <= box->halfHeight) {
        *bestT = t;
        hit = 1;
    }
    return hit;
}

void func_8005528C(Area *area, const Ray *ray)
{
    float bestT = -1.0f;
    Boxx *best = 0;
    int i;
    int msg;

    for (i = 0; i < D_80113FE8.count; i++) {
        Boxx *box = (Boxx *)((char *)D_80114010 + i * sizeof(Boxx));

        if ((box->boxFlags & 1) && area == box->prop->area && func_80055148(box, ray, &bestT)) {
            best = (Boxx *)((char *)D_80114010 + i * sizeof(Boxx));
        }
    }
    if (best != 0 && (best->boxFlags & 2)) {
        func_800072C0(0x39, 4, 0.375f, 30000, 0);
        func_800114E8(best->switchNode, 1);
        best->boxFlags &= ~2;
        if (best->prop->target != 0) {
            msg = 'Mort';
            func_80026744(best->prop->target, &msg);
        }
    }
}

#define DIST_SQ(a, b) \
    (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + \
     ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]) + \
     ((a)[2] - (b)[2]) * ((a)[2] - (b)[2]))

/* Pushes the sphere out of the box and updates the caller through center and onTop. */
int func_800553E8(Boxx *box, Vec3 center, float radius, int *onTop)
{
    Vec3 local;
    float contactDistSq;
    /* guess: separate distances for the four side faces, as in func_80034B7C. */
    const Vec4 *toWorld;
    const Vec4 *toLocal;
    const float *position;
    float centerDistSq;
    float reach, reachSq;
    float radiusSq;
    float distance;
    float toHighY, toLowY, toHighX, toLowX;
    float *coordinate;
    const float downLimit = -0.8f;
    float minX, minY;
    const float baseScale = 1.5f;
    Vec3 displacement;
    Vec3 result;
    int axis;                   /* first the number of axes inside, then the nearest face axis */
    int hit;

    toWorld = box->matrix;
    position = toWorld[3];
    centerDistSq = DIST_SQ(position, center);
    reach = box->halfHeight + radius;
    reachSq = reach * reach;
    if (centerDistSq > reachSq) {
        return 0;
    }

    hit = 0;
    toLocal = box->invMatrix;
    mat4TransformPoint(local, center, toLocal);

    axis = 0;
    minX = -box->halfSize;
    if (local[0] <= minX) {
        local[0] = minX;
    } else if (local[0] >= box->halfSize) {
        local[0] = box->halfSize;
    } else {
        axis = 1;
    }

    if (local[2] <= -(baseScale * box->halfSize)) {
        local[2] = -(baseScale * box->halfSize);
    } else if (local[2] >= box->halfSize) {
        local[2] = box->halfSize;
    } else {
        axis++;
    }

    if (box->boxFlags & 1) {
        local[1] = 0.0f;
    } else {
        minY = -box->halfSize;
        if (local[1] <= minY) {
            local[1] = minY;
        } else if (local[1] >= box->halfSize) {
            local[1] = box->halfSize;
        } else {
            axis++;
        }
    }

    if (axis == 3) {
        int negative;

        /* The lower Z clamp extends farther, but both face distances here use halfSize. */
        distance = box->halfSize - local[2];
        axis = 2;
        negative = 0;
        if (local[2] + box->halfSize < distance) {
            distance = local[2] + box->halfSize;
            negative = 1;
        }
        toHighY = box->halfSize - local[1];
        if (toHighY < distance) {
            distance = toHighY;
            axis = 1;
            negative = 0;
        }
        toLowY = local[1] + box->halfSize;
        if (toLowY < distance) {
            distance = toLowY;
            axis = 1;
            negative = 1;
        }
        toHighX = box->halfSize - local[0];
        if (toHighX < distance) {
            distance = toHighX;
            axis = 0;
            negative = 0;
        }
        toLowX = local[0] + box->halfSize;
        if (toLowX < distance) {
            distance = toLowX;
            axis = 0;
            negative = 1;
        }

        if (negative) {
            distance = -(distance + radius);
        } else {
            distance = distance + radius;
        }
        COPY3(result, local);
        coordinate = &result[axis];
        *coordinate += distance;
        mat4TransformPoint(result, result, toWorld);
        *onTop = 1;
        hit = 1;
    } else {
        mat4TransformPoint(local, local, toWorld);
        contactDistSq = DIST_SQ(local, center);
        radiusSq = radius * radius;
        if (contactDistSq < radiusSq) {
            displacement[0] = center[0] - local[0];
            displacement[1] = center[1] - local[1];
            displacement[2] = center[2] - local[2];
            vec3Normalize(displacement);
            if (displacement[2] < downLimit) {
                *onTop = 1;
            }
            vec3Scale(displacement, radius - sqrtf(contactDistSq), displacement);
            result[0] = center[0] + displacement[0];
            result[1] = center[1] + displacement[1];
            result[2] = center[2] + displacement[2];
            hit = 1;
        }
    }

    if (hit) {
        COPY3(center, result);
    }
    return 0;                    /* even when center changed */
}

int func_800557F0(Area *unused, Vec3 center, float radius, int *onTop)
{
    int hit = 0;
    int i;

    for (i = 0; i < D_80113FE8.count; i++) {
        Boxx *box = (Boxx *)((char *)D_80114010 + i * sizeof(Boxx));

        if ((box->prop->propFlags & PROP_SHOWN) && func_800553E8(box, center, radius, onTop)) {
            hit = 1;
        }
    }
    return hit;
}

void func_800558CC(Boxx *box, const Vec3 point, float *height)
{
    float top;
    float dEdge;
    float dOpp;
    float dPoint;
    Vec3 axis;
    Vec3 edge;

    if (!(box->boxFlags & 1)) {
        top = box->matrix[3][2] + box->halfSize;
        if (top < point[2]) {
            COPY3(axis, box->matrix[1]);
            vec3AddScaled(edge, box->matrix[3], box->halfSize, axis);
            dEdge = edge[0] * axis[0] + edge[1] * axis[1] + edge[2] * axis[2];
            dOpp = dEdge - (box->matrix[3][0] * axis[0] + box->matrix[3][1] * axis[1] +
                            box->matrix[3][2] * axis[2]) * 2;
            dPoint = point[0] * axis[0] + point[1] * axis[1] + point[2] * axis[2];
            if (dPoint < dEdge && -dPoint < dOpp) {
                COPY3(axis, box->matrix[0]);
                vec3AddScaled(edge, box->matrix[3], box->halfSize, axis);
                dEdge = edge[0] * axis[0] + edge[1] * axis[1] + edge[2] * axis[2];
                dOpp = dEdge - (box->matrix[3][0] * axis[0] + box->matrix[3][1] * axis[1] +
                                box->matrix[3][2] * axis[2]) * 2;
                dPoint = point[0] * axis[0] + point[1] * axis[1] + point[2] * axis[2];
                if (dPoint < dEdge && -dPoint < dOpp) {
                    if (*height < top) {
                        *height = top;
                    }
                }
            }
        }
    }
}

void func_80055AFC(Area *area, Vec3 outPos, const Vec3 queryPos)
{
    int i;
    float height;
    Vec3 testPos;

    testPos[0] = queryPos[0];
    testPos[1] = queryPos[1];
    testPos[2] = queryPos[2] + 2.1f;
    height = outPos[2];
    for (i = 0; i < D_80113FE8.count; i++) {
        Boxx *box = (Boxx *)((char *)D_80114010 + i * sizeof(Boxx));

        if (area == box->prop->area) {
            func_800558CC(box, testPos, &height);
        }
    }
    outPos[2] = height;
}
