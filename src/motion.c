#include "motion.h"
#include "node_matrices.h"

/* guess: motion and curve interpolation shared a file. The clip lookup starts at 0x800185CC. */

/* guess: these two words loaded with the level belong with the
 * animation step immediately after them. Their use is unknown. */
int D_800D4040 = 0;
int D_800D4044 = 0;
float D_800D4048 = 0.0f;                   /* amount to advance the clip */
short D_800D404C[3] = { 2, 0, 1 };         /* angle indices for Z, X and Y rotations */

/* The value between two frames of a curve. Angles take the shorter way round. */
float func_80017BA0(const float *values, int frame, int next, float t, short isAngle)
{
    float from;
    float to;
    float value;
    double difference;

    if (frame == next) {
        return values[frame];
    }
    from = values[frame];
    to = values[next];
    if (isAngle) {
        difference = to - from;
        if (difference > 180.0) {
            from += 360.0;
        } else if (difference < -180.0) {
            to += 360.0;
        }
    }
    value = (to - from) * t + from;
    if (isAngle) {
        if (value > 180.0f) {
            value -= 360.0f;
        }
        if (value < -180.0f) {
            value += 360.0f;
        }
    }
    return value;
}

/* Moves the time of a clip on, and keeps it between start and end. */
void func_80017CAC(Clip *clip)
{
    ClipInfo *info = clip->info;
    float step = clip->rate * D_800D4048;

    clip->time += step;
    if (clip->time < info->start) {
        switch (info->atStart) {
        case CLIP_STOP:
            clip->time = info->start;
            break;
        case CLIP_LOOP:
            while (clip->time < info->start) {
                if (info->start == info->end) {
                    clip->time = info->start;
                } else {
                    clip->time += info->end - info->start;
                }
            }
            break;
        }
    }
    if (clip->time > info->end) {
        switch (info->atEnd) {
        case CLIP_STOP:
            clip->time = info->end;
            break;
        case CLIP_LOOP:
            while (clip->time > info->end) {
                if (info->start == info->end) {
                    clip->time = info->start;
                } else {
                    clip->time -= info->end - info->start;
                }
            }
            break;
        }
    }
}

/* Reads the angles and the offset of a channel at a time. */
void func_80017DE4(Channel *channel, float time, int count)
{
    int i;
    int frame;
    int next;
    int found;
    float t;
    float position;
    float *times;
    float step;

    if (channel->info->flags & CHANNEL_EVEN) {
        step = channel->info->key.step;
        if (time < 1.0f) {
            frame = 0;
            next = 1;
            t = 0.0f;
        } else {
            position = (time - 1.0f) / step;
            if (position < 0) {
                frame = position - 0.999999f;
            } else {
                frame = position;
            }
            next = frame + 1;
            if (next >= count) {
                next = count - 1;
                frame = next;
                t = 0.0f;
            } else {
                t = position - frame;
            }
        }
    } else {
        times = channel->info->key.times;
        frame = 0;
        found = 0;
        if (times == 0) {
            next = 0;
            t = 0.0f;
        } else {
            frame = channel->frame;
            if (frame >= count || time < times[frame]) {
                frame = 0;
            }
            for (i = frame; i < count && !found; i++) {
                if (times[i] <= time) {
                    frame = i;
                } else {
                    found = 1;
                }
            }
            next = frame + 1;
            if (next >= count) {
                next = count - 1;
                t = 0.0f;
            } else {
                t = (time - times[frame]) / (times[next] - times[frame]);
            }
            channel->frame = frame;
        }
    }
    for (i = 0; i < 3; i++) {
        if (!(channel->info->flags & CHANNEL_OFFSETS) || channel->info->offsets[i] == 0) {
            channel->offset[i] = channel->info->fixedOffset[i];
        } else {
            channel->offset[i] = func_80017BA0(channel->info->offsets[i], frame, next, t, 0);
        }
    }
    for (i = 0; i < 3; i++) {
        if (!(channel->info->flags & CHANNEL_ANGLES) || channel->info->angles[i] == 0) {
            channel->angles[i] = channel->info->fixedAngles[i];
        } else {
            channel->angles[i] = func_80017BA0(channel->info->angles[i], frame, next, t, 1);
        }
    }
}

