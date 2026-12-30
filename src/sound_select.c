#include "sound_driver.h"
#include "actor.h"

/*
 * guess: the end of this file. func_80007008 begins off a multiple of 16 and belongs to the object
 * of func_80006C30. func_800072C0 is the only later start where another object could begin.
 */

int D_800D122C = -1;
int D_800D1230 = 32000;
float D_800D1234 = 1.0f;

extern int D_800D11C0;
extern int D_80190080;

/* guess: select a sound and volume from four bytes of the level name */
void func_80006C30(const unsigned char *name)
{
    if (name == 0 || *name == 0) {
        return;
    }

    switch (*(const int *)name) {
        case 0x4D61696E: /* "Main" */
            D_800D122C = 0x62;
            D_800D1230 = 0x7918;
            break;
        case 0x5468656D: /* "Them" */
            D_800D122C = 0x0C;
            D_800D1230 = 0x7918;
            break;
        case 0x43757420: /* "Cut " */
            D_800D122C = -1;
            D_800D1230 = 0x55F0;
            break;
        case 0x312E2042: /* "1. B" */
            D_800D122C = 0x0D;
            D_800D1230 = 0x6D60;
            break;
        case 0x32612E20: /* "2a. " */
            D_800D122C = 0x35;
            D_800D1230 = 0x61A8;
            break;
        case 0x32622E20: /* "2b. " */
            D_800D122C = 0x35;
            D_800D1230 = 0x61A8;
            break;
        case 0x332E2041: /* "3. A" */
            D_800D122C = 0x33;
            D_800D1230 = 0x7D00;
            break;
        case 0x34612E20: /* "4a. " */
            D_800D122C = 0x36;
            D_800D1230 = 0x6D60;
            break;
        case 0x34622E20: /* "4b. " */
            D_800D122C = 0x37;
            D_800D1230 = 0x4E20;
            break;
        case 0x36612E20: /* "6a. " */
            D_800D122C = 0x38;
            D_800D1230 = 0x61A8;
            break;
        case 0x36622E20: /* "6b. " */
            D_800D122C = 0x38;
            D_800D1230 = 0x61A8;
            break;
        case 0x372E2053: /* "7. S" */
            D_800D122C = 0x7C;
            D_800D1230 = 0x6D60;
            break;
        case 0x39612E20: /* "9a. " */
            D_800D122C = 0x35;
            D_800D1230 = 0x61A8;
            break;
        case 0x39622E20: /* "9b. " */
            D_800D122C = 0x35;
            D_800D1230 = 0x61A8;
            break;
        case 0x39632E20: /* "9c. " */
            D_800D122C = 0x35;
            D_800D1230 = 0x61A8;
            break;
        case 0x31302E20: /* "10. " */
            D_800D122C = 0x34;
            D_800D1230 = 0x5208;
            break;
        case 0x3131612E: /* "11a." */
            D_800D122C = 0x7D;
            D_800D1230 = 0x61A8;
            break;
        case 0x3131622E: /* "11b." */
            D_800D122C = 0x7D;
            D_800D1230 = 0x61A8;
            break;
        case 0x31322E20: /* "12. " */
            D_800D122C = 0x33;
            D_800D1230 = 0x61A8;
            break;
        case 0x31332E20: /* "13. " */
            D_800D122C = 0x7E;
            D_800D1230 = 0x7918;
            break;
        case 0x426F7373: /* "Boss" */
            D_800D122C = 0x37;
            D_800D1230 = 0x61A8;
            break;
        case 0x4E6F6E65: /* "None" */
        default:
            D_800D122C = -1;
            D_800D1230 = 0;
            break;
    }
}

void func_80007008(void)
{
    int mode;
    int volume;

    if (D_800D11C0 == 0 && D_800D122C >= 0) {
        volume = D_800D1230;
        volume = (int)(volume * D_800D1234);
        mode = func_800265E4();
        if (mode == 1) {
            volume /= 2;
        }
        func_80007334(D_800D122C, 7, 0.25f, volume, 1);
    }
}

void func_800070A8(short soundId, short priority, float pitch, int volume, short pan, int continuous)
{
    int i;
    int slot;
    int bestPriority;

    pitch *= 2;
    if (continuous != 0) {
        for (i = 0; i < SFX_CHANNELS; i++) {
            if (requestedChannels[i].continuous != 0 && requestedChannels[i].sound == soundId) {
                if (volume >= requestedChannels[i].volume || D_80190080 != requestedChannels[i].lastFrame) {
                    requestedChannels[i].pitch = pitch;
                    requestedChannels[i].volume = volume;
                    requestedChannels[i].priority = priority;
                    requestedChannels[i].pan = pan;
                    requestedChannels[i].lastFrame = D_80190080;
                }
                return;
            }
        }
    }

    slot = -1;
    for (i = 0; i < SFX_CHANNELS; i++) {
        if (requestedChannels[i].id == -1 && slot == -1) {
            slot = i;
        }
    }

    if (slot == -1) {
        bestPriority = priority;
        for (i = 0; i < SFX_CHANNELS; i++) {
            if (requestedChannels[i].priority < bestPriority) {
                bestPriority = requestedChannels[i].priority;
                slot = i;
            }
        }
    }

    if (slot != -1) {
        requestedChannels[slot].sound = soundId;
        requestedChannels[slot].id = -2;
        requestedChannels[slot].continuous = continuous;
        requestedChannels[slot].lastFrame = D_80190080;
        requestedChannels[slot].priority = priority;
        requestedChannels[slot].pitch = pitch;
        requestedChannels[slot].volume = volume;
        requestedChannels[slot].pan = pan;
    }
}
