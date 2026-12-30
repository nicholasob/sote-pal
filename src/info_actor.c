#include "info_actor.h"
#include "node_state.h"
#include "angles.h"
#include "frame_time.h"
#include "matrix.h"
#include "object.h"
#include "sound_driver.h"
#include "transform.h"
#include "texture_scroll.h"
#include "vector.h"

/* guess: 'Info' stop helpers, actor update, transform/sound, draw, message handling, and carrier transform. */

void func_800115C4(void *record, int index, void *value);

#define ABSF(x) ((x) < 0.0f ? -(x) : (x))
#define ABSDIFF(a, b) ((a) < (b) ? -((a) - (b)) : ((a) - (b)))

#define PLAY_MOVE_SOUND(info, defaultVol) \
    flags = (info)->infoFlags; \
    is3D = 1; \
    useZ = 1; \
    priority = 4; \
    volume = (defaultVol); \
    if (flags & 0x10) { \
        is3D = 0; \
    } \
    if (flags & 0x20) { \
        useZ = 0; \
    } \
    switch (flags & 0xF) { \
        case 0: \
            break; \
        case 1: \
            pitch = 0.25f; \
            soundId = 0x17; \
            priority = 6; \
            volume = 32000; \
            break; \
        case 2: \
            soundId = 0x53; \
            priority = 6; \
            pitch = ((float)func_800B9750() / 2147483648.0f) * 0.25 + 0.5; \
            volume = 32000; \
            break; \
        case 3: \
            soundId = 0x7A; \
            break; \
        case 4: \
            soundId = 0x7A; \
            volume = 32700; \
            break; \
        case 5: \
            pitch = 0.8f; \
            soundId = 0x7A; \
            volume = 32700; \
            break; \
        case 6: \
            pitch = 1.25f; \
            soundId = 0x7A; \
            volume = 32700; \
            break; \
        case 7: \
            soundId = 0x7A; \
            volume = 32700; \
            break; \
    }

void func_8007CD30(Info *info, InfoMsg *msg)
{
    while (msg != 0) {
        if (msg->target != 0) {
            func_80026744(msg->target, &msg->kind);
            if (msg->kind == 'pSFX' || msg->kind == 'lSFX') {
                info->infoFlags |= 0x20000;
            }
        }
        msg = msg->next;
    }
}

void func_8007CDCC(Info *info, short index)
{
    InfoStop *stop;

    if (index == info->stopIndex && info->pos == info->stops[info->stopIndex].pos) {
        stop = &info->stops[info->stopIndex];
        if (stop->wait == -1.0f) {
            info->state = 0;
        } else if (stop->wait == -3.0f) {
            info->state = -1;
        } else if (stop->wait == -2.0f) {
            info->state = -1;
        } else {
            info->state = 1;
            info->timer = stop->wait;
        }
    } else {
        info->stopIndex = index;
        if (info->stopIndex < 0) {
            info->stopIndex = INFO_STOP_COUNT - 1;
            while (info->stops[info->stopIndex].wait == -4.0f && info->stopIndex > 0) {
                info->stopIndex--;
            }
        }
        if (info->stopIndex >= INFO_STOP_COUNT || info->stops[info->stopIndex].wait == -4.0f) {
            info->stopIndex = 0;
        }
        stop = &info->stops[info->stopIndex];
        if (stop->pos < info->pos) {
            info->state = 3;
        } else {
            info->state = 2;
        }
    }
}

void func_8007CF88(Info *info)
{
    func_8007CDCC(info, info->stopIndex + 1);
    info->infoFlags &= ~0x10000;
}

void func_8007CFD0(Info *info)
{
    func_8007CDCC(info, info->stopIndex - 1);
    info->infoFlags &= ~0x10000;
}

void func_8007D018(Info *info)
{
    float base = info->stops[0].pos;
    int i;

    for (i = 0; i < INFO_STOP_COUNT; i++) {
        info->stops[i].pos -= base;
    }
}

void func_8007D0A8(Actor *actor)
{
}