/* guess: the two samples use the same clip lookup. The comparison limits
 * below are doubles and the weights stored at the endpoints are floats. */
#define SAMPLE_CHANNEL(ch, animation) do { \
    const Clip *clip = (animation); \
    int count = clip->info->frameCount; \
    func_80017DE4((ch), clip->time, count); \
} while (0)

/* Moves the nodes to a place between two clips. */
void func_80018088(Motion *motion)
{
    Clip *from;
    Clip *to;
    Channel *channel;
    Channel *other;
    Channel *match;
    Channel *goal;              /* guess: the match under a second name, see 0x80018260 */
    float ratio;
    float rest;
    /* guess: the list heads, output pointers and limits were named separately. */
    Channel *first;
    Channel *targets;
    const double low = 0.0;
    const double high = 1.0;
    Vec3 offset;
    Vec3 angles;
    float *offsetOut;
    float *anglesOut;
    const float start = 0.0f;
    const float end = 1.0f;
    short i;

    if (motion != 0) {
        from = motion->current;
        to = motion->target;
        if (from != 0 || to != 0) {
            if (from == 0 || motion->duration <= 0.0f) {
                func_80017CAC(to);
                func_80018378(to, to->scale);
                motion->unk4 = to->info->unk8;
            } else if (to == 0) {
                func_80017CAC(from);
                func_80018378(from, from->scale);
                motion->unk4 = from->info->unk8;
            } else {
                func_80017CAC(from);
                func_80017CAC(to);
                ratio = motion->time / motion->duration;
                if (ratio > high) {
                    ratio = end;
                }
                if (ratio < low) {
                    ratio = start;
                }
                rest = high - ratio;
                motion->unk4 = from->info->unk8 * rest + ratio * to->info->unk8;
                first = from->channels;
                for (channel = first; channel != 0; channel = channel->next) {
                    match = 0;
                    targets = to->channels;
                    for (other = targets; other != 0 && match == 0; other = other->next) {
                        if (channel->node == other->node) {
                            match = other;
                        }
                    }
                    if (match != 0) {
                        goal = match;
                        SAMPLE_CHANNEL(channel, from);
                        SAMPLE_CHANNEL(goal, to);
                        for (i = 0; i < 3; i++) {
                            if ((channel->info->flags & CHANNEL_NO_BLEND)
                                || (goal->info->flags & CHANNEL_NO_BLEND)) {
                                offset[i] = goal->offset[i];
                                angles[i] = goal->angles[i];
                            } else {
                                offset[i] = rest * channel->offset[i] + goal->offset[i] * ratio;
                                angles[i] = rest * channel->angles[i] + goal->angles[i] * ratio;
                            }
                        }
                        offsetOut = channel->offset;
                        anglesOut = channel->angles;
                        offsetOut[0] = offset[0];
                        offsetOut[1] = offset[1];
                        offsetOut[2] = offset[2];
                        anglesOut[0] = angles[0];
                        anglesOut[1] = angles[1];
                        anglesOut[2] = angles[2];
                        func_800183E8(channel, from->scale);
                    }
                }
            }
        }
    }
}

#undef SAMPLE_CHANNEL

/* Moves the nodes of one clip. */
void func_80018378(Clip *clip, float scale)
{
    Channel *channel;

    func_80017CAC(clip);
    for (channel = clip->channels; channel != 0; channel = channel->next) {
        func_80017DE4(channel, clip->time, clip->info->frameCount);
        func_800183E8(channel, scale);
    }
}

