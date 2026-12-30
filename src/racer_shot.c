#include "racer_move.h"
#include "racer_math.h"

/* guess: file name. Shot drawing and its message handler precede four bytes of padding. */

extern Vec3 D_80112D00;         /* subtracted from the position in every view */

typedef struct MoveMessage {
    int kind;
    Vec3 step;                  /* 0x04 */
    Area *area;                 /* 0x10 */
} MoveMessage;

typedef struct SkipMessage {
    int kind;
    int unk4;
    float offset;               /* 0x08 */
} SkipMessage;

#define ADD3(out, a, b) \
    (out)[0] = (a)[0] + (b)[0]; \
    (out)[1] = (a)[1] + (b)[1]; \
    (out)[2] = (a)[2] + (b)[2];

#define SUBTRACT3(out, a, b) \
    (out)[0] = (a)[0] - (b)[0]; \
    (out)[1] = (a)[1] - (b)[1]; \
    (out)[2] = (a)[2] - (b)[2];

void func_80034390(Shot *shot)
{
    Mat4 matrix;
    Node *node = shot->node;

    if (node == 0) {
        return;
    }
    if (!(shot->flags & SHOT_IN_USE) || SHOT_KIND(shot->flags) == SHOT_UNK3) {
        func_8001193C(node, 0, 0, 0, 0);
        return;
    }
    func_8001193C(node, 0, 0xFFFF, 0, 0);
    matrix[0][0] = shot->matrix[0][0];
    matrix[0][1] = shot->matrix[0][1];
    matrix[0][2] = shot->matrix[0][2];
    matrix[0][3] = shot->matrix[0][3];
    matrix[2][0] = shot->matrix[2][0];
    matrix[2][1] = shot->matrix[2][1];
    matrix[2][2] = shot->matrix[2][2];
    matrix[2][3] = shot->matrix[2][3];
    matrix[3][0] = shot->matrix[3][0];
    matrix[3][1] = shot->matrix[3][1];
    matrix[3][2] = shot->matrix[3][2];
    matrix[3][3] = shot->matrix[3][3];
    matrix[3][0] += shot->unkB4;
    vec4Scale(matrix[1], shot->length, shot->matrix[1]);
    SUBTRACT3(matrix[3], matrix[3], D_80112D00)
    func_80011378(shot->node, matrix);
}

void func_800344D4(Shot *shot, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case 'SKIP':
        shot->unkB4 = ((SkipMessage *)sameMessage)->offset;
        break;
    case 'TPrt':
        if (shot->flags & SHOT_IN_USE) {
            ADD3(shot->pose.position, shot->pose.position, ((MoveMessage *)sameMessage)->step)
            ADD3(shot->matrix[3], shot->matrix[3], ((MoveMessage *)sameMessage)->step)
            ADD3(shot->ray.origin, shot->ray.origin, ((MoveMessage *)sameMessage)->step)
            if (((MoveMessage *)message)->area == 0) {
                shot->areas = 0;
            } else {
                shot->areas = func_80019038(((MoveMessage *)message)->area, ITEM_NEIGHBORS);
            }
        }
        break;
    }
}
