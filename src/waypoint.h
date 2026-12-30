#ifndef SOTE_WAYPOINT_H
#define SOTE_WAYPOINT_H

#include "area.h"

/* guess: the routing graph shared by the path builder and actor movement. */
#define LINK_COUNT 8
#define LINK_NEGATIVE 1
#define NO_LINK 9999

/* guess: a one-pass macro. It keeps func_800055D8 exact and gives func_8004011C its saved registers. */
#define MARK_NEGATIVE(flag) do { (flag) |= LINK_NEGATIVE; } while (0)

typedef struct Waypoint {
    int links[LINK_COUNT];
    float lengths[LINK_COUNT];  /* 0x20 */
    int flags[LINK_COUNT];      /* 0x40, LINK_NEGATIVE if the original number was negative */
    Vec3 position;              /* 0x60 */
} Waypoint;

typedef struct Step {
    int previous;
    float distance;
    int done;
} Step;

typedef struct Nearest {
    float distances[8];
    int indices[8];             /* 0x20 */
} Nearest;

void func_800055D8(Waypoint *points, const Vec3 *positions, const int links[][LINK_COUNT],
                   int count);
int func_80005724(const Waypoint *points, Step *steps, int *flag, int count, int start, int goal);
int func_80005BA4(const Waypoint *points, int count, const Vec3 position, Area *unused, Nearest *out);

#endif
