#include "boot.h"
#include "frame_time.h"
#include "sound_driver.h"
#include "sound_task.h"

/* The sounds that play: eight channels that take up the requests, and the samples that come from the cartridge. */

extern unsigned char gBootMicrocode[];
extern unsigned char gAudioMicrocode[];
extern unsigned char gAudioMicrocodeData[];

/* The driver sets the boot size at startup and the command list each frame. */
SpTask gAudioTask = {
    2, TASK_DP_WAIT,            /* type 2 = audio task */
    gBootMicrocode, 0,
    gAudioMicrocode, 0x1000,
    gAudioMicrocodeData, 0x800,
    0, 0,
    0, 0,
    0, 0,
    gAudioYieldBuffer, sizeof(gAudioYieldBuffer)
};

/* guess: 8 unreferenced bytes from the 16-byte BSS origin at 0x800F00D0 after
 * sound_task.c (0x800F0060..0x800F00CC, padded to 0x800F00D0) to AudioManager
 * at 0x800F00D8. One 8-byte scalar/struct, two 4-byte scalars/pointers, or a
 * 1..4-byte object followed by IDO 8-byte alignment before AudioManager fit. */
unsigned char D_800F00D0[8];
AudioManager gAudioManager;
DmaState gAudioSampleLists;     /* heads of the active and free audio sample buffer lists */
DmaBuffer gAudioSampleBuffers[DMA_BUFFERS]; /* pool of cached cartridge sample buffers */
unsigned int gAudioFrame;                   /* counter of completed audio frames, used to retire old sample buffers */
int gAudioMinSamples;                       /* minimum number of samples synthesized in one audio frame */
int gAudioFrameSamples;                     /* nominal number of samples synthesized per audio frame */
int gAudioMaxSamples;                       /* maximum sample capacity of each audio output buffer */
/* guess: one I/O message per DMA queue slot. */
OSIoMesg gAudioTransferRequests[DMA_REQUESTS];
OSMesgQueue gAudioTransferQueue;            /* message queue for completed audio sample cartridge transfers */
OSMesg gAudioTransferMessages[DMA_REQUESTS];    /* backing message slots for the audio transfer queue */
unsigned char gAudioHeapMemory[HEAP_SIZE + 64]; /* backing storage for the audio heap, with 64 bytes for alignment */
unsigned char *gAudioHeapBase;                  /* 64-byte aligned start of the audio heap */
ALHeap gAudioHeap;

/* guess: the heap descriptor ends at 0x801122A8. Two more sets of eight
 * channels would occupy this space, but there is no evidence for a type. */
unsigned char D_801122A8[0x200];

/* soundUpdate compares each active channel with the corresponding request. */
SoundChannel gActiveSoundChannels[SFX_CHANNELS];
SoundChannel gRequestedSoundChannels[SFX_CHANNELS];

/*
 * This label remains in the PAL constant pool without a direct code reference.
 * guess: it is the first constant of this file, because the next one is off a multiple of 16.
 */
static const char D_800E9FA0[] = "audio";

/* Synthesizer callback that binds the transfer cache state and returns the sample fetcher. */
ALDMAproc audioBindFetcher(void **state)
{
    *state = &gAudioSampleLists;
    return audioFetchSamples;
}

/* Takes the messages of finished transfers and gives back the sample buffers that the last frame did not use. */
void audioFinishTransfers(int count)
{
    int i;
    OSMesg message;
    DmaBuffer *buffer;
    DmaBuffer *next;

    /* Even an empty queue consumes one of the nonblocking polls. */
    for (i = 0; i < count; i++) {
        if (messageReceive(&gAudioTransferQueue, &message, QUEUE_NO_WAIT) == -1) {
            continue;
        }
    }

    /* Keep buffers used in this frame or the preceding one. */
    buffer = gAudioSampleLists.used;
    while (buffer) {
        next = (DmaBuffer *)buffer->link.next;
        if (buffer->lastUsed + 1 < gAudioFrame) {
            if (buffer == gAudioSampleLists.used) {
                gAudioSampleLists.used = (DmaBuffer *)buffer->link.next;
            }
            audioLinkRemove(&buffer->link);
            if (gAudioSampleLists.free) {
                audioLinkInsert(&buffer->link, &gAudioSampleLists.free->link);
            } else {
                gAudioSampleLists.free = buffer;
                buffer->link.next = 0;
                buffer->link.prev = 0;
            }
        }
        buffer = next;
    }
}

