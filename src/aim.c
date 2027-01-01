#include "aim.h"
#include "angles.h"
#include "boss.h"
#include "distance.h"
#include "trace.h"
#include "transform.h"

/*
 * Aiming: the best target for an actor, the tasks of a boss, and the waypoints that the bosses follow.
 *
 * guess: one object for 0x800049E0..0x80005D77. There is padding in front of aimUpdate and behind
 * waypointFindNearest. Alignment also allows one to begin at pointRayUpdate.
 */

/* Updates aim distance, direction, and facing toward aim->target from matrix m. */
void aimUpdate(Aim *aim, const Mat4 m)
{
    Vec3 position;
    Vec3 offset;
    Vec3 forward;

    if (aim->target != 0) {
        vec3Copy(position, aim->target->matrix[3]);
        position[2] += aim->target->bottom + (aim->target->top - aim->target->bottom) / 2;

        offset[0] = position[0] - m[3][0];
        offset[1] = position[1] - m[3][1];
        offset[2] = position[2] - m[3][2];
        aim->distance = vec3Length(offset);
        vec3Normalize(offset);
        vec3Copy(forward, m[1]);
        vec3Normalize(forward);
        aim->facing = vec3Dot(forward, offset);
        vec3Copy(aim->direction, offset);

        offset[0] = position[0] - m[3][0];
        offset[1] = position[1] - m[3][1];
        offset[2] = 0.0f;
        vec3Normalize(offset);
        vec3Copy(forward, m[1]);
        forward[2] = 0.0f;
        vec3Normalize(forward);
        aim->flatFacing = vec3Dot(forward, offset);
        vec3Copy(aim->flatDirection, offset);
    }
}

/* Computes distance and unit direction from point toward away->ray.origin (flatDistance ignores z). */
void pointRayUpdate(PointRay *away, const Vec3 point)
{
    Vec3 offset;

    offset[0] = away->ray.origin[0] - point[0];
    offset[1] = away->ray.origin[1] - point[1];
    offset[2] = away->ray.origin[2] - point[2];
    away->distance = vec3Length(offset);
    away->ray.direction[0] = offset[0];
    away->ray.direction[1] = offset[1];
    away->ray.direction[2] = offset[2];
    vec3Normalize(away->ray.direction);
    offset[2] = 0.0f;
    away->flatDistance = vec3Length(offset);
}

/* Picks the nearest target within range and a facing cone (preferring a locked target). */

/* Nearest object of one kind within range and within the cone given by minFacing. */
void aimFindOfKind(Aim *aim, const Target *viewer, const Vec3 origin, int kind, float range,
                   float minFacing)
{
    Vec3 position;
    Vec3 forward;
    Vec3 offset;
    Vec3 direction;
    float distance, facing;
    float bestDistance, bestFacing;
    Target *object;
    Target *best;
    int count;
    int i;

    count = actorCount(kind);
    best = 0;
    bestDistance = range;
    bestFacing = 1.0f;
    direction[0] = 0.0f;
    direction[1] = 0.0f;
    direction[2] = 0.0f;
    mat4GetRowVec3(viewer->matrix, 1, forward);
    for (i = 0; i < count; i++) {
        object = actorGet(kind, i);
        if (object != 0 && (object == 0 || !(object->flags & ACTOR_IGNORED))) {
            mat4GetRowVec3(object->matrix, 3, position);
            position[2] += object->bottom + (object->top - object->bottom) / 2;
            offset[0] = position[0] - origin[0];
            offset[1] = position[1] - origin[1];
            offset[2] = position[2] - origin[2];
            distance = vec3Length(offset);
            vec3Normalize(offset);
            facing = vec3Dot(forward, offset);
            if (facing >= minFacing) {
                if (object == aim->locked && aim->locked != 0) {
                    if (distance < range) {
                        best = object;
                        bestDistance = distance;
                        bestFacing = facing;
                        direction[0] = offset[0];
                        direction[1] = offset[1];
                        direction[2] = offset[2];
                        break;
                    }
                } else if (distance < bestDistance) {
                    best = object;
                    bestDistance = distance;
                    bestFacing = facing;
                    direction[0] = offset[0];
                    direction[1] = offset[1];
                    direction[2] = offset[2];
                }
            }
        }
    }
    aim->target = best;
    aim->facing = bestFacing;
    aim->distance = bestDistance;
    aim->direction[0] = direction[0];
    aim->direction[1] = direction[1];
    aim->direction[2] = direction[2];
}