/* Puts the angles and the offset of a channel into its node. */
void func_800183E8(Channel *channel, float scale)
{
    Mat4 nodeMat;
    NodeEdit edit;
    float angle;
    int i;

    mat4Copy(nodeMat, channel->info->matrix);
    for (i = 0; i < 3; i++) {
        nodeMat[3][i] += channel->offset[i] * scale;
    }
    if (channel->info->flags & CHANNEL_ONE_MATRIX) {
        func_80010AF8(edit.localRotation, channel->angles[0], channel->angles[1], channel->angles[2]);
        mat4PreMultiply(nodeMat, edit.localRotation);
    } else {
        angle = channel->angles[D_800D404C[0]];
        if (angle != 0.0) {
            func_80010AF8(edit.localRotation, angle, 0.0f, 0.0f);
            mat4PreMultiply(nodeMat, edit.localRotation);
        }
        angle = channel->angles[D_800D404C[2]];
        if (angle != 0.0) {
            func_80010AF8(edit.localRotation, 0.0f, 0.0f, angle);
            mat4PreMultiply(nodeMat, edit.localRotation);
        }
        angle = channel->angles[D_800D404C[1]];
        if (angle != 0.0) {
            func_80010AF8(edit.localRotation, 0.0f, angle, 0.0f);
            mat4PreMultiply(nodeMat, edit.localRotation);
        }
    }
    if (channel->node != 0) {
        func_80011378(channel->node, nodeMat);
    }
}

/* Finds a clip by its id. */
Clip *func_800185CC(int id, Clip *clip)
{
    while (clip != 0) {
        if (clip->info->id == id) {
            return clip;
        }
        clip = clip->next;
    }
    return 0;
}

void func_80018600(Motion *motion)
{
    Channel *channel;

    for (channel = motion->current->channels; channel != 0; channel = channel->next) {
        if (channel->node != 0) {
            func_8001193C(channel->node, 0, 0, 0, 0);
        }
    }
}

void func_80018658(Motion *motion)
{
    Channel *channel;

    for (channel = motion->current->channels; channel != 0; channel = channel->next) {
        if (channel->node != 0) {
            func_8001193C(channel->node, 0, 0xFFFF, 0, 0);
        }
    }
}

/* Moves the nodes on by one frame. */
void func_800186B0(Motion *motion)
{
    int held;

    if (motion != 0) {
        D_800D4048 = D_80190068;
        if (motion->state & MOTION_HELD) {
            D_800D4048 = 0.0f;
            motion->state &= ~MOTION_HELD;
            held = 1;
        } else {
            held = 0;
        }
        if (motion->clips != 0) {
            switch (motion->state) {
            case MOTION_PLAY:
                if (motion->current != 0) {
                    func_80018378(motion->current, motion->current->scale);
                    motion->unk4 = motion->current->info->unk8;
                }
                break;
            case MOTION_BLEND:
                motion->time += D_800D4048;
                if (motion->time >= motion->duration || motion->target == 0) {
                    motion->state = MOTION_PLAY;
                    if (motion->target != 0) {
                        motion->current = motion->target;
                    }
                    func_80018378(motion->current, motion->current->scale);
                    motion->unk4 = motion->current->info->unk8;
                } else {
                    func_80018088(motion);
                }
                break;
            }
            if (held) {
                motion->state |= MOTION_HELD;
            }
        }
    }
}

/* guess: marks the offset as not set, func_80018904 does the same */
void func_80018820(Channel *channel, float time)
{
    channel->offset[2] = -1000.0f;
}

void func_80018834(Clip *clip, float time)
{
    Channel *channel;

    clip->time = time;
    for (channel = clip->channels; channel != 0; channel = channel->next) {
        func_80018820(channel, time);
    }
}

void func_80018880(Motion *motion, int id, float rate)
{
    Clip *clip;

    if (motion != 0) {
        clip = func_800185CC(id, motion->clips);
        if (clip != 0) {
            clip->rate = rate;
        }
    }
}

void func_800188C0(Motion *motion, int id, float time)
{
    Clip *clip;

    if (motion != 0) {
        clip = func_800185CC(id, motion->clips);
        if (clip != 0) {
            func_80018834(clip, time);
        }
    }
}