void func_8007D0B0(Info *info)
{
    Mat4 rot;
    Mat4 trans;
    int type;
    float pos;
    unsigned int flags;
    Vec3 soundPos;
    float areaDist;
    float pivotDist;
    float factor;
    float pitch;
    int soundId;
    int priority;
    int volume;
    int is3D;
    int useZ;

    type = info->type;
    if (type == 4) {
        info->matrix[3][0] = info->pivot[0];
        info->matrix[3][1] = info->pivot[1];
        info->matrix[3][2] = info->pos;
        info->matrix[3][0] += info->baseOffset[0];
        info->matrix[3][1] += info->baseOffset[1];
        info->matrix[3][2] += info->baseOffset[2];
        if (!(info->infoFlags & 0x20000) && info->area != 0 &&
            (info->area->flags & AREA_SHOWN) && info->stepDelta != 0.0) {
            areaDist = vec3DistanceSquared(info->area->position, D_80113100.camera.position);
            if (info->pivot[0] == 0.0 && info->pivot[1] == 0.0 && info->pivot[2] == 0.0) {
                soundPos[0] = info->area->position[0];
                soundPos[1] = info->area->position[1];
            } else {
                pivotDist = vec3DistanceSquared(info->pivot, D_80113100.camera.position);
                if (pivotDist < areaDist) {
                    soundPos[0] = info->pivot[0];
                    soundPos[1] = info->pivot[1];
                } else {
                    soundPos[0] = info->area->position[0];
                    soundPos[1] = info->area->position[1];
                }
            }
            soundPos[2] = D_80113100.camera.position[2];
            pos = info->pos;
            if (ABSF(pos) < ABSDIFF(pos, info->stops[info->stopIndex].pos)) {
                factor = ABSDIFF(pos, info->stops[info->stopIndex].pos) / 2.0;
            } else {
                factor = ABSF(pos) / 2.0;
            }
            if (factor < 1.0) {
                factor = 1.0f;
            }
            pitch = 1.0 / factor * 0.5 + 1.0;
            soundId = 0x46;
            if (!(info->area->flags & AREA_HAS_PLATFORM)) {
                pitch = 1.0f;
                soundId = 0x6F;
            }
            PLAY_MOVE_SOUND(info, 32000)
            soundPos[0] = info->matrix[3][0];
            soundPos[1] = info->matrix[3][1];
            soundPos[2] = info->matrix[3][2];
            if (!useZ) {
                soundPos[2] = D_80113100.camera.position[2];
            }
            if (is3D) {
                func_800073AC(soundId, priority, pitch / 4.0, volume, soundPos, 1, 20.0f, 200.0f);
            } else {
                func_800072C0(soundId, priority, pitch / 4.0, volume, 1);
            }
        }
    } else if (type == 2 || type == 3) {
        info->matrix[3][0] = info->pivot[0] + info->axis[0] * info->pos;
        info->matrix[3][1] = info->pivot[1] + info->axis[1] * info->pos;
        info->matrix[3][2] = info->pivot[2] + info->axis[2] * info->pos;
        info->matrix[3][0] += info->baseOffset[0];
        info->matrix[3][1] += info->baseOffset[1];
        info->matrix[3][2] += info->baseOffset[2];
        if (!(info->infoFlags & 0x20000) && info->area != 0 &&
            (info->area->flags & AREA_SHOWN) && info->stepDelta != 0.0) {
            areaDist = vec3DistanceSquared(info->area->position, D_80113100.camera.position);
            if (info->pivot[0] == 0.0 && info->pivot[1] == 0.0 && info->pivot[2] == 0.0) {
                soundPos[0] = info->area->position[0];
                soundPos[1] = info->area->position[1];
                soundPos[2] = info->area->position[2];
            } else {
                pivotDist = vec3DistanceSquared(info->pivot, D_80113100.camera.position);
                if (pivotDist < areaDist) {
                    soundPos[0] = info->pivot[0];
                    soundPos[1] = info->pivot[1];
                    soundPos[2] = info->pivot[2];
                } else {
                    soundPos[0] = info->area->position[0];
                    soundPos[1] = info->area->position[1];
                    soundPos[2] = info->area->position[2];
                }
            }
            pos = info->pos;
            if (ABSF(pos) < ABSDIFF(pos, info->stops[info->stopIndex].pos)) {
                factor = ABSDIFF(pos, info->stops[info->stopIndex].pos) / 2.0;
            } else {
                factor = ABSF(pos) / 2.0;
            }
            if (factor < 1.0) {
                factor = 1.0f;
            }
            soundPos[0] = info->matrix[3][0];
            soundPos[1] = info->matrix[3][1];
            soundPos[2] = info->matrix[3][2];
            pitch = 1.0f;
            soundId = 0x6F;
            PLAY_MOVE_SOUND(info, 20000)
            if (!useZ) {
                soundPos[2] = D_80113100.camera.position[2];
            }
            if (is3D) {
                func_800073AC(soundId, priority, pitch / 4.0, volume, soundPos, 1, 20.0f, 200.0f);
            } else {
                func_800072C0(soundId, priority, pitch / 4.0, volume, 1);
            }
        }
    } else if (type == 0 || type == 1) {
        func_80010C7C(rot, info->pos, info->axis[0], info->axis[1], info->axis[2]);
        func_80010C1C(trans, -info->pivot[0], -info->pivot[1], -info->pivot[2]);
        mat4Multiply(info->matrix, trans, rot);
        vec3Add(info->matrix[3], info->matrix[3], info->pivot);
        func_80011088(info->matrix, info->baseOffset[0], info->baseOffset[1], info->baseOffset[2],
                      info->matrix);
        if (!(info->infoFlags & 0x20000) && info->stepDelta != 0.0) {
            areaDist = vec3DistanceSquared(info->area->position, D_80113100.camera.position);
            if (info->pivot[0] == 0.0 && info->pivot[1] == 0.0 && info->pivot[2] == 0.0) {
                soundPos[0] = info->area->position[0];
                soundPos[1] = info->area->position[1];
                soundPos[2] = info->area->position[2];
            } else {
                pivotDist = vec3DistanceSquared(info->pivot, D_80113100.camera.position);
                if (pivotDist < areaDist) {
                    soundPos[0] = info->pivot[0];
                    soundPos[1] = info->pivot[1];
                    soundPos[2] = info->pivot[2];
                } else {
                    soundPos[0] = info->area->position[0];
                    soundPos[1] = info->area->position[1];
                    soundPos[2] = info->area->position[2];
                }
            }
            soundPos[0] = info->matrix[3][0];
            soundPos[1] = info->matrix[3][1];
            soundPos[2] = info->matrix[3][2];
            pitch = 1.0f;
            soundId = 0x46;
            PLAY_MOVE_SOUND(info, 20000)
            if (!useZ) {
                soundPos[2] = D_80113100.camera.position[2];
            }
            if (is3D) {
                func_800073AC(soundId, priority, pitch / 4.0, volume, soundPos, 1, 20.0f, 200.0f);
            } else {
                func_800072C0(soundId, priority, pitch / 4.0, volume, 1);
            }
        }
    }
}

