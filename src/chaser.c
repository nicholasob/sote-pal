#include "train.h"
#include "angles.h"
#include "camera.h"
#include "matrix.h"
#include "vector.h"

/*
 * Actors that follow a target at a distance.
 * guess: names and file split. Code, data and constants in train.c all
 * start on 16-byte boundaries. Twelve zero bytes follow D_800E3260.
 */

#define SCALE3(out, v, scale) \
    (out)[0] = (v)[0] * (scale); (out)[1] = (v)[1] * (scale); (out)[2] = (v)[2] * (scale)

#define SET_ROW(m, row, x, y, z, w) \
    (m)[row][0] = (x); (m)[row][1] = (y); (m)[row][2] = (z); (m)[row][3] = (w)

#define IDENTITY(m) \
    SET_ROW(m, 0, 1, 0, 0, 0); SET_ROW(m, 1, 0, 1, 0, 0); SET_ROW(m, 2, 0, 0, 1, 0); SET_ROW(m, 3, 0, 0, 0, 1)

float D_800E3260 = 50.0f;       /* limit for CHASER_LOCKED and CHASER_NEAR */

void func_800A23E0(Actor *actor) {
}

void func_800A23E8(Chaser *chaser) {
    Pose goal;
    Pose next;
    Pose pose;
    /* guess: tracking thresholds and the roll rate when the target slows down. */
    const double jumpDistanceSquared = 10000.0;
    const double minTargetSpeed = 10.0;
    const double idleRollRate = 45.0;
    float distance;
    float difference;
    float targetSpeed;
    float speed;
    float change;

    const float forwardBlend = 0.5f;
    const float sideBlend = 0.1f;
    const float turnResponse = 4.0f;
    const float rollResponse = 4.0f; /* PAL takes a separate branch for roll. */
    Vec3 direction;
    Vec3 forward;
    Vec3 turn;
    Vec3 place;
    int i;
    Mat4 own;
    Mat4 target;
    Vec3 forwardChange;
    Vec3 sideChange;
    Vec3 part;
    Mat4 smooth;

    if (chaser->target != 0) {
        COPY_MATRIX(target, chaser->target->matrix);
        COPY_MATRIX(own, chaser->matrix);
        func_800105F8(target, &goal);
        func_800105F8(own, &pose);
        goal.position[0] += chaser->offset[0];
        goal.position[1] += chaser->offset[1];
        goal.position[2] += chaser->offset[2];
        if (vec3DistanceSquared(chaser->goal, goal.position) > jumpDistanceSquared) {
            /* The target has jumped, so jump with it. */
            SUBTRACT3(pose.position, pose.position, chaser->goal);
            pose.position[0] = pose.position[0] + goal.position[0];
            pose.position[1] = pose.position[1] + goal.position[1];
            pose.position[2] = pose.position[2] + goal.position[2];
            COPY3(pose.angles, goal.angles);
            func_80010B54(chaser->matrix, &pose);
            COPY3(chaser->goal, goal.position);
        } else {
            SUBTRACT3(direction, goal.position, pose.position);
            distance = vec3Length(direction);
            if (distance > 0.0001f) {
                vec3Scale(direction, 1.0f / distance, direction);
                if (chaser->options & CHASER_LOCKED) {
                    if (distance > D_800E3260) {
                        return;
                    }
                    chaser->options &= ~CHASER_LOCKED;
                    chaser->options |= CHASER_NEAR;
                }
                if (chaser->options & CHASER_NEAR) {
                    if (distance < D_800E3260) {
                        return;
                    }
                    chaser->options &= ~CHASER_NEAR;
                }
                difference = distance - chaser->distance;
                targetSpeed = vec3Distance(chaser->goal, goal.position) / D_80190068;
                COPY3(chaser->goal, goal.position);
                speed = targetSpeed + difference;
                change = chaser->acceleration * D_80190068;
                if (speed - chaser->speed > change) {
                    chaser->speed += change;
                } else {
                    chaser->speed = speed;
                }
                if (speed - chaser->speed < -change) {
                    chaser->speed -= change;
                } else {
                    chaser->speed = speed;
                }
                if (chaser->options & CHASER_SMOOTH) {
                    if (targetSpeed <= minTargetSpeed || chaser->target == 0 || !(chaser->target->radius > 0)) {
                        chaser->pose = pose;
                        chaser->pose.angles[2] += idleRollRate * D_80190068;
                        func_80010B54(chaser->matrix, &chaser->pose);
                        return;
                    }
                    IDENTITY(smooth);
                    SUBTRACT3(forwardChange, direction, own[1]);
                    SCALE3(part, forwardChange, forwardBlend);
                    TRAIN_ADD3(smooth[1], own[1], part);
                    vec3Normalize(smooth[1]);
                    SUBTRACT3(sideChange, target[0], own[0]);
                    SCALE3(part, sideChange, sideBlend);
                    TRAIN_ADD3(smooth[0], own[0], part);
                    vec3Cross(smooth[2], smooth[0], smooth[1]);
                    vec3Cross(smooth[0], smooth[1], smooth[2]);
                    vec3Normalize(smooth[2]);
                    vec3Normalize(smooth[0]);
                    func_800105F8(smooth, &next);
                } else {
                    next.angles[1] = asinDegrees(direction[2]);
                    if (chaser->options & CHASER_LEVEL) {
                        next.angles[2] = 0.0f;
                    } else {
                        next.angles[2] = goal.angles[2];
                    }
                    if (direction[1] < 0.0001 && direction[1] > -0.0001) {
                        if (direction[0] < -0.0001) {
                            next.angles[0] = 90.0f;
                        } else if (direction[0] > 0.0001) {
                            next.angles[0] = -90.0f;
                        } else {
                            next.angles[0] = 0.0f;
                        }
                    } else {
                        next.angles[0] = atan2Degrees(-direction[0], direction[1]);
                    }
                    for (i = 0; i < 3; i++) {
                        turn[i] = next.angles[i] - pose.angles[i];
                        if (turn[i] > 180.0f) {
                            turn[i] -= 360.0f;
                        }
                        if (turn[i] < -180.0f) {
                            turn[i] += 360.0f;
                        }
                        if (i == 2) {
                            turn[i] *= rollResponse;
                        } else {
                            turn[i] *= turnResponse;
                        }
                    }
                    for (i = 0; i < 3; i++) {
                        chaser->turnSpeed[i] = turn[i];
                        next.angles[i] = pose.angles[i] + chaser->turnSpeed[i] * D_80190068;
                    }
                }
                next.position[0] = 0.0f;
                next.position[1] = 0.0f;
                next.position[2] = 0.0f;
                func_80010B54(chaser->matrix, &next);
                mat4GetRow3(chaser->matrix, 1, forward);
                vec3AddScaled(place, pose.position, chaser->speed * D_80190068, forward);
                mat4SetRow3(chaser->matrix, 3, place);
            }
        }
    }
}

