#include "actor_kinds.h"
#include "actor_lists.h"
#include "box.h"
#include "frame_time.h"
#include "level_state.h"
#include "message_kinds.h"
#include "mover.h"
#include "numbers.h"
#include "particle_spawn.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "transform.h"

#define MAX_VAL(a, b) ((a) < (b) ? (b) : (a))

#pragma intrinsic (sqrtf)

/* The crates and panels, see box.h.
 * guess: the box functions through 80055AFC share one file. A cut at 80054850
 * also fits. Neither 80054978 in the code nor 800EC234 in the constants can
 * start a separate object on a 16-byte boundary. */
/* Begins a state. */
void boxSetState(Box *box, int state)
{
    box->state = state;
    box->dirty = 1;
    switch (state) {
        case BOX_RESTS:
        case BOX_FALLS:
        case BOX_IS_FIXED:
            break;
        case BOX_SETTLES:
            box->timer = 1.0f;
            break;
        default:
            boxSetState(box, BOX_RESTS);
            break;
    }
}

/* Moves a box and its prop to a new position and area. */
void boxPutAt(Box *box, const Vec3 pos, Area *area)
{
    propPutAt(box->prop, pos, area);
    mat4SetRowVec3(box->matrix, 3, pos);
    box->pose.position[0] = pos[0];
    box->pose.position[1] = pos[1];
    box->pose.position[2] = pos[2];
}

/* Shows how damaged a crate is, in four steps. */
void boxShowDamage(Box *box)
{
    if (box->switchNode != 0) {
        if (box->damage < 5) {
            nodeSelect(box->switchNode, 0);
        } else if (box->damage < 10) {
            nodeSelect(box->switchNode, 1);
        } else if (box->damage < 15) {
            nodeSelect(box->switchNode, 2);
        } else {
            nodeSelect(box->switchNode, 3);
        }
    }
}

/* Breaks a crate: it goes far below the level, and what stood on it falls. On HARD the blast hurts. */
void boxDestroy(Box *box)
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
    soundPlayAt(SOUND_EXPLOSION, 4, 0.2f, 31000, box->matrix[3], 0);
    particleAddMark(pos, normal, PARTICLE_KIND_PUFF, RANDOM() * 3.0f + 12.0, MARK_IGNORED, 0);
    zeroVel[0] = 0.0f;
    zeroVel[1] = 0.0f;
    zeroVel[2] = 0.0f;
    area = box->prop->area;
    boxPutAt(box, offscreen, 0);
    if (gLevelState.difficulty == HARD) {
        particleAddType(PARTICLE_TYPE_BLAST, pos, 0, zeroVel, SHOT_HITS_PART, area, box);
        particleAddType(PARTICLE_TYPE_BLAST, pos, 0, zeroVel, SHOT_HITS_PART, area, box);
    }
    /* boxUpdateLate checks what still supports each crate in this area. Pickups have their own props in prop.c. */
    for (i = 0; i < gBoxList.count; i++) {
        Box *other = (Box *)((char *)gBoxes + i * sizeof(Box));

        if (area == other->prop->area) {
            boxSetState(other, BOX_FALLS);
        }
    }
}

/* Damages a crate and breaks it if that was enough. */
void boxDamage(Box *box, float amount)
{
    box->damage += amount;
    soundPlayAt(SOUND_HIT, 4, RANDOM_RANGE(0.55, 0.65), 20000, box->matrix[3], 0);
    if (box->damage > 20.0f) {
        boxDestroy(box);
    } else {
        boxShowDamage(box);
    }
}

/* Lets the second after landing pass. */
void boxUpdate(Actor *actor)
{
    Box *box = (Box *)actor;

    switch (box->state) {
        case BOX_RESTS:
        case BOX_FALLS:
        case BOX_IS_FIXED:
            break;
        case BOX_SETTLES:
            box->timer -= gFrameSeconds;
            if (box->timer < 0.0f) {
                boxSetState(box, BOX_RESTS);
            }
            break;
        default:
            boxSetState(box, BOX_RESTS);
            break;
    }
}

