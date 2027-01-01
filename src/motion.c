#include "frame_time.h"
#include "motion.h"
#include "node_matrices.h"
#include "transform.h"

/*
 * Animation: clips move the nodes of a model through channels, and a motion blends from one clip to the next. An
 * action starts a clip and names the one that follows.
 *
 * guess: motion and curve interpolation shared a file. The clip lookup starts at 0x800185CC.
 */

/* guess: these two words loaded with the level belong with the
 * animation step immediately after them. Their use is unknown. */
int D_800D4040 = 0;
int D_800D4044 = 0;
float gMotionStep = 0.0f;                  /* amount to advance the clip */
short gMotionAngleOrder[3] = { 2, 0, 1 };  /* angle indices for Z, X and Y rotations */

/* The value between two frames of a curve. Angles take the shorter way round. Between two clips they do not,
 * see motionBlend. */
float channelInterpolate(const float *values, int frame, int next, float t, short isAngle)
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
void clipAdvance(Clip *clip)
{
    ClipInfo *info = clip->info;
    float step = clip->rate * gMotionStep;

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
void channelSample(Channel *channel, float time, int count)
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
            /* Continue from the last sample unless playback moved back past it. */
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
            channel->offset[i] = channelInterpolate(channel->info->offsets[i], frame, next, t, 0);
        }
    }
    for (i = 0; i < 3; i++) {
        if (!(channel->info->flags & CHANNEL_ANGLES) || channel->info->angles[i] == 0) {
            channel->angles[i] = channel->info->fixedAngles[i];
        } else {
            channel->angles[i] = channelInterpolate(channel->info->angles[i], frame, next, t, 1);
        }
    }
}

/* guess: the two samples use the same clip lookup. The comparison limits
 * below are doubles and the weights stored at the endpoints are floats. */
#define SAMPLE_CHANNEL(ch, animation) do { \
    const Clip *clip = (animation); \
    int count = clip->info->frameCount; \
    channelSample((ch), clip->time, count); \
} while (0)

/* Moves the nodes to a place between two clips. */
void motionBlend(Motion *motion)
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
                clipAdvance(to);
                clipApply(to, to->scale);
                motion->heightOffset = to->info->heightOffset;
            } else if (to == 0) {
                clipAdvance(from);
                clipApply(from, from->scale);
                motion->heightOffset = from->info->heightOffset;
            } else {
                clipAdvance(from);
                clipAdvance(to);
                ratio = motion->time / motion->duration;
                if (ratio > high) {
                    ratio = end;
                }
                if (ratio < low) {
                    ratio = start;
                }
                rest = high - ratio;
                motion->heightOffset = from->info->heightOffset * rest + ratio * to->info->heightOffset;
                /* Blend only channels that drive the same node in both clips. */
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
                        channelApply(channel, from->scale);
                    }
                }
            }
        }
    }
}

#undef SAMPLE_CHANNEL

/* Moves the nodes of one clip. */
void clipApply(Clip *clip, float scale)
{
    Channel *channel;

    clipAdvance(clip);
    for (channel = clip->channels; channel != 0; channel = channel->next) {
        channelSample(channel, clip->time, clip->info->frameCount);
        channelApply(channel, scale);
    }
}

/* Puts the angles and the offset of a channel into its node. */
void channelApply(Channel *channel, float scale)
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
        mat4FromAngles(edit.localRotation, channel->angles[0], channel->angles[1], channel->angles[2]);
        mat4PreMultiply(nodeMat, edit.localRotation);
    } else {
        angle = channel->angles[gMotionAngleOrder[0]];
        if (angle != 0.0) {
            mat4FromAngles(edit.localRotation, angle, 0.0f, 0.0f);
            mat4PreMultiply(nodeMat, edit.localRotation);
        }
        angle = channel->angles[gMotionAngleOrder[2]];
        if (angle != 0.0) {
            mat4FromAngles(edit.localRotation, 0.0f, 0.0f, angle);
            mat4PreMultiply(nodeMat, edit.localRotation);
        }
        angle = channel->angles[gMotionAngleOrder[1]];
        if (angle != 0.0) {
            mat4FromAngles(edit.localRotation, 0.0f, angle, 0.0f);
            mat4PreMultiply(nodeMat, edit.localRotation);
        }
    }
    if (channel->node != 0) {
        nodeSetMatrix(channel->node, nodeMat);
    }
}

/* Finds a clip by its id. */
Clip *clipFind(int id, Clip *clip)
{
    while (clip != 0) {
        if (clip->info->id == id) {
            return clip;
        }
        clip = clip->next;
    }
    return 0;
}

/* Hides every node driven by the motion's current clip. */
void motionHide(Motion *motion)
{
    Channel *channel;

    for (channel = motion->current->channels; channel != 0; channel = channel->next) {
        if (channel->node != 0) {
            HIDE_NODE(channel->node);
        }
    }
}

/* Shows every node driven by the motion's current clip. */
void motionShow(Motion *motion)
{
    Channel *channel;

    for (channel = motion->current->channels; channel != 0; channel = channel->next) {
        if (channel->node != 0) {
            SHOW_NODE(channel->node);
        }
    }
}

