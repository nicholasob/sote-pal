#ifndef SOTE_SOUND_DRIVER_H
#define SOTE_SOUND_DRIVER_H

#include "vector.h"

#define SFX_CHANNELS 8

/* guess: current and requested channel settings, in parallel arrays. */
typedef struct {
    int id;
    int sound;
    int continuous;    /* same sounds share a slot and fade when updates stop */
    int lastFrame;
    int priority;
    float pitch;
    int volume;
    short pan;
} SoundChannel;

extern SoundChannel D_801124A8[SFX_CHANNELS];
extern SoundChannel D_801125A8[SFX_CHANNELS];
extern int D_800D122C;
extern int D_800D1230;
extern float D_800D12B8; /* guess: default 3D sound min attenuation range */
extern float D_800D12BC; /* guess: default 3D sound max attenuation range */

#define activeChannels    D_801124A8
#define requestedChannels D_801125A8

void func_80006198(void);
void func_800065E8(void);
void func_80006618(void);
void func_80006898(void);
void func_80006C1C(void);
void func_80006C30(const unsigned char *name);
void func_80007008(void);
void func_800070A8(short soundId, short priority, float pitch, int volume, short pan, int continuous);
void func_800072C0(short soundId, short priority, float pitch, int volume, int continuous);
void func_80007334(short soundId, short priority, float pitch, int volume, int continuous);
void func_800073AC(short soundId, short priority, float pitch, int volume, const Vec3 pos, int continuous, float minRange, float maxRange);
void func_8000743C(short soundId, short priority, float pitch, int volume, const Vec3 pos, int continuous);

#endif
