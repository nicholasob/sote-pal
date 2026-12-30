#ifndef SOTE_RENDER_NODES_H
#define SOTE_RENDER_NODES_H

#include "gfx.h"
#include "object.h"
#include "area.h"

/* guess: all names. The records are those that func_800BC6D0 draws, see Node in object.h for the common part. */

/* Types of a node */
#define NODE_MESHES 0x3064          /* parts to draw */
#define NODE_GROUP 0x5064
#define NODE_CHOICE 0x5065          /* only one of the children is drawn */
#define NODE_TRANSFORM 0xD064       /* the transform belongs to one picture */
#define NODE_MOVING 0xD065          /* the transform belongs to both pictures that are in work */

typedef struct Vertex {
    short x;
    short y;
    short z;
    short flag;
    short s;
    short t;
    unsigned short redGreen;        /* 0x0C, two bytes that are written as one */
    unsigned short blueAlpha;       /* 0x0E */
} Vertex;

typedef struct Texture {
    short width;                    /* 0x00, in the units of the tile size */
    short height;                   /* 0x02 */
    short kind;                     /* 0x04, row in D_800E8E30 */
    short unk6;
    Gfx *load;                      /* 0x08 */
} Texture;

typedef struct Surface {
    int flags;                      /* 0x00, SURFACE_* */
    short s;                        /* 0x04, or red and green */
    short t;                        /* 0x06, or blue and alpha */
    Texture *texture;               /* 0x08 */
} Surface;

typedef struct DrawMesh {
    char unk0[0x20];
    int unk20;                      /* 0x20, see indices in Mesh */
    Surface *surface;               /* 0x24 */
    Gfx *list;                      /* 0x28 */
} DrawMesh;

typedef struct DrawNode {
    unsigned short type;            /* 0x00 */
    unsigned short flags;           /* 0x02, see NODE_VISIBLE in render_frame.c */
    int frame;                      /* 0x04, D_80190080 when the list was made */
    Gfx *list;                      /* 0x08 */
    int count;                      /* 0x0C */
    DrawMesh **parts;               /* 0x10 */
    Vertex *corners;                /* 0x14, eight around all parts */
} DrawNode;

/* The first command of a part loads its vertices. They end where the commands begin. */
#define PART_VERTICES(list) ((Vertex *)(list)->w1)
#define PART_VERTEX_COUNT(list) (((unsigned int)(list) - (list)->w1) / sizeof(Vertex))

extern int D_800E90C4;              /* the node of the ground */
extern short D_800E90C8[2];         /* place of the ground, x and y rounded to its grid */

/* Area visibility */
void func_800BC55C(Area *area);

/* Drawing nodes */
void func_800BC6D0(DrawNode *node);
void func_800BD6D4(void);

/* Screen rectangles in render_frame.c */
void func_800BD740(short left, short top, short right, short bottom);
void func_800BD864(void);
void func_800BD998(void);
void func_800BD9B0(DrawNode *node, short last[2]);

/* Screen areas and ground */
void func_800BDBC4(DrawNode *node, int flags);
void func_800BDE98(const Area *area, const Vec3 position);

#endif