/* Finds the nearest (or locked) target across a zero-terminated list of actor kinds. */
void aimFind(Aim *aim, const Target *viewer, const Vec3 origin, const int *kinds,
             float range, float minFacing)
{
    Aim best;
    Aim found;

    best.target = 0;
    best.distance = range;
    best.facing = 1.0f;
    vec3Copy(best.direction, viewer->pose.angles);  /* no direction, but nothing reads it before a target is found */
    best.kind = 0;
    best.locked = aim->locked;
    found.locked = aim->locked;
    while (*kinds != 0) {
        aimFindOfKind(&found, viewer, origin, *kinds, range, minFacing);
        if (found.target == aim->locked && aim->locked != 0) {
            best.target = found.target;
            best.distance = found.distance;
            best.facing = found.facing;
            best.direction[0] = found.direction[0];
            best.direction[1] = found.direction[1];
            best.direction[2] = found.direction[2];
            best.kind = *kinds;
            break;
        }
        if (found.target != 0 && found.distance <= best.distance) {
            best.target = found.target;
            best.distance = found.distance;
            best.facing = found.facing;
            best.direction[0] = found.direction[0];
            best.direction[1] = found.direction[1];
            best.direction[2] = found.direction[2];
            best.kind = *kinds;
        }
        kinds++;
    }
    if (best.target != 0) {
        aim->target = best.target;
        aim->distance = best.distance;
        aim->facing = best.facing;
        aim->direction[0] = best.direction[0];
        aim->direction[1] = best.direction[1];
        aim->direction[2] = best.direction[2];
        aim->kind = best.kind;
    }
}

/* First object hit by a ray along row 1 of m. offset is relative to m. */
Target *aimFirstOnRay(const Mat4 m, const Vec3 offset, float length)
{
    Target *target;
    float distance;
    Mat4 muzzle;
    Vec3 moved;
    Ray ray;
    Vec3 hit;
    Vec3 normal;

    target = 0;
    mat4TransformDirection(moved, offset, m);
    muzzle[0][0] = m[0][0];
    muzzle[0][1] = m[0][1];
    muzzle[0][2] = m[0][2];
    muzzle[0][3] = m[0][3];
    muzzle[1][0] = m[1][0];
    muzzle[1][1] = m[1][1];
    muzzle[1][2] = m[1][2];
    muzzle[1][3] = m[1][3];
    muzzle[2][0] = m[2][0];
    muzzle[2][1] = m[2][1];
    muzzle[2][2] = m[2][2];
    muzzle[2][3] = m[2][3];
    muzzle[3][0] = m[3][0];
    muzzle[3][1] = m[3][1];
    muzzle[3][2] = m[3][2];
    muzzle[3][3] = m[3][3];
    muzzle[3][0] += moved[0];
    muzzle[3][1] += moved[1];
    muzzle[3][2] += moved[2];
    COPY3(ray.direction, muzzle[1]);
    COPY3(ray.origin, muzzle[3]);
    ray.length = length;
    distance = actorRaycast(&ray, hit, normal, &target, 0);
    if (distance < 0.0f) {
        target = 0;
    }
    return target;
}

/* Signed angle in degrees from forward to point, in the plane through origin. */
float planeSignedAngle(const Vec3 origin, const Vec3 forward, const Vec3 side, const Vec3 normal,
                       const Vec3 point)
{
    Vec4 plane;
    Vec3 projected;
    Vec3 offset;
    float angle;                /* at first the length of offset */
    float scale;

    planeThroughPoint(plane, normal, origin);
    planeNearestPoint(plane, point, projected);
    offset[0] = projected[0] - origin[0];
    offset[1] = projected[1] - origin[1];
    offset[2] = projected[2] - origin[2];
    angle = vec3Length(offset);
    if (angle > 0.01f) {
        scale = 1.0f / angle;
        offset[0] *= scale;
        offset[1] *= scale;
        offset[2] *= scale;
        angle = offset[0] * forward[0] + offset[1] * forward[1] + offset[2] * forward[2];
        if (angle > 1.0f) {
            angle = 1.0f;
        }
        if (angle < -1.0f) {
            angle = -1.0f;
        }
        angle = acosDegrees(angle);
        if (offset[0] * side[0] + offset[1] * side[1] + offset[2] * side[2] > 0.0) {
            angle = -angle;
        }
    } else {
        angle = 180.0f;
    }
    return angle;
}

#define TASK_KINDS 6

typedef int (*TaskHandler)(Boss *boss, const Task *task);
/* Handlers for each boss task kind, indexed by Task.kind. */
TaskHandler gBossTaskHandlers[TASK_KINDS] = {
    0, bossTaskTurn, bossTaskUnused, bossTaskChase, bossTaskWhileAlive, bossTaskIdle
};

/* Sorts list->order by descending task priority. */
void taskListSort(TaskList *list)
{
    int i, j;
    int priority;
    int current;
    unsigned short *order;

    order = list->order;
    for (i = 1; i < TASK_COUNT; i++) {
        if (list->tasks[order[i]].kind != 0) {
            priority = list->tasks[order[i]].priority;
        } else {
            priority = LOWEST_PRIORITY;
        }
        j = i;
        current = order[i];
        /* PAL reads the preceding index before testing j, even at the front. */
        while (list->tasks[order[j - 1]].priority < priority && j > 0) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = current;
    }
}

