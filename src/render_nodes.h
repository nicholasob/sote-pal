#ifndef SOTE_RENDER_NODES_H
#define SOTE_RENDER_NODES_H

#include "area.h"
#include "gfx.h"

/* The records are those that renderDrawNode draws, see Node in object.h for the common part. */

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

/* Values of Texture.kind, indexing rows of gMaterialLists. */
#define MATERIAL_SHADED 0
#define MATERIAL_TEXTURED 1
#define MATERIAL_TRANSLUCENT 2
#define MATERIAL_MIPMAP 3
#define MATERIAL_MIPMAP_ALPHA 4
#define MATERIAL_MIPMAP_EDGE 5
#define MATERIAL_INDEXED 6
#define MATERIAL_INDEXED_DECAL 7
#define MATERIAL_INDEXED_EDGE 8
#define MATERIAL_INDEXED_LAYER 9
#define MATERIAL_INDEXED_ALT 10
#define MATERIAL_BLUE_EDGE 11
#define MATERIAL_MASKED 12
#define MATERIAL_UNSHADED 13
#define MATERIAL_COUNT 14

/* Prefix of the 16-byte LevelTexture record. Drawing only needs the fields through load. */
typedef struct Texture {
    short width;                    /* 0x00, in the units of the tile size */
    short height;                   /* 0x02 */
    short kind;                     /* 0x04, MATERIAL_* row in gMaterialLists */
    short unk6;                     /* 0x06, 0 in loaded levels */
    Gfx *load;                      /* 0x08 */
} Texture;

/* Bits of Surface.flags */
#define SURFACE_SCROLLS 0x1         /* s and t are the place in the texture */
#define SURFACE_LIT 0x2
#define SURFACE_FOG 0x4
#define SURFACE_SMOOTH 0x8
#define SURFACE_TWO_SIDED 0x10
#define SURFACE_TEXTURE_GEN 0x20
#define SURFACE_TEXTURE_GEN_LINEAR 0x40
#define SURFACE_COLOR 0x80          /* s and t hold a color */
#define SURFACE_COLOR_TIMES_TEXTURE 0x100

typedef struct Surface {
    int flags;                      /* 0x00, SURFACE_* */
    short s;                        /* 0x04, or red and green */
    short t;                        /* 0x06, or blue and alpha */
    Texture *texture;               /* 0x08 */
} Surface;

typedef struct DrawNode {
    unsigned short type;            /* 0x00, NODE_* */
    unsigned short flags;           /* 0x02, NODE_* flags in object.h and render_frame.c */
    int frame;                      /* 0x04, gFrameNumber when the list was made */
    Gfx *list;                      /* 0x08 */
    int count;                      /* 0x0C */
    Mesh **parts;                   /* 0x10 */
    Vertex *corners;                /* 0x14, eight around all parts */
} DrawNode;

/* The first command of a part loads its vertices. They end where the commands begin. */
#define PART_VERTICES(list) ((Vertex *)(list)->w1)
#define PART_VERTEX_COUNT(list) (((unsigned int)(list) - (list)->w1) / sizeof(Vertex))

extern int gGroundNode;                 /* the node of the ground */
extern short gGroundGridPosition[2];    /* place of the ground, x and y, multiples of 100 */

void surfaceSetTexture(Surface *surface, int index, void *texture);

void areaSetDrawLayers(Area *area);

void renderDrawNode(DrawNode *node);
void renderDrawTree(void);

void renderDrawScreenAreas(void);
void groundResetGrid(void);
void groundShiftNode(DrawNode *node, short last[2]);

#define SHAKE_VERTICES 1            /* also change positions during the color flicker */
void nodeDisturbVertices(DrawNode *node, int flags);
void groundMoveTo(const Area *area, const Vec3 position);

#endif