void func_8007DD88(Info *info)
{
    InfoStop *stop;
    int reached;
    int done;

    info->prevPos = info->pos;
    if (info->type == -1) {
        return;
    }
    if (info->type == 11) {
        if (info->infoFlags & 0x80000000) {
            return;
        }
        info->timer -= D_80190068;
        if (info->timer < 0.0f) {
            info->stopIndex++;
            info->timer = info->speed;
        }
        return;
    }
    if (info->type == 7 || info->type == 8 || info->type == 10 || info->type == 9) {
        switch (info->state) {
            case 4:
            case 5:
            case 6:
            case 7:
                break;
            case 9:
                info->state = 10;
                break;
            case 8:
                info->state = 11;
                break;
            case 10:
                func_8007CD30(info, info->stops[0].msg);
                info->state = 4;
                break;
            case 11:
                if (info->type == 7) {
                    info->state = 7;
                } else if (info->type == 10) {
                    info->state = 6;
                } else if (info->type == 9) {
                    info->state = 4;
                } else {
                    info->state = 5;
                }
                func_8007CD30(info, info->stops[0].msg);
                break;
            default:
                info->state = 4;
                break;
        }
        return;
    }

    if (info->infoFlags & 0x80000000) {
        info->stepDelta = 0.0;
    } else {
        stop = &info->stops[info->stopIndex];
        if (stop->wait == -4.0f) {
            info->stepDelta = info->speed * D_80190068;
            info->pos = info->prevPos + info->stepDelta;
        } else {
            do {
                done = 1;
                if (info->state == 2 || info->state == 3) {
                    if (info->speed == 0.0f) {
                        done = 0;
                        reached = 1;
                    } else {
                        reached = 0;
                    }
                    if (info->state == 2) {
                        if (info->speed > 0.0f) {
                            info->pos += info->speed * D_80190068;
                        } else {
                            info->pos -= info->speed * D_80190068;
                        }
                        if (info->pos > stop->pos) {
                            reached = 1;
                        }
                    } else {
                        if (info->speed < 0.0f) {
                            info->pos += info->speed * D_80190068;
                        } else {
                            info->pos -= info->speed * D_80190068;
                        }
                        if (info->pos < stop->pos) {
                            reached = 1;
                        }
                    }
                    if (reached) {
                        info->infoFlags &= ~0x10000;
                        func_8007CD30(info, stop->msg);
                        info->pos = stop->pos;
                        if (stop->wait == -1.0f) {
                            info->state = 0;
                        } else if (stop->wait == -3.0f) {
                            info->state = -1;
                        } else if (stop->wait == -2.0f) {
                            info->state = -1;
                        } else {
                            info->state = 1;
                            info->timer = stop->wait;
                        }
                    }
                }
                if (info->state == 1) {
                    info->timer -= D_80190068;
                    if (info->timer < 0.0f) {
                        func_8007CF88(info);
                        stop = &info->stops[info->stopIndex];
                    } else {
                        done = 1;
                    }
                }
                info->stepDelta = info->pos - info->prevPos;
            } while (!done);
        }
    }

    if (info->type != 5 || info->type != 6) {
        func_8007D0B0(info);
    }
    if (info->type == 6 || info->type == 3) {
        info->delta[0] = info->axis[0] * info->stepDelta;
        info->delta[1] = info->axis[1] * info->stepDelta;
        info->delta[2] = info->axis[2] * info->stepDelta;
    }
    if (info->type == 1) {
        info->delta[2] = info->stepDelta;
    }
}

