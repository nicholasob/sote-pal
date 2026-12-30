#ifndef SOTE_AREA_H
#define SOTE_AREA_H

#include "collision.h"

/* guess: area names, fields and flags. See the table operations in lookup.c. */
#define AREA_KEY_COUNT 32
#define AREA_CHILD_COUNT 128

typedef struct Area {
    int id;                     /* guess: the current one is copied to D_80113100.unkCEC */
    Vec3 position;              /* 0x04 */
    unsigned int flags;         /* 0x10 */
    short lastGrid[2];          /* 0x14, last ground position used by func_800BD9B0 */
    unsigned char kinds[AREA_KEY_COUNT];   /* 0x18, ends with 0, see func_80019038 */
    void *items[AREA_KEY_COUNT];    /* 0x38 */
    struct Area *next;          /* 0xB8 */
    struct Area *children[AREA_CHILD_COUNT];   /* 0xBC, ends with 0, see func_800190C4 */
} Area;

/*
 * guess: the two area wrappers use complementary parts of one local
 * layout. The outer call supplies a writable copy of the point.
 * The inner call also asks for the platform flag and position.
 */
typedef struct AreaSearch {
    int onPlatform;
    Vec3 base;
    Vec3 point;
} AreaSearch;

/* Bits of Area.flags */
#define AREA_HAS_PLATFORM 0x1
#define AREA_HAS_DOOR 0x2
#define AREA_TURNS 0x4          /* ITEM_PLACE holds a matrix and not a point */
#define AREA_HAS_SWITCH 0x8
#define AREA_TELLS_ENTER 0x10
#define AREA_TELLS_STAND 0x20
#define AREA_TELLS_HIT 0x40
#define AREA_TELLS_EXIT 0x80
#define AREA_AT_POSITION 0x2000
#define AREA_HAS_MATRIX 0x4000
#define AREA_SQUASHES 0x40000
#define AREA_NEVER_SHOWN 0x80000
#define AREA_HIDES_MOVING 0x100000 /* guess: keeps the platform and the door hidden */
#define AREA_SHOWN 0x40000000

/* Kinds of item returned by func_80019038 */
#define ITEM_FLOOR 1
#define ITEM_WALLS 3
#define ITEM_CEILING 5
#define ITEM_NEIGHBORS 7
#define ITEM_WALLS_8 8
#define ITEM_NODE_9 9
#define ITEM_NODE_A 0xA
#define ITEM_DOOR 0xD
#define ITEM_DOOR_NODE 0xE
#define ITEM_PLATFORM 0xF
#define ITEM_SQUASH_TRIGGER 0x10
#define ITEM_PLACE 0x11
#define ITEM_SWITCH 0x12
#define ITEM_SWITCH_TRIGGER 0x13
#define ITEM_TRIGGER 0x14
#define ITEM_PROPS 0x17
#define ITEM_MATRIX_NODE 0x1A
#define ITEM_OFFSET_NODE 0x1B

extern Area *D_800D5AB0;        /* all areas */
extern int D_800D13B0;          /* guess: the area has to be set again */

Area *func_80018EE0(Area *record, Area *next);
void func_80018EFC(Area *record, Area *item);
void func_80018F4C(Area *record, int key, void *value);
void *func_80018FA8(Area *record, int key, void *value);
void *func_80019038(const Area *record, int key);
Area *func_80019094(int id, Area *record);
int func_800190C4(const Area *record);
Area *func_80019108(const Area *record, int index);

Area *func_8000B940(const Vec3 position);
int func_8000BAD8(const Node *node, Ray *ray, float *length);
void func_8000BB54(Ray *ray, Area *area);
float func_8000BDD4(Area *area, const Vec3 point, Vec3 base, int *onPlatform);
float func_8000C074(Vec3 point, const Mat4 m);
Area *func_8000C234(const Vec3 point);
Area *func_8000C2CC(Area *area, Vec3 point, int kind);
Area *func_8000C454(float *height, const Vec3 point);
Area *func_8000C570(Area *area, Vec3 point, Vec3 base, int *onPlatform, int tell);
Area *func_8000C7F8(Area *area, Vec3 point);

void func_8000C820(Area *area, const Vec3 position);
void func_8000CC84(void);
void func_8000CD84(Vec3 position);
int func_8000CDF4(Area *area, Vec3 point, float radius, float testRadius, void *toucher);
int func_8000D200(Area *area, Vec3 point, float radius, float testRadius, int options, void *toucher);
int func_8000D458(Area *area, Vec3 point, float radius, float testRadius, int options, void *toucher);
int func_8000D778(Area *area, Vec3 point, float height, float unused, int unusedOptions);

#endif
