#include "actor_kinds.h"
#include "box.h"
#include "frame_time.h"
#include "level_state.h"
#include "message_kinds.h"
#include "particle_spawn.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "terrain.h"
#include "trace.h"

/* The way of a shot through the level, and what it hits. */

/* guess: one test for a translated door or platform, and one way to send a local event. */
#define TEST_PLACED(part) \
    do { \
        if (shotTestNode(&shot->ray, (part), area, &best, bestPoint, bestNormal, &bestArea)) { \
            vec3Add(bestPoint, bestPoint, place); \
        } \
    } while (0)

#define SEND_TO(target, event) \
    do { \
        actorSend((target), &(event)); \
    } while (0)

/* MESSAGE_SHOT, MESSAGE_NOISE and MESSAGE_STAR_DESTROYER_HIT share the same stack slot. */
typedef union ShotEvent {
    int kind;
    DirectedShot shot;
    NoiseMessage noise;
} ShotEvent;

/* Hits the nearest thing in the way of a shot: an actor gets MESSAGE_SHOT, the shot ends and leaves its mark and sound.
 * Returns the distance, or -1. */
float shotHitNearest(Shot *shot)
{
    float distance;
    Vec3 point;
    Vec3 normal;
    float best;
    Vec3 bestPoint;
    Vec3 bestNormal;
    int effect;
    int mark;
    float size;
    Actor *target;
    Actor *hit;
    Box *box;

    /* guess: impact and sound settings. */
    const float baseSize = 1.5f, shipSize = 0.5f;
    const int hitSound = SOUND_HIT, hitPriority = 4;
    const float hitPitch = 0.25f;
    const int hitVolume = 17000;
    /* Limits for sending MESSAGE_STAR_DESTROYER_HIT to the Outrider when a shot hits the Star Destroyer. */
    const float minHeight = -906.0f;
    const double minRadiusSquared = 23040000.0;
    float noiseRadiusSquared;
    DirectedShot *impact;
    NoiseMessage *noise;
    float jitter;

    /* guess: separate results for the tests that can change the nearest hit. */
    unsigned int areaFlags;
    float *translation;
    const float *areaPosition;
    int nodeIsCloser, boxIsCloser, trainIsCloser, terrainIsCloser, actorIsCloser;
    int doorIsCloser, platformIsCloser;

    ShotEvent message;
    /* guess: the same intermediate distances and nodes as in rayTrace, plus terrain. */
    float localDistance;
    float blockDistance;
    float boxDistance;
    float trainDistance;
    float terrainDistance;
    float actorDistance;
    Node *walls;
    Node *platformRoot;
    Mat4 inverse;
    Ray ray;
    int i;
    Area *area;
    Node *node;
    Node *door;
    Node *platform;
    float (*turned)[4];
    void *place;                /* ITEM_PLACE vector or ITEM_TRIGGER actor */
    Area *bestArea;
    int ignored;
    int marks;
    int direct;
    int bothSides;
    float scale;
    Node *geometry;
    Mat4 m;
    Node *offsetNode;
    Node *matrixNode;
    float (*holder)[4];
    float (*moving)[4];
    int hitKind;
    float markSize;
    int trigger;
    const double markOffset = 0.3;

    marks = 1;
    direct = 0;
    effect = PARTICLE_KIND_PUFF;
    holder = 0;
    bestArea = 0;
    hit = 0;
    best = -1.0f;
    bestPoint[0] = 0.0f;
    bestPoint[1] = 0.0f;
    bestPoint[2] = 0.0f;
    size = baseSize;
    if (SHOT_KIND(shot->flags) == SHOT_BEAM) {
        return best;
    }
    bothSides = gRaysHitBacks;
    if (shot->flags & SHOT_BOTH_SIDES) {
        gRaysHitBacks = 1;
    }

    /* Find the closest hit among nearby walls, scenery, doors, platforms, blocks and boxes.
     * A box stays in hit even if a wall or something else here turns out to be closer. */
    if (shot->areas) {
        for (i = 0; shot->areas[i]; i++) {
            area = shot->areas[i];
            areaFlags = area->flags;
            if (areaFlags & AREA_HAS_MATRIX) {
                if (areaFlags & AREA_AT_POSITION) {
                    offsetNode = areaGetItem(area, ITEM_OFFSET_NODE);
                    nodeGetMatrix(offsetNode, m);
                    translation = m[3];
                    areaPosition = area->position;
                    translation[0] = translation[0] + areaPosition[0];
                    translation[1] = translation[1] + areaPosition[1];
                    translation[2] = translation[2] + areaPosition[2];
                } else {
                    matrixNode = areaGetItem(area, ITEM_MATRIX_NODE);
                    nodeCopyMatrix(matrixNode, m);
                }
                scale = rayToNode(&shot->ray, m);
                node = areaGetItem(area, ITEM_SCENERY);
                if (node) {
                    localDistance = nodeRaycast(node, &shot->ray, point, normal);
                    distance = localDistance * scale;
                    if (distance >= 0.0f) {
                        mat4TransformPoint(point, point, m);
                        mat4TransformDirection(normal, normal, m);
                    }
                    nodeIsCloser = shotKeepCloser(distance, &best, point, normal, bestPoint, bestNormal);
                    if (nodeIsCloser) {
                        bestArea = area;
                    }
                }
                rayFromNode(&shot->ray, m, scale);
            } else {
                geometry = areaGetItem(area, ITEM_SCENERY);
                shotTestNode(&shot->ray, geometry, area, &best, bestPoint, bestNormal, &bestArea);
                walls = areaGetItem(area, ITEM_MORE_WALLS);
                shotTestNode(&shot->ray, walls, area, &best, bestPoint, bestNormal, &bestArea);
                if (area->flags & AREA_HAS_DOOR) {
                    door = areaGetItem(area, ITEM_DOOR);
                } else {
                    door = 0;
                }
                if (area->flags & AREA_HAS_PLATFORM) {
                    platformRoot = areaGetItem(area, ITEM_PLATFORM);
                    platform = nodeGetChild(platformRoot, 0);
                } else {
                    platform = 0;
                }

                /* Door and platform are hit where they are now, not where they started. */
                if (door || platform) {
                    if (area->flags & AREA_TURNS) {
                        turned = areaGetItem(area, ITEM_PLACE);
                        if (turned) {
                            mat4InverseRigid(inverse, turned);
                            mat4TransformPoint(ray.origin, shot->ray.origin, inverse);
                            mat4TransformDirection(ray.direction, shot->ray.direction, inverse);
                            ray.length = shot->ray.length;
                            doorIsCloser = shotTestNode(&ray, door, area, &best, bestPoint,
                                                             bestNormal, &bestArea);
                            if (doorIsCloser) {
                                mat4TransformPoint(bestPoint, bestPoint, turned);
                                mat4TransformDirection(bestNormal, bestNormal, turned);
                            }
                            platformIsCloser = shotTestNode(&ray, platform, area, &best, bestPoint,
                                                            bestNormal, &bestArea);
                            if (platformIsCloser) {
                                mat4TransformPoint(bestPoint, bestPoint, turned);
                                mat4TransformDirection(bestNormal, bestNormal, turned);
                            }
                        }
                    } else {
                        place = areaGetItem(area, ITEM_PLACE);
                        if (place) {
                            vec3Subtract(shot->ray.origin, shot->ray.origin, place);
                            TEST_PLACED(door);
                            TEST_PLACED(platform);
                            vec3Add(shot->ray.origin, shot->ray.origin, place);
                        }
                    }
                }
            }
            blockDistance = blockRaycast(area, &shot->ray, point, normal);
            shotKeepCloser(blockDistance, &best, point, normal, bestPoint, bestNormal);
            boxDistance = boxRaycast(area, &shot->ray, point, normal, (Actor **)&box);
            boxIsCloser = shotKeepCloser(boxDistance, &best, point, normal, bestPoint, bestNormal);
            if (boxIsCloser) {
                hit = (Actor *)box;
                direct = 1;
            }
        }
    }

    /* Check whether the train or terrain is closer. Keep the train's transform for the impact mark. */
    trainDistance = trainRaycast(&shot->ray, point, normal, &moving, &target);
    trainIsCloser = shotKeepCloser(trainDistance, &best, point, normal, bestPoint, bestNormal);
    if (trainIsCloser) {
        holder = moving;
    }
    terrainDistance = terrainRaycast(&shot->ray, point, normal);
    terrainIsCloser = shotKeepCloser(terrainDistance, &best, point, normal, bestPoint, bestNormal);
    if (terrainIsCloser) {
        bestArea = 0;
    }

    /* The X offset from MESSAGE_SHIFT (shotReceive) moves the hit so far, and the ray for the actors. */
    bestPoint[0] += shot->shiftX;

    /* Shots from the player on foot, the train rider or a boss skip all actors of the shooter's kind. */
    ignored = 0;
    if (shot->owner) {
        if (shot->owner->kind == KIND_HUMAN) {
            ignored = KIND_HUMAN;
        }
        if (shot->owner->kind == KIND_RAIL_PLAYER) {
            ignored = KIND_RAIL_PLAYER;
        }
        if (shot->owner->kind == KIND_BOSS) {
            ignored = KIND_BOSS;
        }
    }
    shot->ray.origin[0] += shot->shiftX;
    actorDistance = actorRaycast(&shot->ray, point, normal, &target, ignored);
    shot->ray.origin[0] -= shot->shiftX;
    actorIsCloser = shotKeepCloser(actorDistance, &best, point, normal, bestPoint, bestNormal);
    if (actorIsCloser) {
        bestArea = 0;
        if (target) {
            hit = target;
        }
    }

    /* On foot the player can work a switch by shooting at it. */
    if (bestArea && shot->owner->kind == KIND_HUMAN) {
        trigger = MESSAGE_NONE;
        place = 0;
        if (bestArea->flags & AREA_TELLS_SHOT) {
            areaGetItem(bestArea, ITEM_SWITCH);
            place = areaGetItem(bestArea, ITEM_TRIGGER);
            trigger = MESSAGE_SWITCH_SHOT;
        }
        if (place) {
            SEND_TO(place, trigger);
        }
    }

    if (best > 0.0f) {
        /* Notify the target. An AT-AT hit produces an explosion and an AT-ST hit produces a flame. */
        if (hit) {
            if (!direct) {
                marks = 0;
            }
            impact = &message.shot;
            impact->hit.kind = MESSAGE_SHOT;
            impact->hit.sender = shot->owner;
            impact->hit.flags = shot->flags;
            impact->hit.position = bestPoint;
            impact->hit.normal = bestNormal;
            impact->hit.strength = shot->strength;
            impact->hit.part = 0;
            impact->direction = shot->ray.direction;
            SEND_TO(hit, message);
            hitKind = hit->kind;
            switch (hitKind) {
            case KIND_ATAT:
                effect = PARTICLE_KIND_EXPLOSION;
                break;
            case KIND_ATST:
                effect = PARTICLE_KIND_FLAME;
                break;
            case KIND_RAIL_PLAYER:
            case KIND_TRAIN_TROOPER:
                holder = hit->matrix;
                break;
            case KIND_SHIP:
                size = shipSize;
                break;
            }
        }

        /* The noise alerts the troopers near the place. */
        noiseRadiusSquared = 2500.0f;
        noise = &message.noise;
        noise->kind = MESSAGE_NOISE;
        noise->position = bestPoint;
        noise->rangeSquared = noiseRadiusSquared;
        actorSendAll(KIND_TROOPER, noise);
        actorSendAll(KIND_TRAIN_TROOPER, noise);

        /* End the shot and choose the impact effect and sound. A mark can travel with the train. */
        shot->flags |= SHOT_ENDS;
        if (SHOT_KIND(shot->flags) != SHOT_UNSEEN) {
            mark = MARK_IGNORED;
            if (marks && !(shot->flags & SHOT_SILENT)) {
                mark |= MARK_TURNED;
                bestPoint[0] = bestPoint[0] + bestNormal[0] * (markOffset * gLevelState.scale);
                bestPoint[1] = bestPoint[1] + bestNormal[1] * (markOffset * gLevelState.scale);
                bestPoint[2] = bestPoint[2] + bestNormal[2] * (markOffset * gLevelState.scale);
                if (holder) {
                    mark |= MARK_STICKS;
                }
                if (!(shot->flags & SHOT_NO_SOUND)) {
                    soundPlayAt(hitSound, hitPriority, hitPitch, hitVolume, bestPoint, 0);
                }
            }
            if (effect >= 0) {
                jitter = RANDOM();
                markSize = jitter + size;
                particleAddMark(bestPoint, bestNormal, effect, markSize, mark, holder);
            }
        }

        /* Use the impact position to decide whether to report a Star Destroyer hit to the Outrider. */
        if (shot->owner && shot->owner->kind == KIND_SHIP && marks && bestPoint[2] > minHeight
            && bestPoint[0] * bestPoint[0] + bestPoint[1] * bestPoint[1] > minRadiusSquared) {
            message.kind = MESSAGE_STAR_DESTROYER_HIT;
            actorSendAll(KIND_SHIP, &message);
        }
    }
    gRaysHitBacks = bothSides;
    return best;
}