void func_800A2CA4(Chaser *chaser) {
    if (chaser->node != 0) {
        func_80011378(chaser->node, chaser->matrix);
    }
}

void func_800A2CD4(Chaser *chaser, VectorMessage *message, FloatMessage *sameMessage) {
    switch (message->kind) {
        case 'jXYZ':
            COPY3(chaser->pose.position, sameMessage->values);
            func_80010B54(chaser->matrix, &chaser->pose);
            if (chaser->target != 0) {
                COPY3(chaser->goal, chaser->target->matrix[3]);
            }
            break;
        case 'jHPR':
            COPY3(chaser->pose.angles, sameMessage->values);
            func_80010B54(chaser->matrix, &chaser->pose);
            if (chaser->target != 0) {
                COPY3(chaser->goal, chaser->target->matrix[3]);
            }
            break;
        case 'Lock':
            chaser->options |= CHASER_LOCKED;
            D_800E3260 = sameMessage->values[0];
            break;
        case 'dist':
            chaser->distance = sameMessage->values[0];
            break;
        case 'offs':
            COPY3(chaser->offset, message->vector);
            break;
        case 'SKIP':
            chaser->pose.position[0] += sameMessage->values[0];
            chaser->matrix[3][0] += sameMessage->values[0];
            chaser->goal[0] += sameMessage->values[0];
            break;
    }
}