/* Zeroes the requested volume of all sound channels. */
void soundMuteAll(void)
{
    int i;

    for (i = 0; i < SFX_CHANNELS; i++) {
        gRequestedSoundChannels[i].volume = 0;
    }
}

/* Loads the sound bank, initializes the sound player and resets all channels. */
void soundInit(void)
{
    int i;
    BootHeader *segments = &gBootHeader;
    int size;

    size = segments->bankEnd - segments->bankStart;
    gSoundBankFile = audioAllocate("sfxBankPtr", &gAudioHeap, 1, size);
    audioReadCartridge(segments->bankStart, gSoundBankFile, size);

    gSoundPlayerSettings.maxSounds = 16;
    gSoundPlayerSettings.maxEvents = 32;
    gSoundPlayerSettings.heap = &gAudioHeap;
    soundPlayerInit(gSoundPlayer, &gSoundPlayerSettings);
    soundBankFilePatch(gSoundBankFile, segments->table);
    gSoundBank = gSoundBankFile->bankArray[0];

    /* The initial settings leave both volume fields alone. */
    for (i = 0; i < SFX_CHANNELS; i++) {
        gActiveSoundChannels[i].id = SOUND_CHANNEL_FREE;
        gActiveSoundChannels[i].sound = SOUND_NONE;
        gActiveSoundChannels[i].continuous = 0;
        gActiveSoundChannels[i].lastFrame = -1;
        gActiveSoundChannels[i].priority = 0;
        gActiveSoundChannels[i].pitch = 1.0f;
        gActiveSoundChannels[i].pan = SOUND_PAN_CENTER;

        gRequestedSoundChannels[i].id = SOUND_CHANNEL_FREE;
        gRequestedSoundChannels[i].sound = SOUND_NONE;
        gRequestedSoundChannels[i].continuous = 0;
        gRequestedSoundChannels[i].lastFrame = -1;
        gRequestedSoundChannels[i].priority = 0;
        gRequestedSoundChannels[i].pitch = 1.0f;
        gRequestedSoundChannels[i].pan = SOUND_PAN_CENTER;
    }
}

/* Allocates a sound player id for the given bank sound index, or returns SOUND_CHANNEL_FREE. */
int soundAllocate(int sound)
{
    ALInstrument *inst = gSoundBank->instArray[0];
    int id = SOUND_CHANNEL_FREE;

    if (sound >= 0 && sound < inst->soundCount) {
        ALSound *entry = inst->soundArray[sound];

        id = soundPlayerAllocate(gSoundPlayer, entry);
    }
    return id;
}

/* Returns 1 if the voice decoder input pointer has passed the end of its sample table. */
int soundIsPastEnd(ALSndPlayer *player, int id)
{
    ALSoundState *states = player->sndState;
    PVoice *pvoice = states[id].voice.pvoice;

    if (pvoice && (unsigned int)pvoice->decoder.table->base + pvoice->decoder.table->len
                  < (unsigned int)pvoice->decoder.memin) {
        return 1;
    }
    return 0;
}

const double gSoundMinPitch[] = { 0.05 };       /* minimum pitch */
const double gSoundFadeRate[] = { 64000.0 };    /* volume units per second */