/* Takes a shot out of use. */
void shotRemove(Shot *shot)
{
    shot->flags &= ~SHOT_IN_USE;
    shot->matrix[3][2] = -2000.0f;
}

/* Shots advance in shotUpdateLate rather than here. */
void shotUpdate(Shot *shot)
{
}

#define FLY(shot) \
    (shot)->length -= (shot)->speed * gFrameSeconds; \
    (shot)->matrix[3][0] += (shot)->velocity[0] * gFrameSeconds; \
    (shot)->matrix[3][1] += (shot)->velocity[1] * gFrameSeconds; \
    (shot)->matrix[3][2] += (shot)->velocity[2] * gFrameSeconds;

/* Tests the whole shot at first, then each new stretch of its flight. After a hit only its tail moves on. */
void shotUpdateLate(Shot *shot)
{
    /* guess: distinct distances for the first hit and a later impact. */
    float distance;
    Ray *ray;
    const float *velocity;
    const float *extent;
    float *position;
    float impact;
    Vec3 tip;

    if (!(shot->flags & SHOT_IN_USE)) {
        return;
    }
    if (shot->flags & SHOT_NEW) {
        shot->flags &= ~SHOT_NEW;
        distance = shotHitNearest(shot);
        if (distance > 0.0f) {
            shot->length = distance;
        }
    } else {
        shot->time -= gFrameSeconds;
        if (shot->time < 0.0f) {
            shotRemove(shot);
        } else if (shot->flags & SHOT_ENDS) {
            if (shot->length < shot->speed * gFrameSeconds) {
                shotRemove(shot);
            } else {
                FLY(shot)
            }
            if (shot->length < shot->speed * gFrameSeconds) {
                shotRemove(shot);
            } else {
                FLY(shot)
            }
        } else {
            velocity = shot->velocity;
            extent = shot->extent;
            position = shot->matrix[3];
            tip[0] = position[0] + extent[0];
            tip[1] = position[1] + extent[1];
            tip[2] = position[2] + extent[2];
            position[0] += velocity[0] * gFrameSeconds;
            position[1] += velocity[1] * gFrameSeconds;
            position[2] += velocity[2] * gFrameSeconds;
            ray = &shot->ray;
            ray->length = shot->speed * gFrameSeconds;
            ray->origin[0] = tip[0];
            ray->origin[1] = tip[1];
            ray->origin[2] = tip[2];
            impact = shotHitNearest(shot);
            if (impact > 0.0f) {
                shot->length = shot->length - ray->length + impact;
                if (shot->length <= 0.0f) {
                    shotRemove(shot);
                }
            }
        }
    }
}