void func_8007E270(Info *info)
{
    void **textures = func_80019038(info->area, 0x15);
    void *target = func_80019038(info->area, 0x16);
    void *tex;

    if (textures != 0 && target != 0) {
        if (info->type == 11) {
            tex = textures[info->stopIndex];
            if (tex == 0) {
                info->stopIndex = 0;
                tex = textures[info->stopIndex];
            }
        } else {
            switch (info->state) {
                case 4:
                case 8:
                case 11:
                    tex = textures[0];
                    break;
                case 5:
                case 6:
                case 7:
                case 9:
                case 10:
                    tex = textures[1];
                    break;
                default:
                    tex = textures[0];
                    break;
            }
        }
        if (tex != 0) {
            func_800115C4(target, 1, tex);
        }
    }
}

void func_8007E358(Info *info)
{
    InfoTexAnim *anim = info->texAnim;

    if (anim != 0) {
        float u = -info->axis[1] * info->stepDelta * anim->scaleU;
        float v = -info->axis[0] * info->stepDelta * anim->scaleV;
        int i;

        for (i = 0; i < anim->count; i++) {
            func_8002109C(anim->dst[i], anim->src[i], u, v);
        }
    }
}

void func_8007E414(Info *info)
{
    switch (info->type) {
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
            func_8007E270(info);
            break;
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
            if (info->area != 0) {
                Node *door = func_80019038(info->area, ITEM_DOOR_NODE);
                Node *plat = func_80019038(info->area, ITEM_PLATFORM);

                if (door != 0) {
                    func_80011378(door, info->matrix);
                }
                if (plat != 0) {
                    func_80011378(plat, info->matrix);
                }
            }
            break;
        case 5:
        case 6:
            func_8007E358(info);
            break;
        case -1:
        default:
            break;
    }
}

typedef struct InfoStopMessage {
    int kind;
    short unk4;
    short stop;
} InfoStopMessage;

typedef struct InfoSpeedMessage {
    int kind;
    float speed;
} InfoSpeedMessage;

typedef struct InfoSquashMessage {
    int kind;
    Actor *target;
} InfoSquashMessage;

