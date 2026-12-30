#ifndef SOTE_NAVIGATION_H
#define SOTE_NAVIGATION_H

#include "boss.h"
#include "trace.h"

/*
 * How the bosses turn, aim, fly and find their way.
 * guess: all names here. The actor kind is 'Boss', its routines call most of these functions.
 */

/* A waypoint in the level data. Links count from 1, and a negative one has a mark. */
typedef struct WaypointPlace {
    Vec3 position;
    short links[LINK_COUNT];    /* 0x0C */
} WaypointPlace;

#define TARGET_AREA(target) (((Boss *)(target))->area)  /* guess: the player has it at the same place */

/* aim.c */
void func_800052B4(TaskList *list);
void func_8000537C(TaskList *list);
void func_8000547C(Boss *boss, TaskList *list, float elapsed);

#define ACTION_DONE 5           /* guess: what an action routine returns when it had something to do */

/* navigation.c */
void func_8003DB00(Boss *boss, Mat4 m);
void func_8003DDF4(void);
void func_8003DDFC(Mat4 m, const Vec3 offset, Area *area, float time, float speed, float length,
                   float strength, unsigned int flags, Actor *owner);
void func_8003DF54(float speed, float from, float to, float top);
void func_8003DFF4(Boss *boss);
int func_8003E168(Boss *boss, int friend);
void func_8003E850(Vec3 point, float *drop, float height);
int func_8003E990(Boss *boss, const Task *task);
int func_8003EB44(Boss *boss, const Task *task);
int func_8003EB54(Boss *boss, const Task *task);
int func_8003EBB4(Boss *boss, const Task *task);
int func_8003EBE0(Boss *boss, const Task *task);
int func_8003ECBC(Boss *boss, const Task *task);
void func_8003ECCC(Boss *boss);
void func_8003EDD0(Boss *boss, int *step, int *part, float *speed, int arm, float angle);
void func_8003FB4C(Boss *boss);
int func_8003FEDC(const Waypoint *points, const Vec3 to, Area *area, const Nearest *nearest);
int func_80040018(Boss *boss, const Waypoint *points, int count, int *flag);
void func_8004011C(Waypoint *points, const WaypointPlace *places, int count);
int func_800402CC(Boss *boss, int *flag);
void func_8004037C(void);

#endif
