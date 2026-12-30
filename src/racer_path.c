#include "racer_math.h"
#include "node_state.h"
#include "scenery.h"
#include "terrain.h"
#include "actor_message.h"
#include "particle_spawn.h"
#include "frame_time.h"
#include "sound_driver.h"

/*
 * The way of a shot through the level, and what it hits.
 * guess: all names.
 */

/* guess: one test for a translated door or platform, and one way to send a local event. */
#define TEST_PLACED(part) \
    do { \
        if (func_800332B8(&shot->ray, (part), area, &best, bestPoint, bestNormal, &bestArea)) { \
            vec3Add(bestPoint, bestPoint, place); \
        } \
    } while (0)

#define SEND_TO(target, event) \
    do { \
        func_80026744((target), &(event)); \
    } while (0)

/* 'shot', 'nois' and 'Stds' share the same address. */
typedef union ShotEvent {
    int kind;
    DirectedShot shot;
    NoiseMessage noise;
} ShotEvent;

/* guess: bits for func_80064D38, which shows the hit */
#define MARK_TURNED 1           /* along the normal */
#define MARK_UNK4 4
#define MARK_STICKS 8           /* with the parent matrix */

extern int D_800D1180;          /* guess: rays also hit the back of a triangle */

float func_80035910(Area *area, const Ray *ray, Vec3 hit, Vec3 normal);
float func_80055048(Area *area, const Ray *ray, Vec3 hit, Vec3 normal, Boxx **hitBox);
float func_800A3BA8(const Ray *ray, Vec3 hit, Vec3 normal, float (**matrix)[4], Actor **target);

