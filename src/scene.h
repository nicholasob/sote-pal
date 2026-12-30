#ifndef SOTE_SCENE_H
#define SOTE_SCENE_H

#include "object.h"

/* Sphere visibility tests. */
int func_800BA070(const Vec3 point, float radius, Node *node);
int func_800BA0A4(const Vec3 point, float radius, Node *node, int unused, float limit);

/* A negative distance ends each list. The first selector can either
 * descend through the node tree or choose one of the immediate children.
 * guess: flag names. */
#define DETAIL_NESTED 1
#define DETAIL_CHILDREN 2

void func_800BA404(Node *node, int level);
int func_800BA5C8(const Vec3 point, Node *node, const float *distances, int flags);
void func_800BA760(Node *node, int level);
int func_800BA834(const Vec3 point, Node *node, const float *distances);

#endif