/* Updates all sound channels each audio frame, fading, starting, stopping and adjusting voices. */
void soundUpdate(void)
{
    int i;
    float pitch;
    double minPitch;

    for (i = 0, minPitch = gSoundMinPitch[0]; i < SFX_CHANNELS; i++) {
        if (gRequestedSoundChannels[i].continuous && gFrameNumber != gRequestedSoundChannels[i].lastFrame &&
            gFrameNumber != gRequestedSoundChannels[i].lastFrame + 1) {
            double fadeStep = gSoundFadeRate[0] * gFrameSeconds;

            gRequestedSoundChannels[i].volume -= fadeStep;
            if (gRequestedSoundChannels[i].volume <= 0.0) {
                gRequestedSoundChannels[i].volume = 0;
                gRequestedSoundChannels[i].id = SOUND_CHANNEL_FREE;
                gRequestedSoundChannels[i].continuous = 0;
                gRequestedSoundChannels[i].lastFrame = -1;
            }
        }

        /* Drop stopped or releasing channels. The player frees the slot only if playback has stopped. */
        if (gActiveSoundChannels[i].id != SOUND_CHANNEL_FREE) {
            soundPlayerSelect(gSoundPlayer, gActiveSoundChannels[i].id);
            if (soundPlayerGetState(gSoundPlayer) == PLAYBACK_RELEASING
                || soundPlayerGetState(gSoundPlayer) == PLAYBACK_STOPPED) {
                if (gRequestedSoundChannels[i].id == gActiveSoundChannels[i].id) {
                    gRequestedSoundChannels[i].id = SOUND_CHANNEL_FREE;
                }
                soundPlayerFree(gSoundPlayer, gActiveSoundChannels[i].id);
                gActiveSoundChannels[i].id = SOUND_CHANNEL_FREE;
                gActiveSoundChannels[i].sound = SOUND_NONE;
            } else if (soundIsPastEnd(gSoundPlayer, gActiveSoundChannels[i].id)) {
                soundPlayerSelect(gSoundPlayer, gActiveSoundChannels[i].id);
                soundPlayerStop(gSoundPlayer);
                soundPlayerSetPriority(gSoundPlayer, gActiveSoundChannels[i].id, 0);
                gActiveSoundChannels[i].priority = 0;
            }
        }

        /* Change a playing sound in place. A replacement waits for a free channel. */
        if (gRequestedSoundChannels[i].id == gActiveSoundChannels[i].id) {
            if (gActiveSoundChannels[i].id >= 0) {
                soundPlayerSelect(gSoundPlayer, gActiveSoundChannels[i].id);
                if (gActiveSoundChannels[i].volume != gRequestedSoundChannels[i].volume) {
                    soundPlayerSetVolume(gSoundPlayer, gRequestedSoundChannels[i].volume);
                    gActiveSoundChannels[i].volume = gRequestedSoundChannels[i].volume;
                }
                if (gActiveSoundChannels[i].pitch != gRequestedSoundChannels[i].pitch) {
                    pitch = gRequestedSoundChannels[i].pitch < minPitch ?
                            minPitch : gRequestedSoundChannels[i].pitch;
                    soundPlayerSetPitch(gSoundPlayer, pitch);
                    gActiveSoundChannels[i].pitch = gRequestedSoundChannels[i].pitch;
                }
                if (gActiveSoundChannels[i].pan != gRequestedSoundChannels[i].pan) {
                    soundPlayerSetPan(gSoundPlayer, gRequestedSoundChannels[i].pan);
                    gActiveSoundChannels[i].pan = gRequestedSoundChannels[i].pan;
                }
            }
        } else if (gActiveSoundChannels[i].id != SOUND_CHANNEL_FREE) {
            if (gActiveSoundChannels[i].priority) {
                soundPlayerSelect(gSoundPlayer, gActiveSoundChannels[i].id);
                soundPlayerStop(gSoundPlayer);
                soundPlayerSetPriority(gSoundPlayer, gActiveSoundChannels[i].id, 0);
                gActiveSoundChannels[i].priority = 0;
            }
        } else if (gRequestedSoundChannels[i].sound != SOUND_NONE) {
            gRequestedSoundChannels[i].id = soundAllocate(gRequestedSoundChannels[i].sound);
            if (gRequestedSoundChannels[i].id == SOUND_CHANNEL_FREE) {
                continue;
            }
            soundPlayerSelect(gSoundPlayer, gRequestedSoundChannels[i].id);
            pitch = gRequestedSoundChannels[i].pitch < minPitch ? minPitch : gRequestedSoundChannels[i].pitch;
            soundPlayerSetPitch(gSoundPlayer, pitch);
            soundPlayerSetPriority(gSoundPlayer, gRequestedSoundChannels[i].id, gRequestedSoundChannels[i].priority);
            soundPlayerSetVolume(gSoundPlayer, gRequestedSoundChannels[i].volume);
            soundPlayerSetPan(gSoundPlayer, gRequestedSoundChannels[i].pan);
            soundPlayerPlay(gSoundPlayer);
            gActiveSoundChannels[i] = gRequestedSoundChannels[i];
        }
    }
}

/* Empty hook after each enabled audio frame. */
void audioAfterFrame(void)
{
}