/* Tests the ray of a shot against everything near it. Returns the distance, or -1. */
float func_800335C0(Shot *shot)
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
    Boxx *box;

    /* guess: impact and sound settings. */
    const float baseSize = 1.5f, fighterSize = 0.5f;
    const int hitSound = 0x4B, hitPriority = 4;
    const float hitPitch = 0.25f;
    const int hitVolume = 17000;
    /* Limits for sending 'Stds' to the fighter. */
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
    /* guess: the same intermediate distances and nodes as in func_80065738, plus terrain. */
    float localDistance;
    float wallDistance;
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
    effect = 0;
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
    bothSides = D_800D1180;
    if (shot->flags & SHOT_BOTH_SIDES) {
        D_800D1180 = 1;
    }
    if (shot->areas) {
        for (i = 0; shot->areas[i]; i++) {
            area = shot->areas[i];
            areaFlags = area->flags;
            if (areaFlags & AREA_HAS_MATRIX) {
                if (areaFlags & AREA_AT_POSITION) {
                    offsetNode = func_80019038(area, ITEM_OFFSET_NODE);
                    func_800113E8(offsetNode, m);
                    translation = m[3];
                    areaPosition = area->position;
                    translation[0] = translation[0] + areaPosition[0];
                    translation[1] = translation[1] + areaPosition[1];
                    translation[2] = translation[2] + areaPosition[2];
                } else {
                    matrixNode = func_80019038(area, ITEM_MATRIX_NODE);
                    func_80011468(matrixNode, m);
                }
                scale = func_80033338(&shot->ray, m);
                node = func_80019038(area, ITEM_NODE_9);
                if (node) {
                    localDistance = func_80004598(node, &shot->ray, point, normal);
                    distance = localDistance * scale;
                    if (distance >= 0.0f) {
                        mat4TransformPoint(point, point, m);
                        mat4Rotate(normal, normal, m);
                    }
                    nodeIsCloser = func_80033224(distance, &best, point, normal, bestPoint, bestNormal);
                    if (nodeIsCloser) {
                        bestArea = area;
                    }
                }
                func_80033544(&shot->ray, m, scale);
            } else {
                geometry = func_80019038(area, ITEM_NODE_9);
                func_800332B8(&shot->ray, geometry, area, &best, bestPoint, bestNormal, &bestArea);
                walls = func_80019038(area, ITEM_WALLS_8);
                func_800332B8(&shot->ray, walls, area, &best, bestPoint, bestNormal, &bestArea);
                if (area->flags & AREA_HAS_DOOR) {
                    door = func_80019038(area, ITEM_DOOR);
                } else {
                    door = 0;
                }
                if (area->flags & AREA_HAS_PLATFORM) {
                    platformRoot = func_80019038(area, ITEM_PLATFORM);
                    platform = func_80011508(platformRoot, 0);
                } else {
                    platform = 0;
                }
                if (door || platform) {
                    if (area->flags & AREA_TURNS) {
                        turned = func_80019038(area, ITEM_PLACE);
                        if (turned) {
                            mat4InverseRigid(inverse, turned);
                            mat4TransformPoint(ray.origin, shot->ray.origin, inverse);
                            mat4Rotate(ray.direction, shot->ray.direction, inverse);
                            ray.length = shot->ray.length;
                            doorIsCloser = func_800332B8(&ray, door, area, &best, bestPoint,
                                                             bestNormal, &bestArea);
                            if (doorIsCloser) {
                                mat4TransformPoint(bestPoint, bestPoint, turned);
                                mat4Rotate(bestNormal, bestNormal, turned);
                            }
                            platformIsCloser = func_800332B8(&ray, platform, area, &best, bestPoint,
                                                             bestNormal, &bestArea);
                            if (platformIsCloser) {
                                mat4TransformPoint(bestPoint, bestPoint, turned);
                                mat4Rotate(bestNormal, bestNormal, turned);
                            }
                        }
                    } else {
                        place = func_80019038(area, ITEM_PLACE);
                        if (place) {
                            vec3Subtract(shot->ray.origin, shot->ray.origin, place);
                            TEST_PLACED(door);
                            TEST_PLACED(platform);
                            vec3Add(shot->ray.origin, shot->ray.origin, place);
                        }
                    }
                }
            }
            wallDistance = func_80035910(area, &shot->ray, point, normal);
            func_80033224(wallDistance, &best, point, normal, bestPoint, bestNormal);
            boxDistance = func_80055048(area, &shot->ray, point, normal, &box);
            boxIsCloser = func_80033224(boxDistance, &best, point, normal, bestPoint, bestNormal);
            if (boxIsCloser) {
                hit = (Actor *)box;
                direct = 1;
            }
        }
    }
    trainDistance = func_800A3BA8(&shot->ray, point, normal, &moving, &target);
    trainIsCloser = func_80033224(trainDistance, &best, point, normal, bestPoint, bestNormal);
    if (trainIsCloser) {
        holder = moving;
    }
    terrainDistance = func_80020E50(&shot->ray, point, normal);
    terrainIsCloser = func_80033224(terrainDistance, &best, point, normal, bestPoint, bestNormal);
    if (terrainIsCloser) {
        bestArea = 0;
    }

    /* Only the actor test uses the X offset from 'SKIP' (func_800344D4). */
    bestPoint[0] += shot->unkB4;
    ignored = 0;
    if (shot->owner) {
        if (shot->owner->kind == 'Humn') {
            ignored = 'Humn';
        }
        if (shot->owner->kind == 'HumT') {
            ignored = 'HumT';
        }
        if (shot->owner->kind == 'Boss') {
            ignored = 'Boss';
        }
    }
    shot->ray.origin[0] += shot->unkB4;
    actorDistance = func_80026940(&shot->ray, point, normal, &target, ignored);
    shot->ray.origin[0] -= shot->unkB4;
    actorIsCloser = func_80033224(actorDistance, &best, point, normal, bestPoint, bestNormal);
    if (actorIsCloser) {
        bestArea = 0;
        if (target) {
            hit = target;
        }
    }

    if (bestArea && shot->owner->kind == 'Humn') {
        trigger = 'None';
        place = 0;
        if (bestArea->flags & 0x8000) {
            func_80019038(bestArea, ITEM_SWITCH);
            place = func_80019038(bestArea, ITEM_TRIGGER);
            trigger = 'Shot';
        }
        if (place) {
            SEND_TO(place, trigger);
        }
    }

    if (best > 0.0f) {
        if (hit) {
            if (!direct) {
                marks = 0;
            }
            impact = &message.shot;
            impact->hit.kind = 'shot';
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
            case 'ATAT':
                effect = 2;
                break;
            case 'ATST':
                effect = 1;
                break;
            case 'HumT':
            case 'TTrp':
                holder = hit->matrix;
                break;
            case 'Stft':
                size = fighterSize;
                break;
            }
        }
        noiseRadiusSquared = 2500.0f;
        noise = &message.noise;
        noise->kind = 'nois';
        noise->position = bestPoint;
        noise->range = noiseRadiusSquared;
        func_800267BC('Trop', noise);
        func_800267BC('TTrp', noise);

        shot->flags |= SHOT_ENDS;
        if (SHOT_KIND(shot->flags) != SHOT_UNK3) {
            mark = MARK_UNK4;
            if (marks && !(shot->flags & SHOT_SILENT)) {
                mark |= MARK_TURNED;
                bestPoint[0] = bestPoint[0] + bestNormal[0] * (markOffset * D_80113100.unkCE8);
                bestPoint[1] = bestPoint[1] + bestNormal[1] * (markOffset * D_80113100.unkCE8);
                bestPoint[2] = bestPoint[2] + bestNormal[2] * (markOffset * D_80113100.unkCE8);
                if (holder) {
                    mark |= MARK_STICKS;
                }
                if (!(shot->flags & SHOT_NO_SOUND)) {
                    func_8000743C(hitSound, hitPriority, hitPitch, hitVolume, bestPoint, 0);
                }
            }
            if (effect >= 0) {
                jitter = RANDOM();
                markSize = jitter + size;
                func_80064D38(bestPoint, bestNormal, effect, markSize, mark, holder);
            }
        }
        if (shot->owner && shot->owner->kind == 'Stft' && marks && bestPoint[2] > minHeight
            && bestPoint[0] * bestPoint[0] + bestPoint[1] * bestPoint[1] > minRadiusSquared) {
            message.kind = 'Stds';
            func_800267BC('Stft', &message);
        }
    }
    D_800D1180 = bothSides;
    return best;
}