void func_8007E4DC(Info *info, void *message, void *sameMessage)
{
    switch (*(int *)message) {
        case 'Entr':
            if (!(info->infoFlags & 0x80000000)) {
                if (info->type == 9) {
                    func_8007CD30(info, info->stops[0].msg);
                } else if (info->state == 0) {
                    func_8007CF88(info);
                }
            }
            break;
        case 'Mort':
        case 'Trig':
            if (!(info->infoFlags & 0x80000000) && info->state == 0) {
                func_8007CF88(info);
            }
            break;
        case 'ZHit':
            if (!(info->infoFlags & 0x80000000)) {
                if (info->type == 9) {
                    func_8007CD30(info, info->stops[0].msg);
                } else if (info->state == 0) {
                    func_8007CF88(info);
                }
            }
            break;
        case 'Nudg':
            if (!(info->infoFlags & 0x80000000) && info->state == 0) {
                func_8007CF88(info);
                info->infoFlags |= 0x10000;
            }
        case 'ISct':
            if ((info->state == 2 && info->pos < 0.0f) || (info->state == 3 && info->pos > 0.0f)) {
                if (info->type != 1 && info->type != 3 && info->type != 5 && info->type != 6 &&
                    !(info->infoFlags & 0x10000) && !(info->infoFlags & 0x80)) {
                    func_8007CFD0(info);
                }
            }
            break;
        case 'Shot':
        case 'MIct':
            if (!(info->infoFlags & 0x80000000)) {
                switch (info->state) {
                    case 4:
                    case 8:
                    case 11:
                        func_800072C0(0x23, 4, 0.25f, 30000, 0);
                        info->state = 8;
                        break;
                    case 5:
                    case 9:
                    case 10:
                        func_800072C0(0x23, 4, 0.25f, 30000, 0);
                        info->state = 9;
                        break;
                    case 6:
                    case 7:
                        break;
                    default:
                        info->state = 4;
                        break;
                }
            }
            break;
        case 'Done':
            if (!(info->infoFlags & 0x80000000) && info->type == 7) {
                info->state = 4;
            }
            break;
        case 'GtoS':
            if (!(info->infoFlags & 0x80000000)) {
                func_8007CDCC(info, ((InfoStopMessage *)message)->stop);
            }
            break;
        case 'SpdC':
            info->speed = ((InfoSpeedMessage *)sameMessage)->speed;
            break;
        case 'RSet':
            {
                float savedSpeed;

                func_8007CDCC(info, ((InfoStopMessage *)message)->stop);
                savedSpeed = info->speed;
                info->speed = 100000.0f;
                func_8007DD88(info);
                info->speed = savedSpeed;
            }
            break;
        case 'GtoN':
            if (!(info->infoFlags & 0x80000000)) {
                func_8007CF88(info);
            }
            break;
        case 'GtoP':
            if (!(info->infoFlags & 0x80000000)) {
                func_8007CFD0(info);
            }
            break;
        case 'Mst0':
            info->infoFlags |= 0x80000000;
            break;
        case 'Mst1':
            info->infoFlags &= ~0x80000000;
            break;
        case 'SqsC':
            if (!(info->infoFlags & 0x80000000)) {
                int reply = 'Sqsh';

                func_80026744(((InfoSquashMessage *)message)->target, &reply);
            }
            break;
    }
}

void func_8007E958(Pose *pose, Area *area)
{
    Info *info = func_80019038(area, 0x19);

    if (info != 0) {
        if (info->type == 6 || info->type == 3) {
            pose->position[0] = pose->position[0] + info->delta[0];
            pose->position[1] = pose->position[1] + info->delta[1];
            pose->position[2] = pose->position[2] + info->delta[2];
        } else if (info->type == 1) {
            Vec3 offset;
            float sinA;
            float cosA;

            offset[0] = pose->position[0] - info->delta[0];
            offset[1] = pose->position[1] - info->delta[1];
            sinCosDegrees(info->delta[2], &sinA, &cosA);
            pose->position[0] = info->delta[0] + offset[0] * cosA - offset[1] * sinA;
            pose->position[1] = info->delta[1] + offset[0] * sinA + offset[1] * cosA;
            pose->angles[0] += info->delta[2];
        }
    }
}
