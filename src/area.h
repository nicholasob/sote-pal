#ifndef SOTE_AREA_H
#define SOTE_AREA_H

#include "collision.h"

/* guess: fields and flags, from the table operations in area.c. */
#define AREA_KEY_COUNT 32
#define AREA_CHILD_COUNT 128

typedef struct Area {
    int id;                     /* the one of the area with the camera is copied to gLevelState.areaId */
    Vec3 position;              /* 0x04 */
    unsigned int flags;         /* 0x10 */
    short lastGrid[2];          /* 0x14, last ground position used by groundShiftNode */
    unsigned char kinds[AREA_KEY_COUNT];   /* 0x18, ITEM_*, ends with 0, see areaGetItem */
    void *items[AREA_KEY_COUNT];    /* 0x38, one for each of kinds */
    struct Area *next;          /* 0xB8 */
    struct Area *children[AREA_CHILD_COUNT];   /* 0xBC, ends with 0: where one gets from here */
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

/* Bits of Area.flags. The levels also set 0x100 and 0x800000, which nothing reads. */
#define AREA_HAS_PLATFORM 0x1
#define AREA_HAS_DOOR 0x2
#define AREA_TURNS 0x4          /* ITEM_PLACE holds a matrix and not a point */
#define AREA_HAS_SWITCH 0x8
#define AREA_TELLS_ENTER 0x10   /* these four and AREA_TELLS_SHOT: ITEM_TRIGGER gets MESSAGE_ENTER */
#define AREA_TELLS_STAND 0x20   /* MESSAGE_STAND. No level sets it */
#define AREA_TELLS_NEAR 0x40    /* MESSAGE_NEAR and MESSAGE_NUDGE */
#define AREA_TELLS_EXIT 0x80    /* MESSAGE_LEAVE. No level sets it */
#define AREA_CARRIES 0x200      /* the mover of ITEM_CARRIER takes along who stands here */
#define AREA_EXIT 0x400         /* leads to another area or part of the level, see ITEM_EXIT */
#define AREA_EXIT_ALWAYS 0x800  /* whoever walks in goes through. The others need MESSAGE_USE_EXIT */
#define AREA_EXIT_LEVEL 0x1000  /* the exit ends this part of the level */
#define AREA_AT_POSITION 0x2000 /* with AREA_HAS_MATRIX: the matrix is that of ITEM_OFFSET_NODE, at Area.position */
#define AREA_HAS_MATRIX 0x4000  /* a matrix turns and moves its shapes: ITEM_MATRIX_NODE, or see AREA_AT_POSITION */
#define AREA_TELLS_SHOT 0x8000  /* MESSAGE_SWITCH_SHOT, for shots of the player on foot */
#define AREA_HURTS 0x10000      /* the player, a little in every second. With AREA_BURNS it kills at once */
#define AREA_BURNS 0x20000      /* the same, but more */
#define AREA_SQUASHES 0x40000   /* its door hurts who stands in it */
#define AREA_KEPT_HIDDEN 0x80000 /* until MESSAGE_SHOW_AREA */
#define AREA_HIDES_MOVING 0x100000 /* keeps the platform and the door hidden */
#define AREA_BARS_TROOPS 0x200000 /* troopers do not walk there, but they can fall into it */
#define AREA_FIXED_CAMERA 0x400000 /* the free camera stands at ITEM_CAMERA, or else in the middle below the ceiling */
#define AREA_KEEPS_HEIGHT 0x1000000 /* the player does not get from here to a floor much higher or lower */
#define AREA_SHOWN 0x40000000   /* a neighbor of the area with the camera, or that one itself */

/*
 * What an area holds, the key of areaGetItem. The levels also give it 0xC, 0x18, 0x1C and 0x22, which nothing reads.
 * A height is stored in the place of the pointer itself.
 */
#define ITEM_FLOOR 1            /* shape of the floor */
#define ITEM_LOW_FLOOR 2        /* its lowest height */
#define ITEM_WALLS 3            /* shape of the walls */
#define ITEM_CEILING 5          /* its height */
#define ITEM_NEIGHBORS 7        /* list of the areas that are shown from here, itself too, ends with 0 */
#define ITEM_MORE_WALLS 8       /* more walls, which shots hit too */
#define ITEM_SCENERY 9          /* what is to be seen of the area */
#define ITEM_MORE_SCENERY 0xA   /* shown with it. Only on the train, there it is ITEM_OFFSET_NODE */
#define ITEM_LIGHT 0xB          /* Light of the area (human.h), whose flags are LIGHT_* */
#define ITEM_DOOR 0xD           /* shape of the door */
#define ITEM_DOOR_NODE 0xE      /* what is to be seen of it */
#define ITEM_PLATFORM 0xF       /* its first child is the shape to stand on */
#define ITEM_SQUASH_TRIGGER 0x10 /* actor that hears of somebody at its crushing door, without an ITEM_TRIGGER */
#define ITEM_PLACE 0x11         /* where the door or platform is now: position or matrix of its mover, see AREA_TURNS */
#define ITEM_SWITCH 0x12        /* shape of the switch */
#define ITEM_SWITCH_TRIGGER 0x13 /* actor that hears of the switch */
#define ITEM_TRIGGER 0x14       /* actor that hears who comes, stands or touches the door, see AREA_TELLS_* */
#define ITEM_TEXTURES 0x15      /* the pictures of a switch: off, on, or those of MOVER_SHOWS_TEXTURES. Ends with 0 */
#define ITEM_SURFACE 0x16       /* where they are shown */
#define ITEM_PROPS 0x17         /* the first Prop */
#define ITEM_CARRIER 0x19       /* the mover that takes along who stands here, see AREA_CARRIES */
#define ITEM_MATRIX_NODE 0x1A
#define ITEM_OFFSET_NODE 0x1B
#define ITEM_EXIT 0x1D          /* where an exit leads: the step x, y, z in three keys, the fourth is the new area */
#define ITEM_CAMERA 0x21        /* the place of the camera, see AREA_FIXED_CAMERA */

extern Area *gAreas;            /* all areas, one after the other */
extern int gRefreshAreas;       /* areaSetCurrent hides all areas first, even if the area is the same */

Area *areaSetNext(Area *area, Area *next);
void areaAddChild(Area *area, Area *child);
void areaAddItem(Area *area, int key, void *value);
void *areaSetItem(Area *area, int key, void *value);
void *areaGetItem(const Area *area, int key);
Area *areaFindById(int id, Area *area);
int areaCountChildren(const Area *area);
Area *areaGetChild(const Area *area, int index);

Area *areaFindWithFloor(const Vec3 position);
int nodeShortenRay(const Node *node, Ray *ray, float *length);
void areaUseDoorOrSwitch(Ray *ray, Area *area);
float areaFloorHeight(Area *area, const Vec3 point, Vec3 base, int *onPlatform);
float areaPointToLocal(Vec3 point, const Mat4 m);
Area *areaNearest(const Vec3 point);
Area *areaPutOnMatrixFloor(Area *area, Vec3 point, int kind);
Area *areaFindWithClosestFloor(float *height, const Vec3 point);
Area *areaPutOnFloor(Area *area, Vec3 point, Vec3 base, int *onPlatform, int tell);
Area *areaPutOnFloorQuietly(Area *area, Vec3 point);

void areaSetCurrent(Area *area, const Vec3 position);
void areaUpdateOffsets(void);
void areaSetCurrentAt(Vec3 position);
int areaTouchDoorAndSwitch(Area *area, Vec3 point, float radius, float testRadius, void *toucher);
int areaPushOutNearby(Area *area, Vec3 point, float radius, float testRadius, int options, void *toucher);
/* Options of areaPushOut */
#define PUSH_WITH_CHILDREN 1    /* also tests child areas (and doors/switches of their children) */
#define PUSH_WITH_GRANDCHILDREN 2 /* only checked inside PUSH_WITH_CHILDREN, which already satisfies it */
#define PUSH_KEEP_HEIGHT 4      /* passes moveUp = 0 to nodePushSphere */
int areaPushOut(Area *area, Vec3 point, float radius, float testRadius, int options, void *toucher);
int areaClampCeiling(Area *area, Vec3 point, float height, float unused, int unusedOptions);

extern int gForgetArea;         /* areaSetCurrentAt looks for the area everywhere, as after a jump to another place */
extern struct Area *gCurrentArea;

#endif
