#ifndef SOTE_SPEEDER_H
#define SOTE_SPEEDER_H

#include "hud_state.h"
#include "vehicle_system.h"
#include "robot.h"

/* Speeder.state */
#define SPEEDER_FLY 0           /* the player steers */
#define SPEEDER_UNK2 2          /* guess: flies to its goal by itself */
#define SPEEDER_UNK3 3
#define SPEEDER_BREAK 4         /* bursts */
#define SPEEDER_FALL 5
#define SPEEDER_GONE 6
#define SPEEDER_OFF 7
#define SPEEDER_UNK8 8

#define IS_SOLID(robot) ((robot) != 0 && (robot)->radius > 0.0f)

extern int D_800E2CB8;          /* 1 or -1, side to turn to */
extern Vec3 D_8018FA60;         /* direction to the goal */
extern float D_8018FA6C;        /* distance to the goal */
extern float D_8018FA70;        /* side of the goal, positive on the right */
extern float D_8018FA74;        /* cosine of the angle to the goal */

void func_8008D184(Speeder *speeder);
void func_8008D37C(Speeder *speeder);
int func_8008D3E8(Speeder *speeder);
int func_8008D6FC(Speeder *speeder);
void func_8008DA20(Speeder *speeder);
void func_800901E0(Speeder *speeder);
void func_8009240C(Speeder *speeder);
void func_8009271C(Speeder *speeder, void *message, void *sameMessage);

#endif