/* Starts a clip, at once or with a blend. */
void func_80018904(Motion *motion, int id, int mode, float time, float duration, float rate)
{
    Clip *clip;
    Channel *channel;
    int unread[1];              /* guess: type and name. The original stores 0 at 0x80018920 and never reads
                                   it. IDO drops that store for a plain int and keeps it for an array. */
    float ratio;

    if (motion != 0) {
        unread[0] = 0;
        motion->state &= ~MOTION_HELD;
        clip = func_800185CC(id, motion->clips);
        if (clip != 0) {
            for (channel = clip->channels; channel != 0; channel = channel->next) {
                if (channel->node == 0) {
                    channel->offset[2] = -1000.0f;
                }
            }
            clip->rate = rate;
            if (clip == motion->target) {
                if (mode == START_NOW_AGAIN || mode == START_BLEND_AGAIN) {
                    if (motion->current != 0 && clip->partner == motion->current) {
                        time = motion->current->time;
                    }
                    func_80018834(clip, time);
                }
            } else {
                if (duration < 0) {
                    mode = START_NOW;
                }
                switch (mode) {
                case START_NOW:
                case START_NOW_AGAIN:
                    if (motion->clips != 0) {
                        motion->state = MOTION_PLAY;
                        if (motion->current != 0 && clip->partner == motion->current) {
                            time = motion->current->time;
                        }
                        motion->current = clip;
                        motion->target = clip;
                        if (motion->current != 0) {
                            func_80018834(motion->current, time);
                        }
                    }
                    break;
                case START_BLEND:
                case START_BLEND_AGAIN:
                    if (motion->clips != 0) {
                        if (motion->state == MOTION_PLAY) {
                            motion->state = MOTION_BLEND;
                            motion->target = clip;
                            if (motion->current != 0 && clip->partner == motion->current) {
                                time = motion->current->time;
                            }
                            motion->time = 0.0f;
                            motion->duration = duration;
                            func_80018834(motion->target, time);
                        } else if (motion->state == MOTION_BLEND) {
                            if (clip == motion->current) {
                                ratio = motion->time / motion->duration;
                                motion->current = motion->target;
                                motion->target = clip;
                                motion->duration = duration;
                                ratio = 1.0 - ratio;
                                motion->time = duration * ratio;
                            } else {
                                motion->current = motion->target;
                                motion->target = clip;
                                if (clip->partner == motion->current) {
                                    time = motion->current->time;
                                }
                                motion->time = 0.0f;
                                motion->duration = duration;
                                func_80018834(motion->target, time);
                            }
                        }
                    }
                    break;
                }
            }
        }
    }
}

/* Starts an action, unless a more important one still runs. */
int func_80018B78(int id, int flags, ActionState *state, Motion *motion)
{
    Action *action;
    Action *old;
    int mode;

    action = state->actions;
    while (id != action->id && action->id != -1) {
        action++;
    }
    if (action->id == -1) {
        return 0;
    }
    old = state->action;
    if (id == old->id && !(flags & (ACTION_AGAIN | ACTION_NEXT))) {
        state->time = 0.0f;
        return 1;
    }
    if (id != old->id && state->time < old->minimum && old->priority >= action->priority) {
        return 0;
    }
    if (action->blend < 0) {
        mode = START_NOW_AGAIN;
    } else if (flags & ACTION_NEXT) {
        mode = START_BLEND_AGAIN;
    } else {
        mode = START_BLEND;
    }
    state->time = 0.0f;
    state->action = action;
    func_80018904(motion, action->clip, mode, action->time, action->blend, action->rate);
    return 1;
}

/* Lets the time of an action pass and starts the next one. */
void func_80018CB8(ActionState *state, Motion *motion)
{
    Action *action = state->action;

    state->time += D_80190068;
    if (state->time > action->length && action->next >= 0) {
        func_80018B78(action->next, ACTION_NEXT, state, motion);
    }
}

int func_80018D24(int id, int flags, ActionIndex *state, Motion *motion, Action *actions)
{
    Action *action;
    Action *old = &actions[state->index];
    int index;

    for (index = 0, action = actions; id != action->id && action->id != -1; index++, action++) {
    }
    if (action->id == -1) {
        return 0;
    }
    if (id == old->id && !(flags & ACTION_AGAIN)) {
        state->time = 0.0f;
        return 1;
    }
    if (state->time < old->minimum && old->priority >= action->priority) {
        return 0;
    }
    state->time = 0.0f;
    state->index = index;
    func_80018904(motion, action->clip, START_BLEND, action->time, action->blend, action->rate);
    return 1;
}

void func_80018E44(ActionIndex *state, Motion *motion, Action *actions)
{
    Action *action = &actions[state->index];

    state->time += D_80190068;
    if (state->time > action->length && action->next >= 0) {
        func_80018D24(action->next, ACTION_AGAIN, state, motion, actions);
    }
}