/* Takes a shot out of use. */
void func_80034020(Shot *shot)
{
    shot->flags &= ~SHOT_IN_USE;
    shot->matrix[3][2] = -2000.0f;
}

void func_80034044(Shot *shot)
{
}

#define FLY(shot) \
    (shot)->length -= (shot)->speed * D_80190068; \
    (shot)->matrix[3][0] += (shot)->velocity[0] * D_80190068; \
    (shot)->matrix[3][1] += (shot)->velocity[1] * D_80190068; \
    (shot)->matrix[3][2] += (shot)->velocity[2] * D_80190068;

void func_8003404C(Shot *shot)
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
        distance = func_800335C0(shot);
        if (distance > 0.0f) {
            shot->length = distance;
        }
    } else {
        shot->time -= D_80190068;
        if (shot->time < 0.0f) {
            func_80034020(shot);
        } else if (shot->flags & SHOT_ENDS) {
            if (shot->length < shot->speed * D_80190068) {
                func_80034020(shot);
            } else {
                FLY(shot)
            }
            if (shot->length < shot->speed * D_80190068) {
                func_80034020(shot);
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
            position[0] += velocity[0] * D_80190068;
            position[1] += velocity[1] * D_80190068;
            position[2] += velocity[2] * D_80190068;
            ray = &shot->ray;
            ray->length = shot->speed * D_80190068;
            ray->origin[0] = tip[0];
            ray->origin[1] = tip[1];
            ray->origin[2] = tip[2];
            impact = func_800335C0(shot);
            if (impact > 0.0f) {
                shot->length = shot->length - ray->length + impact;
                if (shot->length <= 0.0f) {
                    func_80034020(shot);
                }
            }
        }
    }
}
