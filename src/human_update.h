#ifndef SOTE_HUMAN_UPDATE_H
#define SOTE_HUMAN_UPDATE_H

#include "actor_lists.h"
#include "human.h"

#define PLAYER(index) ((Human *)((char *)D_80114100 + (index) * sizeof(Human)))

/* human_update.c */
void func_80070A40(Human *human);
void func_80073888(int index, int mode);

/* Damage, weapon and push handlers */
void func_80073AD4(Human *human, int forward);
void func_80073C9C(Human *human, float damage, int unused, int color);
void func_80073FF8(int index, int isOn);
void func_80074128(int index);
void func_800741A0(int index);
void func_80075264(Human *human, Vec3 position, int isAutomatic);
Prop *func_800753EC(void);
Prop *func_8007547C(Prop *last);
void func_8007554C(Human *human, Vec3 position);
void func_80075600(Human *human, Vec3 position, Prop *start);
void func_800756A4(Human *human);
void func_800756F8(const Vec3 push);
void func_80075750(Human *unused, Vec3 direction);

#endif
