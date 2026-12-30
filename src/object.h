#ifndef SOTE_OBJECT_H
#define SOTE_OBJECT_H

#include "matrix.h"

/*
 * guess: names and record boundaries come from the loads here and from the
 * callers at 0x80003C88..0x80004340. No original declaration is known.
 */
typedef struct Pose {
    Vec3 position;
    Vec3 angles;
} Pose;

typedef struct Mesh {
    float bounds[2][3];         /* minimum, then maximum: compared by func_80004340 */
    short primitiveCount;       /* 0x18 */
    short primitiveType;        /* 0x1A, func_800039A8 handles 3, 4, 5 and 7 */
    int *stripLengths;          /* 0x1C, one per primitive for types 5 and 7 */
    unsigned short *indices;    /* 0x20 */
} Mesh;

typedef struct Node {
    unsigned short type;        /* 0x00, 0x3064 holds meshes, bit 0x4000 holds children */
    unsigned short flags;       /* 0x02 */
    int unk4;
    int unk8;
    int count;                  /* 0x0C, length of the array below */
    union {
        struct Node **children;
        Mesh **meshes;
    } list;                     /* 0x10 */
    union {
        float transform[4][3];  /* row 3 is the translation */
        int selected;           /* guess: which child is shown */
    } state;                    /* 0x14 */
} Node;

#define NODE_TRANSFORM_CHANGED 3 /* guess: meaning of the two flag bits */

void func_8001134C(Node *node, float x, float y, float z);
void func_80011378(Node *node, const Mat4 m);
void func_800113E8(const Node *node, Mat4 m);
void func_80011468(const Node *node, Mat4 m);
void func_800114E8(Node *node, int selected);
int func_800114F0(const Node *node);
int func_800114F8(const Node *node);
int func_80011500(const Node *node);
Node *func_80011508(const Node *node, int index);
int func_80011530(const Mesh *mesh);
int func_80011538(const Mesh *mesh);
int *func_80011540(const Mesh *mesh);
void func_80011548(const Mesh *mesh, int set, void **vertices, unsigned short **indices);
void func_80011574(const Mesh *mesh, float bounds[2][3]);
int func_800115A8(const Node *node);
Mesh *func_800115B0(const Node *node, int index);
short func_8001193C(Node *node, int index, int value, int unused3, int unused4);
short func_80011970(const Node *node, int index);

#endif