/* Height of the highest crate in the area that lies below this one, or a height far below the level. */
float boxSupportHeight(Box *box)
{
    Area *area = box->prop->area;
    Prop *prop;
    Box *other;
    float ownSquare;
    float bestHeight;
    float z;

    if (area == 0) {
        return -1030.0f;
    }
    bestHeight = -1020.0f;
    ownSquare = box->halfSize * box->halfSize;
    z = box->pose.position[2];
    for (prop = areaGetItem(area, ITEM_PROPS); prop != 0; prop = prop->next) {
        if (prop->actor != 0 && prop->actor->kind == KIND_BOX) {
            float distSq;
            float otherSq;
            float cross;
            float sum;

            other = (Box *)prop->actor;
            distSq = vec2DistanceSquared(box->pose.position, other->pose.position);
            otherSq = other->halfSize * other->halfSize;
            cross = other->halfSize * 2 * box->halfSize;
            sum = ownSquare + otherSq + cross;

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

/* Lets a crate fall onto the floor or the crate below it, and moves a box along with the mover of its area. */
void boxUpdateLate(Actor *actor)
{
    Box *box = (Box *)actor;
    Prop *prop;
    /* guess: two locals of their own for the bits of boxFlags */
    const double clearance = 0.05;
    const int falls = BOX_CAN_FALL, followsArea = BOX_FOLLOWS_AREA;
    int state;
    float gap;
    Pose *pose;

    if (box->boxFlags & falls) {
        state = box->state;
        switch (state) {
            case BOX_RESTS:
                break;
            case BOX_FALLS:
            case BOX_SETTLES:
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
                        newArea = areaPutOnFloor(prop->area, floorPos, base, &onPlatform, 0);
                        /* PAL asks for the top of the other boxes again if it wins. */
                        floorPos[2] = MAX_VAL(boxSupportHeight(box), floorPos[2]);
                        floorPos[2] += box->halfSize;
                        floorPos[2] += clearance;
                        newPos[0] = box->pose.position[0];
                        newPos[1] = box->pose.position[1];
                        newPos[2] = box->pose.position[2];
                        gap = newPos[2] - floorPos[2];
                        box->velocity[2] -= gFrameSeconds;
                        if (gap > 0.0 && -gap < box->velocity[2]) {
                            newPos[0] += box->velocity[0];
                            newPos[1] += box->velocity[1];
                            newPos[2] += box->velocity[2];
                        } else {
                            if (newPos[2] > floorPos[2] || box->velocity[0] != 0.0f || box->velocity[1] != 0.0f) {
                                moving = 1;
                            }
                            newPos[2] = floorPos[2];
                            if (box->state == BOX_FALLS) {
                                box->velocity[2] += gFrameSeconds;
                            } else {
                                box->velocity[2] = 0.0f;
                            }
                            if (moving) {
                                boxSetState(box, BOX_FALLS);
                            } else if (box->state != BOX_SETTLES) {
                                boxSetState(box, BOX_SETTLES);
                            }
                        }
                        boxPutAt(box, newPos, newArea);
                    }
                }
                break;
            case BOX_IS_FIXED:
                break;
            default:
                boxSetState(box, BOX_RESTS);
                break;
        }
    }
    if (box->boxFlags & followsArea) {
        box->dirty = 1;
        pose = &box->pose;
        moverCarry(pose, box->prop->area);
        mat4FromPose(box->matrix, pose);
    }
    if (box->dirty == 1) {
        mat4InverseRigid(box->invMatrix, box->matrix);
    }
}

void boxDraw(Actor *actor)
{
    Box *box = (Box *)actor;

    if (box->dirty || (box->boxFlags & BOX_FOLLOWS_AREA)) {
        if (box->node != 0) {
            nodeSetMatrix(box->node, box->matrix);
            box->dirty = 0;
        }
    }
}

/* Handler of a box. A shot damages a crate, a strong one more. MESSAGE_DONE makes a panel ready again. */
void boxReceive(Actor *actor, void *message, void *sameMessage)
{
    Box *box = (Box *)actor;
    ShotMessage *msg = (ShotMessage *)message;
    ShotMessage *msg2 = (ShotMessage *)sameMessage;

    switch (msg->kind) {
        case MESSAGE_SHOT:
            if (!(box->boxFlags & BOX_PANEL)) {
                if (msg->sender->kind != KIND_BOX) {
                    if (msg2->strength > 59.0f) {
                        boxDamage(box, 10.0f);
                    } else {
                        boxDamage(box, 2.5f);
                    }
                }
            }
            break;
        case MESSAGE_DONE:
            if (box->boxFlags & BOX_PANEL) {
                nodeSelect(box->switchNode, PANEL_LOOKS_READY);
                box->boxFlags |= BOX_PANEL_READY;
            }
            break;
    }
}

/* Intersects a ray with an axis-aligned plane, returning hit distance or -1. */
float boxRayPlane(int axis, float plane, const Ray *ray, Vec3 hit)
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

/* Returns 1 if a local point lies within halfSize along both face axes. */
int boxPointIsOnFace(Box *box, int axis1, int axis2, const Vec3 point)
{
    if (point[axis1] >= -box->halfSize && point[axis1] <= box->halfSize &&
        point[axis2] >= -box->halfSize && point[axis2] <= box->halfSize) {
        return 1;
    }
    return 0;
}

/* Where a ray hits one box, if that is nearer than *bestT. A panel is only hit from the front. */
int boxRaycastOne(Box *box, const Ray *ray, float *bestT, Vec3 hitPoint, Vec3 hitNormal)
{
    Ray localRay;
    int hit = 0;
    float t;
    Vec3 hitPos;

    /* The ray takes the tilt of the box into account before testing its faces. */
    mat4TransformPoint(localRay.origin, ray->origin, box->invMatrix);
    mat4TransformDirection(localRay.direction, ray->direction, box->invMatrix);
    localRay.length = ray->length;

    if (box->boxFlags & BOX_PANEL) {
        t = boxRayPlane(1, 0.0f, &localRay, hitPos);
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
        /* Only the faces turned toward the incoming shot can stop it. */
        if (localRay.direction[0] > 0.0f) {
            t = boxRayPlane(0, -box->halfSize, &localRay, hitPos);
        } else {
            t = boxRayPlane(0, box->halfSize, &localRay, hitPos);
        }
        if (t > 0.0 && (*bestT < 0.0 || t < *bestT) && boxPointIsOnFace(box, 1, 2, hitPos)) {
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
            t = boxRayPlane(1, -box->halfSize, &localRay, hitPos);
        } else {
            t = boxRayPlane(1, box->halfSize, &localRay, hitPos);
        }
        if (t > 0.0 && (*bestT < 0.0 || t < *bestT) && boxPointIsOnFace(box, 0, 2, hitPos)) {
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
            t = boxRayPlane(2, -box->halfSize, &localRay, hitPos);
        } else {
            t = boxRayPlane(2, box->halfSize, &localRay, hitPos);
        }
        if (t > 0.0 && (*bestT < 0.0 || t < *bestT) && boxPointIsOnFace(box, 0, 1, hitPos)) {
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

    /* The impact point and the face normal go back into world coordinates. */
    if (hit) {
        mat4TransformPoint(hitPoint, hitPoint, box->matrix);
        mat4TransformDirection(hitNormal, hitNormal, box->matrix);
    }
    return hit;
}

/* Distance to the first box of an area that a ray hits, or -1. */
float boxRaycast(Area *area, const Ray *ray, Vec3 hitPoint, Vec3 hitNormal, Actor **target)
{
    float bestT = -1.0f;
    Box *best = 0;
    int i;

    for (i = 0; i < gBoxList.count; i++) {
        Box *box = (Box *)((char *)gBoxes + i * sizeof(Box));

        if (area == box->prop->area && boxRaycastOne(box, ray, &bestT, hitPoint, hitNormal)) {
            best = (Box *)((char *)gBoxes + i * sizeof(Box));
        }
    }
    *target = (Actor *)best;
    return bestT;
}

/* Tells whether a ray hits a panel from the front, nearer than *bestT. */
int boxRaycastPanel(Box *box, const Ray *ray, float *bestT)
{
    Ray localRay;
    int hit = 0;
    float t;
    Vec3 hitPos;

    mat4TransformPoint(localRay.origin, ray->origin, box->invMatrix);
    mat4TransformDirection(localRay.direction, ray->direction, box->invMatrix);
    localRay.length = ray->length;

    if (localRay.direction[1] > 0.0f) {
        t = boxRayPlane(1, 0, &localRay, hitPos);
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

/* The use button: presses the panel that the ray from the player hits, and what it belongs to starts. */
void boxUsePanel(Area *area, const Ray *ray)
{
    float bestT = -1.0f;
    Box *best = 0;
    int i;
    int msg;

    for (i = 0; i < gBoxList.count; i++) {
        Box *box = (Box *)((char *)gBoxes + i * sizeof(Box));

        if ((box->boxFlags & BOX_PANEL) && area == box->prop->area && boxRaycastPanel(box, ray, &bestT)) {
            best = (Box *)((char *)gBoxes + i * sizeof(Box));
        }
    }
    if (best != 0 && (best->boxFlags & BOX_PANEL_READY)) {
        soundPlay(SOUND_REWARD, 4, 0.375f, 30000, 0);
        nodeSelect(best->switchNode, PANEL_LOOKS_PRESSED);
        best->boxFlags &= ~BOX_PANEL_READY;
        if (best->prop->target != 0) {
            msg = MESSAGE_DEATH; /* starts a mover, as MESSAGE_TRIGGER does */
            actorSend(best->prop->target, &msg);
        }
    }
}

/* Pushes a sphere out of one box. *pressed becomes 1 if pushed down from above or its center is inside. */
int boxPushSphereOne(Box *box, Vec3 center, float radius, int *pressed)
{
    Vec3 local;
    float contactDistSq;
    /* guess: separate distances for the four side faces, as in blockPushSphere. */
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
    centerDistSq = DISTANCE_SQUARED(position, center);
    reach = box->halfHeight + radius;
    reachSq = reach * reach;
    if (centerDistSq > reachSq) {
        return 0;
    }

    hit = 0;
    toLocal = box->invMatrix;
    mat4TransformPoint(local, center, toLocal);

    /* The nearest point on a crate can be on a face, an edge or a corner. */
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

    if (box->boxFlags & BOX_PANEL) {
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

    /* If the center is inside the crate, the nearest face gives the way out. */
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
        *pressed = 1;
        hit = 1;
    } else {
        /* Otherwise, if the sphere overlaps the box, push it away from the nearest point. */
        mat4TransformPoint(local, local, toWorld);
        contactDistSq = DISTANCE_SQUARED(local, center);
        radiusSq = radius * radius;
        if (contactDistSq < radiusSq) {
            displacement[0] = center[0] - local[0];
            displacement[1] = center[1] - local[1];
            displacement[2] = center[2] - local[2];
            vec3Normalize(displacement);
            if (displacement[2] < downLimit) {
                *pressed = 1;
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

/* Pushes a sphere out of all boxes that are shown. Always returns 0, see boxPushSphereOne. */
int boxPushSphere(Area *unused, Vec3 center, float radius, int *pressed)
{
    int hit = 0;
    int i;

    for (i = 0; i < gBoxList.count; i++) {
        Box *box = (Box *)((char *)gBoxes + i * sizeof(Box));

        if ((box->prop->propFlags & PROP_SHOWN) && boxPushSphereOne(box, center, radius, pressed)) {
            hit = 1;
        }
    }
    return hit;
}

/* Raises *height to the top of a crate if the point lies above it. */
void heightRaiseToBoxTop(Box *box, const Vec3 point, float *height)
{
    float top;
    float farEdge;              /* along one axis of the box, like the next two */
    float nearEdge;             /* with the sign turned */
    float pointAt;              /* where the point is */
    Vec3 axis;
    Vec3 edge;

    if (!(box->boxFlags & BOX_PANEL)) {
        top = box->matrix[3][2] + box->halfSize;
        if (top < point[2]) {
            COPY3(axis, box->matrix[1]);
            vec3AddScaled(edge, box->matrix[3], box->halfSize, axis);
            farEdge = edge[0] * axis[0] + edge[1] * axis[1] + edge[2] * axis[2];
            nearEdge = farEdge - (box->matrix[3][0] * axis[0] + box->matrix[3][1] * axis[1] +
                            box->matrix[3][2] * axis[2]) * 2;
            pointAt = point[0] * axis[0] + point[1] * axis[1] + point[2] * axis[2];
            if (pointAt < farEdge && -pointAt < nearEdge) {
                COPY3(axis, box->matrix[0]);
                vec3AddScaled(edge, box->matrix[3], box->halfSize, axis);
                farEdge = edge[0] * axis[0] + edge[1] * axis[1] + edge[2] * axis[2];
                nearEdge = farEdge - (box->matrix[3][0] * axis[0] + box->matrix[3][1] * axis[1] +
                                box->matrix[3][2] * axis[2]) * 2;
                pointAt = point[0] * axis[0] + point[1] * axis[1] + point[2] * axis[2];
                if (pointAt < farEdge && -pointAt < nearEdge) {
                    if (*height < top) {
                        *height = top;
                    }
                }
            }
        }
    }
}

/* A crate counts as floor: raises the point to the top of the highest one below queryPos. One may step up 2.1. */
void pointRaiseToBoxTop(Area *area, Vec3 outPos, const Vec3 queryPos)
{
    int i;
    float height;
    Vec3 testPos;

    testPos[0] = queryPos[0];
    testPos[1] = queryPos[1];
    testPos[2] = queryPos[2] + 2.1f;
    height = outPos[2];
    for (i = 0; i < gBoxList.count; i++) {
        Box *box = (Box *)((char *)gBoxes + i * sizeof(Box));

        if (area == box->prop->area) {
            heightRaiseToBoxTop(box, testPos, &height);
        }
    }
    outPos[2] = height;
}
