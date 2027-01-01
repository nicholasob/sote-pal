#include "actor_message.h"
#include "camera.h"
#include "message_kinds.h"
#include "shot.h"

/*
 * Drawing the shots, actors of the kind 'Blst', and their messages.
 *
 * guess: file name. Shot drawing and its message handler precede four bytes of padding.
 */

/* MESSAGE_SHIFT. The others read the word at 0x04, see MoveMessage */
typedef struct ShiftMessage {
    int kind;
    int unk4;
    float offset;               /* 0x08 */
} ShiftMessage;

/* Updates a shot's scene node matrix, hiding unused or unseen shots. */
void shotDraw(Shot *shot)
{
    Mat4 matrix;
    Node *node = shot->node;

    if (node == 0) {
        return;
    }
    if (!(shot->flags & SHOT_IN_USE) || SHOT_KIND(shot->flags) == SHOT_UNSEEN) {
        HIDE_NODE(node);
        return;
    }
    SHOW_NODE(node);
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
    matrix[3][0] += shot->shiftX;
    vec4Scale(matrix[1], shot->length, shot->matrix[1]);
    SUBTRACT3(matrix[3], matrix[3], gViewOrigin);
    nodeSetMatrix(shot->node, matrix);
}

/* Handles MESSAGE_SHIFT X offsets and MESSAGE_CHANGE_AREA teleport steps for a shot. */
void shotReceive(Shot *shot, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case MESSAGE_SHIFT:
        shot->shiftX = ((ShiftMessage *)sameMessage)->offset;
        break;
    case MESSAGE_CHANGE_AREA:
        if (shot->flags & SHOT_IN_USE) {
            ADD3(shot->pose.position, shot->pose.position, ((MoveMessage *)sameMessage)->step);
            ADD3(shot->matrix[3], shot->matrix[3], ((MoveMessage *)sameMessage)->step);
            ADD3(shot->ray.origin, shot->ray.origin, ((MoveMessage *)sameMessage)->step);
            if (((MoveMessage *)message)->area == 0) {
                shot->areas = 0;
            } else {
                shot->areas = areaGetItem(((MoveMessage *)message)->area, ITEM_NEIGHBORS);
            }
        }
        break;
    }
}
