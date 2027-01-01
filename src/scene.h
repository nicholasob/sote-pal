#ifndef SOTE_SCENE_H
#define SOTE_SCENE_H

#include "object.h"

/* Sphere visibility tests. */
int nodeCullSphere(const Vec3 point, float radius, Node *node);
int nodeCullSphereAngle(const Vec3 point, float radius, Node *node, int unused, float limit);

/* A negative distance ends each list. The first selector can either
 * descend through the node tree or choose one of the immediate children. */
#define DETAIL_NESTED 1
#define DETAIL_CHILDREN 2

void nodeShowDetailBelow(Node *node, int level);
int nodeShowDetail(const Vec3 point, Node *node, const float *distances, int flags);
void nodeSelectBelow(Node *node, int level);
int nodeSelectDetail(const Vec3 point, Node *node, const float *distances);

#endif
