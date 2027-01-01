#include "actor.h"
#include "frame_time.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "sound_task.h"

/*
 * Select music by cue or level name. soundUpdate processes the requests that fit in the eight channels.
 *
 * guess: the end of this file. musicUpdate begins off a multiple of 16 and belongs to the object of musicSelect.
 * soundPlay is the only later start where another object could begin.
 */

int gMusicTrack = SOUND_NONE;   /* selected track, or SOUND_NONE to stop refreshing music */
int gMusicTrackVolume = 32000;  /* before fade, pause and music volume adjustments */
float gMusicFadeVolume = 1.0f;

/* Selects the background music track and base volume from the first four bytes of a level or cue name. */
void musicSelect(const unsigned char *name)
{
    if (name == 0 || *name == 0) {
        return;
    }

    /* levelLoad passes the directory name for the level number in level.h. See sound_ids.h for the cues.
     * Other callers of musicSelect can change the track while the level runs. */
    switch (*(const int *)name) {
        case 'Main':            /* "Main Menu" */
            gMusicTrack = MUSIC_MENU;
            gMusicTrackVolume = 31000;
            break;
        case 'Them':            /* opening theme cue */
            gMusicTrack = MUSIC_THEME;
            gMusicTrackVolume = 31000;
            break;
        case 'Cut ':            /* "Cut 00" .. "Cut 13", but for "End Game (Cut 02)" */
            gMusicTrack = SOUND_NONE;
            gMusicTrackVolume = 22000;
            break;
        case '1. B':            /* "1. Battle on Hoth" */
            gMusicTrack = MUSIC_HOTH;
            gMusicTrackVolume = 28000;
            break;
        case '2a. ':            /* "2a. Hoth Base" */
            gMusicTrack = MUSIC_BASE;
            gMusicTrackVolume = 25000;
            break;
        case '2b. ':            /* "2b. Hoth Base" */
            gMusicTrack = MUSIC_BASE;
            gMusicTrackVolume = 25000;
            break;
        case '3. A':            /* "3. Asteroid Chase" */
            gMusicTrack = MUSIC_SPACE;
            gMusicTrackVolume = 32000;
            break;
        case '4a. ':            /* "4a. Train" */
            gMusicTrack = MUSIC_TRAIN;
            gMusicTrackVolume = 28000;
            break;
        case '4b. ':            /* "4b. Junk Heap" */
            gMusicTrack = MUSIC_BOSS;
            gMusicTrackVolume = 20000;
            break;
        case '6a. ':            /* "6a. Gall Cliff Base" */
            gMusicTrack = MUSIC_GALL;
            gMusicTrackVolume = 25000;
            break;
        case '6b. ':            /* "6b. Gall Cliff Base" */
            gMusicTrack = MUSIC_GALL;
            gMusicTrackVolume = 25000;
            break;
        case '7. S':            /* "7. Speeder Bike Chase" */
            gMusicTrack = MUSIC_BIKE_RACE;
            gMusicTrackVolume = 28000;
            break;
        case '9a. ':            /* "9a. Space Freighter" */
            gMusicTrack = MUSIC_BASE;
            gMusicTrackVolume = 25000;
            break;
        case '9b. ':            /* "9b. Space Freighter" */
            gMusicTrack = MUSIC_BASE;
            gMusicTrackVolume = 25000;
            break;
        case '9c. ':            /* "9c. Space Freighter" */
            gMusicTrack = MUSIC_BASE;
            gMusicTrackVolume = 25000;
            break;
        case '10. ':            /* "10. Sewer" */
            gMusicTrack = MUSIC_SEWERS;
            gMusicTrackVolume = 21000;
            break;
        case '11a.':            /* "11a. Xizor Palace" */
            gMusicTrack = MUSIC_PALACE;
            gMusicTrackVolume = 25000;
            break;
        case '11b.':            /* "11b. Xizor Palace" */
            gMusicTrack = MUSIC_PALACE;
            gMusicTrackVolume = 25000;
            break;
        case '12. ':            /* "12. Station Chase" */
            gMusicTrack = MUSIC_SPACE;
            gMusicTrackVolume = 25000;
            break;
        case '13. ':            /* "13. Skyhook Battle" */
            gMusicTrack = MUSIC_SKYHOOK;
            gMusicTrackVolume = 31000;
            break;
        case 'Boss':            /* boss fight cue */
            gMusicTrack = MUSIC_BOSS;
            gMusicTrackVolume = 25000;
            break;
        case 'None':
        default:
            gMusicTrack = SOUND_NONE;
            gMusicTrackVolume = 0;
            break;
    }
}

/* Refreshes the selected music track each frame, applying fade and pause attenuation.
 * Its samples are read while it plays, see audioFetchSamples in sound_task.c. */
void musicUpdate(void)
{
    int mode;
    int volume;

    if (gMusicDisabled == 0 && gMusicTrack >= 0) {
        volume = gMusicTrackVolume;
        volume = (int)(volume * gMusicFadeVolume);
        mode = gameIsPaused();
        if (mode == PAUSE_ON) {
            volume /= 2;
        }
        soundPlayMusic(gMusicTrack, 7, 0.25f, volume, 1);
    }
}

/* Queues a sound into a channel slot, refreshing an existing continuous sound or evicting lower priority. */
void soundRequest(short soundId, short priority, float pitch, int volume, short pan, int continuous)
{
    int i;
    int slot;
    int lowestPriority;

    pitch *= 2;
    /* For repeated continuous requests in one game frame, keep the loudest and favor the latest tie. */
    if (continuous != 0) {
        for (i = 0; i < SFX_CHANNELS; i++) {
            if (gRequestedSoundChannels[i].continuous != 0 && gRequestedSoundChannels[i].sound == soundId) {
                if (volume >= gRequestedSoundChannels[i].volume
                    || gFrameNumber != gRequestedSoundChannels[i].lastFrame) {
                    gRequestedSoundChannels[i].pitch = pitch;
                    gRequestedSoundChannels[i].volume = volume;
                    gRequestedSoundChannels[i].priority = priority;
                    gRequestedSoundChannels[i].pan = pan;
                    gRequestedSoundChannels[i].lastFrame = gFrameNumber;
                }
                return;
            }
        }
    }

    slot = -1;
    for (i = 0; i < SFX_CHANNELS; i++) {
        if (gRequestedSoundChannels[i].id == SOUND_CHANNEL_FREE && slot == -1) {
            slot = i;
        }
    }

    if (slot == -1) {
        lowestPriority = priority;
        for (i = 0; i < SFX_CHANNELS; i++) {
            if (gRequestedSoundChannels[i].priority < lowestPriority) {
                lowestPriority = gRequestedSoundChannels[i].priority;
                slot = i;
            }
        }
    }

    if (slot != -1) {
        gRequestedSoundChannels[slot].sound = soundId;
        gRequestedSoundChannels[slot].id = SOUND_CHANNEL_PENDING;
        gRequestedSoundChannels[slot].continuous = continuous;
        gRequestedSoundChannels[slot].lastFrame = gFrameNumber;
        gRequestedSoundChannels[slot].priority = priority;
        gRequestedSoundChannels[slot].pitch = pitch;
        gRequestedSoundChannels[slot].volume = volume;
        gRequestedSoundChannels[slot].pan = pan;
    }
}
