#ifndef SOTE_WAYPOINT_H
#define SOTE_WAYPOINT_H

#include "area.h"

/* guess: the routing graph shared by the path builder and actor movement. */
#define LINK_COUNT 8
#define LINK_JUMP 1             /* 'IG88' jumps this way, the number in the level data is negative */
#define NO_LINK 9999

/* guess: a one-pass macro. It keeps waypointBuild exact and gives waypointsFromLevel its saved registers. */
#define MARK_JUMP(flag) do { (flag) |= LINK_JUMP; } while (0)

typedef struct Waypoint {
    int links[LINK_COUNT];
    float lengths[LINK_COUNT];  /* 0x20 */
    int flags[LINK_COUNT];      /* 0x40, LINK_JUMP or 0 */
    Vec3 position;              /* 0x60 */
} Waypoint;

/* What waypointFindNext notes for each waypoint */
typedef struct Step {
    int previous;               /* on the way from the start */
    float distance;             /* from the start */
    int done;
} Step;

/* The nearest waypoints of a place, the first one is the nearest */
typedef struct Nearest {
    float distances[8];
    int indices[8];             /* 0x20 */
} Nearest;

void waypointBuild(Waypoint *points, const Vec3 *positions, const int links[][LINK_COUNT],
                   int count);
int waypointFindNext(const Waypoint *points, Step *steps, int *flag, int count, int start, int goal);
int waypointFindNearest(const Waypoint *points, int count, const Vec3 position, Area *unused, Nearest *out);

#endif
