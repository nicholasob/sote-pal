#include "sound_driver.h"
#include "actor.h"
#include "camera.h"
#include "distance.h"

/* guess: channel request names and the position-based volume calculation. */

/* guess: initial near and far distances for sound attenuation. */
float D_800D12B8 = 10.0f;
float D_800D12BC = 100.0f;

extern int D_800D5B3C;
extern float D_800D5B40;
extern float D_800D5B44;

extern float sqrtf(float x);

void func_800072C0(short soundId, short priority, float pitch, int volume, int continuous)
{
    volume = (int)(volume * D_800D5B40);
    if (volume > 0) {
        func_800070A8(soundId, priority, pitch, volume, 64, continuous);
    }
}

void func_80007334(short soundId, short priority, float pitch, int volume, int continuous)
{
    volume = (int)(volume * D_800D5B44);
    if (volume <= 0) {
        volume = 1;
    }
    func_800070A8(soundId, priority, pitch, volume, 64, continuous);
}

void func_800073AC(short soundId, short priority, float pitch, int volume, const Vec3 pos, int continuous, float minRange, float maxRange)
{
    float savedMin;
    float savedMax;

    savedMin = D_800D12B8;
    savedMax = D_800D12BC;
    D_800D12B8 = minRange;
    D_800D12BC = maxRange;
    func_8000743C(soundId, priority, pitch, volume, pos, continuous);
    D_800D12B8 = savedMin;
    D_800D12BC = savedMax;
}

void func_8000743C(short soundId, short priority, float pitch, int volume, const Vec3 pos, int continuous)
{
    Mat4 cam;
    Vec4 plane;
    Vec3 delta;
    Vec3 foot;
    Vec3 cross;
    float distSq;
    float dist;
    float atten;
    float pan;
    int finalVolume;
    int panVal;

    func_8000A204(cam);
    func_80011290(plane, cam[2], cam[3]);

    delta[0] = pos[0] - cam[3][0];
    delta[1] = pos[1] - cam[3][1];
    delta[2] = pos[2] - cam[3][2];
    distSq = delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2];

    if (distSq >= D_800D12BC * D_800D12BC) {
        return;
    }

    if (distSq <= D_800D12B8 * D_800D12B8) {
        atten = 1.0f;
    } else {
        dist = sqrtf(distSq);
        atten = 1.0 - (dist - D_800D12B8) / (D_800D12BC - D_800D12B8);
        if (atten < 0.01) {
            return;
        }
        if (atten > 1.0) {
            atten = 1.0f;
        }
    }

    if (D_800D5B3C == 0) {
        pan = 0.0f;
    } else {
        func_800B9A6C(plane, pos, foot);
        foot[0] -= cam[3][0];
        foot[1] -= cam[3][1];
        foot[2] -= cam[3][2];
        if (foot[0] < 0.01f && -foot[0] < 0.01f && foot[1] < 0.01 && -foot[1] < 0.01) {
            pan = 0.0f;
        } else {
            vec3Normalize(foot);
            vec3Cross(cross, foot, cam[1]);
            pan = vec3Length(cross);
            if (cross[0] * cam[2][0] + cross[1] * cam[2][1] + cross[2] * cam[2][2] < 0.0f) {
                pan = -pan;
            }
        }
    }

    finalVolume = (int)((int)(volume * atten) * D_800D5B40);
    if (finalVolume > 0) {
        panVal = (int)(pan * 45.0f + 64.0f);
        func_800070A8(soundId, priority, pitch, finalVolume, panVal, continuous);
    }
}
