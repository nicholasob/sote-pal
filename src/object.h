#ifndef SOTE_OBJECT_H
#define SOTE_OBJECT_H

#include "matrix.h"

struct Gfx;
struct Surface;

/*
 * guess: the record boundaries come from the loads here and from the
 * callers at 0x80003C88..0x80004340. No original declaration is known.
 */
typedef struct Pose {
    Vec3 position;
    Vec3 angles;
} Pose;

/* Values of Mesh.primitiveType */
#define MESH_TRIANGLES 3
#define MESH_QUADS 4
#define MESH_STRIPS 5
#define MESH_STRIPS_7 7         /* also triangle strips, handled identically to MESH_STRIPS */

typedef struct Mesh {
    float bounds[2][3];         /* 0x00, minimum, then maximum */
    short primitiveCount;       /* 0x18 */
    short primitiveType;        /* 0x1A, MESH_* */
    int *stripLengths;          /* 0x1C, one per primitive for strip types */
    unsigned short *indices;    /* 0x20, collision vertex indices, or null */
    struct Surface *surface;    /* 0x24 */
    struct Gfx *list;           /* 0x28, display list */
} Mesh;

/* Values and bits of Node.type */
#define NODE_MESHES 0x3064          /* holds Mesh parts to draw or collide */
#define NODE_CHILDREN 0x4000        /* bit set on node types that hold child nodes */
#define NODE_GROUP 0x5064           /* draws or visits all children */
#define NODE_CHOICE 0x5065          /* draws only the child chosen by state.selected */
#define NODE_TRANSFORM 0xD064       /* static transform matrix, single-buffered */
#define NODE_MOVING 0xD065          /* one moving matrix per render bank, two banks in all */

typedef struct Node {
    unsigned short type;        /* 0x00, NODE_* */
    unsigned short flags;       /* 0x02, NODE_* flags */
    int frame;                  /* 0x04, gFrameNumber when cached display list was built */
    struct Gfx *displayList;    /* 0x08, cached display list */
    int count;                  /* 0x0C, length of the array below */
    union {
        struct Node **children;
        Mesh **meshes;
    } list;                     /* 0x10 */
    union {
        float transform[4][3];  /* row 3 is the translation */
        int selected;           /* which child is shown by NODE_CHOICE */
    } state;                    /* 0x14 */
} Node;

/* Bits of Node.flags and DrawNode.flags */
#define NODE_DIRTY_BANK_1 0x1       /* transform needs packing for bank 1 (or static transform) */
#define NODE_DIRTY_BANK_0 0x2       /* transform needs packing for bank 0 */
#define NODE_TRANSFORM_CHANGED (NODE_DIRTY_BANK_1 | NODE_DIRTY_BANK_0)
#define NODE_LAYER_SHIFT 2
#define NODE_LAYER_MASK 0xC         /* bits 2..3: draw-order layer (3 first, 0 last) */
#define NODE_LAYER_BITS(layer) ((layer) << NODE_LAYER_SHIFT)
#define NODE_LAYER(node) (((node)->flags & NODE_LAYER_MASK) >> NODE_LAYER_SHIFT)
#define NODE_VISIBLE 0xFF00         /* a nonzero high byte allows drawing */

void nodeSetPosition(Node *node, float x, float y, float z);
void nodeSetMatrix(Node *node, const Mat4 m);
void nodeGetMatrix(const Node *node, Mat4 m);
void nodeCopyMatrix(const Node *node, Mat4 m);
void nodeSelect(Node *node, int selected);
int nodeGetSelected(const Node *node);
int nodeGetType(const Node *node);
int nodeCountChildren(const Node *node);
Node *nodeGetChild(const Node *node, int index);
int meshGetPrimitiveCount(const Mesh *mesh);
int meshGetPrimitiveType(const Mesh *mesh);
int *meshGetStripLengths(const Mesh *mesh);
void meshGetVertices(const Mesh *mesh, int set, void **vertices, unsigned short **indices);
void meshGetBounds(const Mesh *mesh, float bounds[2][3]);
int nodeCountMeshes(const Node *node);
Mesh *nodeGetMesh(const Node *node, int index);
short nodeSetVisible(Node *node, int index, int value, int unused3, int unused4);
short nodeGetVisible(const Node *node, int index);

/* value of nodeSetVisible */
#define NODE_HIDDEN 0
#define NODE_SHOWN 0xFFFF
#define SHOW_NODE(node) nodeSetVisible(node, 0, NODE_SHOWN, 0, 0)
#define HIDE_NODE(node) nodeSetVisible(node, 0, NODE_HIDDEN, 0, 0)

#endif
