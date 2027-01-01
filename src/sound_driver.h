#ifndef SOTE_SOUND_DRIVER_H
#define SOTE_SOUND_DRIVER_H

#include "random.h"
#include "vector.h"

/* Sounds that can play at the same time. The music takes one of them. */
#define SFX_CHANNELS 8

/* Nonnegative IDs index the sound player state array. */
#define SOUND_CHANNEL_FREE (-1)
#define SOUND_CHANNEL_PENDING (-2)

/* No sound or music track selected (SoundChannel.sound, gMusicTrack). */
#define SOUND_NONE (-1)

/* Center stereo pan (0 is hard left, 127 is hard right). */
#define SOUND_PAN_CENTER 64

/* Active and requested channel settings, held in parallel arrays. */
typedef struct {
    int id;            /* SOUND_CHANNEL_* or an allocated sound player slot */
    int sound;         /* sound index in instrument 0 of bank 0, or SOUND_NONE */
    int continuous;    /* matching continuous requests share a slot and fade when updates stop */
    int lastFrame;
    int priority;
    float pitch;
    int volume;
    short pan;
} SoundChannel;

extern SoundChannel gActiveSoundChannels[SFX_CHANNELS];
extern SoundChannel gRequestedSoundChannels[SFX_CHANNELS];
extern int gMusicTrack;
extern int gMusicTrackVolume;
extern float gSoundMinRange; /* default 3D sound min attenuation range */
extern float gSoundMaxRange; /* default 3D sound max attenuation range */

void audioRunFrame(void);
void soundMuteAll(void);
void soundInit(void);
void soundUpdate(void);
void audioAfterFrame(void);
void musicSelect(const unsigned char *name);
void musicUpdate(void);
void soundRequest(short soundId, short priority, float pitch, int volume, short pan, int continuous);
void soundPlay(short soundId, short priority, float pitch, int volume, int continuous);
void soundPlayMusic(short soundId, short priority, float pitch, int volume, int continuous);
void soundPlayWithRange(short soundId, short priority, float pitch, int volume, const Vec3 pos,
                        int continuous, float minRange, float maxRange);
void soundPlayAt(short soundId, short priority, float pitch, int volume, const Vec3 pos, int continuous);

/* Sample the requested pitch range, then divide by four. */
#define RANDOM_PITCH(low, high) ((RANDOM() * ((high) - (low)) + (low)) / 4.0)

extern float gMusicFadeVolume;  /* music volume multiplier during a fade */

#endif