/* Moves the nodes on by one frame. */
void motionUpdate(Motion *motion)
{
    int held;

    if (motion != 0) {
        gMotionStep = gFrameSeconds;
        if (motion->state & MOTION_HELD) {
            gMotionStep = 0.0f;
            motion->state &= ~MOTION_HELD;
            held = 1;
        } else {
            held = 0;
        }
        if (motion->clips != 0) {
            switch (motion->state) {
            case MOTION_PLAY:
                if (motion->current != 0) {
                    clipApply(motion->current, motion->current->scale);
                    motion->heightOffset = motion->current->info->heightOffset;
                }
                break;
            case MOTION_BLEND:
                motion->time += gMotionStep;
                if (motion->time >= motion->duration || motion->target == 0) {
                    motion->state = MOTION_PLAY;
                    if (motion->target != 0) {
                        motion->current = motion->target;
                    }
                    clipApply(motion->current, motion->current->scale);
                    motion->heightOffset = motion->current->info->heightOffset;
                } else {
                    motionBlend(motion);
                }
                break;
            }
            if (held) {
                motion->state |= MOTION_HELD;
            }
        }
    }
}

/* guess: marks the offset as not set, motionPlay does the same */
void channelReset(Channel *channel, float time)
{
    channel->offset[2] = -1000.0f;
}

/* Sets a clip's playback time and resets all its channels. */
void clipSetTime(Clip *clip, float time)
{
    Channel *channel;

    clip->time = time;
    for (channel = clip->channels; channel != 0; channel = channel->next) {
        channelReset(channel, time);
    }
}

/* Finds a clip by id in a motion and sets its playback rate. */
void motionSetRate(Motion *motion, int id, float rate)
{
    Clip *clip;

    if (motion != 0) {
        clip = clipFind(id, motion->clips);
        if (clip != 0) {
            clip->rate = rate;
        }
    }
}

/* Finds a clip by id in a motion and sets its playback time. */
void motionSetTime(Motion *motion, int id, float time)
{
    Clip *clip;

    if (motion != 0) {
        clip = clipFind(id, motion->clips);
        if (clip != 0) {
            clipSetTime(clip, time);
        }
    }
}

/* Starts a clip, at once or with a blend. */
void motionPlay(Motion *motion, int id, int mode, float time, float duration, float rate)
{
    Clip *clip;
    Channel *channel;
    int unread[1];              /* guess: an array. The original stores 0 at 0x80018920 and never reads
                                   it. IDO drops that store for a plain int and keeps it for an array. */
    float ratio;

    if (motion != 0) {
        unread[0] = 0;
        motion->state &= ~MOTION_HELD;
        clip = clipFind(id, motion->clips);
        if (clip != 0) {
            for (channel = clip->channels; channel != 0; channel = channel->next) {
                if (channel->node == 0) {
                    channel->offset[2] = -1000.0f;
                }
            }
            clip->rate = rate;
            /* An existing target keeps its time unless the caller asked to restart it. */
            if (clip == motion->target) {
                if (mode == START_NOW_AGAIN || mode == START_BLEND_AGAIN) {
                    if (motion->current != 0 && clip->partner == motion->current) {
                        time = motion->current->time;
                    }
                    clipSetTime(clip, time);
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
                            clipSetTime(motion->current, time);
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
                            clipSetTime(motion->target, time);
                        } else if (motion->state == MOTION_BLEND) {
                            /* When returning to the source clip, reverse the blend without changing the mix. */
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
                                clipSetTime(motion->target, time);
                            }
                        }
                    }
                    break;
                }
            }
        }
    }
}

/* Starts an action. Until the action before has run for its shortest time, only a more important one replaces it. */
int actionStart(int id, int flags, ActionState *state, Motion *motion)
{
    Action *action;
    Action *old;
    int mode;

    action = state->actions;
    while (id != action->id && action->id != ACTION_NONE) {
        action++;
    }
    if (action->id == ACTION_NONE) {
        return 0;
    }
    old = state->action;
    /* A normal repeat extends the action without restarting its clip. */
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
    motionPlay(motion, action->clip, mode, action->time, action->blend, action->rate);
    return 1;
}

/* Lets the time of an action pass and starts the next one. */
void actionUpdate(ActionState *state, Motion *motion)
{
    Action *action = state->action;

    state->time += gFrameSeconds;
    if (state->time > action->length && action->next >= 0) {
        actionStart(action->next, ACTION_NEXT, state, motion);
    }
}

/* Starts an action from a caller-supplied table, updating the current index. */
int actionStartIndexed(int id, int flags, ActionIndex *state, Motion *motion, Action *actions)
{
    Action *action;
    Action *old = &actions[state->index];
    int index;

    for (index = 0, action = actions; id != action->id && action->id != ACTION_NONE; index++, action++) {
    }
    if (action->id == ACTION_NONE) {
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
    motionPlay(motion, action->clip, START_BLEND, action->time, action->blend, action->rate);
    return 1;
}

/* Advances an indexed action's timer and starts its follow-up action when done. */
void actionUpdateIndexed(ActionIndex *state, Motion *motion, Action *actions)
{
    Action *action = &actions[state->index];

    state->time += gFrameSeconds;
    if (state->time > action->length && action->next >= 0) {
        actionStartIndexed(action->next, ACTION_AGAIN, state, motion, actions);
    }
}
