#ifndef SOTE_PARTICLE_SPAWN_H
#define SOTE_PARTICLE_SPAWN_H

#include "area.h"

/* guess: names. Only the stores show the last arguments of func_800654D4. */
void func_800649A8(const Vec3 position, const Vec3 direction, int kind, float scale, float time);
void func_80064A0C(const Vec3 position, const Vec3 direction, int kind, float scale);
void func_80064A60(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                   short green, short blue, short alpha, int isOptional);
void func_80064B50(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                   short green, short blue, short alpha, int isOptional);
void func_80064C40(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                   short green, short blue, short alpha);
void func_80064D38(const Vec3 position, const Vec3 direction, int kind, float scale, int options, Mat4 parent);
void func_80064E20(const Vec3 position, const Vec3 direction, int kind, float scale, int unused, short isFacing,
                   short flags, const Vec3 velocity, float unk7C, float unk80, float unk84, int options,
                   Area *area, void *owner);
void func_80064ED4(int type, const Vec3 position, const Vec3 direction, const Vec3 velocity, int options,
                   Area *area, void *owner);
void func_800654D4(const Mat4 matrix, const Vec3 offset, Area *area, float speed, float unk84, int options,
                   void *owner);

#endif
