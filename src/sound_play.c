#include "camera.h"
#include "distance.h"
#include "numbers.h"
#include "options.h"
#include "sound_driver.h"
#include "transform.h"

/* Requests for a sound, also for one that has a place in the level and is louder nearby. */

#define MIN_SOUND_GAIN 0.01

/* Initial near and far distances for 3D sound attenuation. levelInit sets the level defaults.
 * Other calls to soundSetRange change them for the whole scene. */
float gSoundMinRange = 10.0f;
float gSoundMaxRange = 100.0f;

/* Plays a centered sound effect scaled by the global effects volume. */
void soundPlay(short soundId, short priority, float pitch, int volume, int continuous)
{
    volume = (int)(volume * gEffectVolume);
    if (volume > 0) {
        soundRequest(soundId, priority, pitch, volume, SOUND_PAN_CENTER, continuous);
    }
}

/* Plays music or a cue in the middle. Its volume, scaled by the music setting, is at least 1. */
void soundPlayMusic(short soundId, short priority, float pitch, int volume, int continuous)
{
    volume = (int)(volume * gMusicVolume);
    if (volume <= 0) {
        volume = 1;
    }
    soundRequest(soundId, priority, pitch, volume, SOUND_PAN_CENTER, continuous);
}

/* Plays a sound at a place like soundPlayAt, but with its own near and far distance for the volume. */
void soundPlayWithRange(short soundId, short priority, float pitch, int volume, const Vec3 pos,
                        int continuous, float minRange, float maxRange)
{
    float savedMin;
    float savedMax;

    savedMin = gSoundMinRange;
    savedMax = gSoundMaxRange;
    gSoundMinRange = minRange;
    gSoundMaxRange = maxRange;
    soundPlayAt(soundId, priority, pitch, volume, pos, continuous);
    gSoundMinRange = savedMin;
    gSoundMaxRange = savedMax;
}

/* Plays a sound effect with distance attenuation and stereo pan computed from the camera matrix. */
void soundPlayAt(short soundId, short priority, float pitch, int volume, const Vec3 pos, int continuous)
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
    int channelPan;

    cameraGetMatrix(cam);
    planeThroughPoint(plane, cam[2], cam[3]);

    delta[0] = pos[0] - cam[3][0];
    delta[1] = pos[1] - cam[3][1];
    delta[2] = pos[2] - cam[3][2];
    distSq = delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2];

    /* The fade reaches zero at gSoundMaxRange. MIN_SOUND_GAIN cuts it off earlier, below 1%. */
    if (distSq >= gSoundMaxRange * gSoundMaxRange) {
        return;
    }

    if (distSq <= gSoundMinRange * gSoundMinRange) {
        atten = 1.0f;
    } else {
        dist = sqrtf(distSq);
        atten = 1.0 - (dist - gSoundMinRange) / (gSoundMaxRange - gSoundMinRange);
        if (atten < MIN_SOUND_GAIN) {
            return;
        }
        if (atten > 1.0) {
            atten = 1.0f;
        }
    }

    /* Stereo pan follows the sound direction projected onto the camera's horizontal plane. */
    if (gStereo == 0) {
        pan = 0.0f;
    } else {
        planeNearestPoint(plane, pos, foot);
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

    finalVolume = (int)((int)(volume * atten) * gEffectVolume);
    if (finalVolume > 0) {
        channelPan = (int)(pan * 45.0f + SOUND_PAN_CENTER);
        soundRequest(soundId, priority, pitch, finalVolume, channelPan, continuous);
    }
}