/* Resets a boss task list, its goal fields, and all task slots. */
void taskListReset(TaskList *list)
{
    int i, j;
    Task *task;

    list->mask = TASK_MASK_ALL;
    list->minPriority = LOWEST_PRIORITY;
    list->total = 0;
    list->limit = 0;
    list->time = 0.0f;
    vec3Set(list->goal, 0, 0, 0);
    vec3Set(list->toGoal, 0, 0, 0);
    list->goalRadius = 1.0f;
    list->distance = 0.0f;
    list->flatDistance = 0.0f;
    for (i = 0; i < TASK_COUNT; i++) {
        list->order[i] = i;
        task = &list->tasks[i];
        for (j = 0; j < 5; j++) {
            task->values[j] = 0;
        }
        task->kind = 0;
        task->priority = LOWEST_PRIORITY;
        task->unk1C = LOWEST_PRIORITY;
        task->last = list->time;
        task->interval = 0.0f;
        task->flags = 0;
    }
}

/* Calls what is due, in the order of priority, until the limit is used up. */
void taskListRun(Boss *boss, TaskList *list, float elapsed)
{
    int i;
    Task *task;
    TaskHandler handler;

    list->time += elapsed;
    list->total = 0;
    for (i = 0; i < TASK_COUNT && list->total < list->limit; i++) {
        task = &list->tasks[list->order[i]];
        if ((task->flags & TASK_ACTIVE) && task->priority >= list->minPriority
            && (task->flags & list->mask) && task->kind != 0
            && list->time - task->last >= task->interval) {
            if (task->kind < TASK_KINDS) {
                handler = gBossTaskHandlers[task->kind];
                list->total += handler(boss, task);
            }
            task->last = list->time;
        }
    }
    taskListSort(list);
}

#define FAR_AWAY 100000.0f

/* Builds the waypoints from plain tables of positions and links. */
void waypointBuild(Waypoint *points, const Vec3 *positions, const int links[][LINK_COUNT],
                   int count)
{
    int i, j;
    int link;
    Vec3 offset;
    float distance;             /* guess: a local, as in the same step of waypointsFromLevel */

    for (i = 0; i < count; i++) {
        vec3Copy(points[i].position, positions[i]);
        for (j = 0; j < LINK_COUNT; j++) {
            link = links[i][j];
            if (link != NO_LINK) {
                points[i].flags[j] = 0;
                if (link < 0) {
                    link = -link;
                    MARK_JUMP(points[i].flags[j]);
                }
                points[i].links[j] = link;
                vec3Subtract(offset, positions[i], positions[link]);
                distance = vec3Length(offset);
                points[i].lengths[j] = distance;
            } else {
                points[i].links[j] = NO_LINK;
            }
        }
    }
}

/* Next waypoint on the shortest way from start to goal, or start if it is the goal or a point without links comes up.
 * If the goal cannot be reached although all points have links, the loop does not end. */
int waypointFindNext(const Waypoint *points, Step *steps, int *flag, int count, int start, int goal)
{
    int i;
    int current;
    int next;
    int closed;
    float distance;
    float reached;
    float best;
    Vec3 offset;
    const Waypoint *point;

    reached = 0.0f;
    if (start == goal) {
        return start;
    }
    for (i = 0; i < count; i++) {
        steps[i].previous = NO_LINK;
        steps[i].distance = FAR_AWAY;
        steps[i].done = 0;
    }
    steps[start].distance = 0.0f;
    steps[start].done = 1;
    current = start;
    while (current != goal) {
        closed = 0;
        point = &points[current];
        for (i = 0; i < LINK_COUNT; i++) {
            next = point->links[i];
            if (next != start) {
                if (next != NO_LINK && steps[next].done == 0) {
                    vec3Subtract(offset, point->position, points[next].position);
                    distance = vec3Length(offset) + reached;
                    if (distance < steps[next].distance) {
                        steps[next].distance = distance;
                        steps[next].previous = current;
                    }
                } else if (next == NO_LINK) {
                    closed++;
                }
            }
        }
        if (closed == LINK_COUNT) {
            return start;
        }
        best = FAR_AWAY;
        for (i = 0; i < count; i++) {
            if (steps[i].done == 0 && steps[i].distance < best) {
                best = steps[i].distance;
                current = i;
            }
        }
        steps[current].done = 1;
        reached = best;
    }
    while (steps[current].previous != start) {
        current = steps[current].previous;
    }
    i = 0;
    while (points[start].links[i] != current) {
        i++;
    }
    *flag = points[start].flags[i];
    return current;
}

/* Fills out with the eight nearest waypoints, the nearest first. */
int waypointFindNearest(const Waypoint *points, int count, const Vec3 position, Area *unused, Nearest *out)
{
    int i, j, k;
    float distance;
    Vec3 offset;

    i = 0;
    for (j = 0; j < 8; j++) {
        out->distances[j] = FAR_AWAY;
        out->indices[j] = 0;
    }
    while (i < count) {
        vec3Subtract(offset, position, points[i].position);
        distance = vec3Length(offset);
        for (j = 0; j < 8; j++) {
            if (distance < out->distances[j]) {
                for (k = 7; k > j; k--) {
                    out->distances[k] = out->distances[k - 1];
                    out->indices[k] = out->indices[k - 1];
                }
                out->distances[j] = distance;
                out->indices[j] = i;
                j = 100;        /* stop scanning after insertion */
            }
        }
        i++;
    }
    return out->indices[0];
}
