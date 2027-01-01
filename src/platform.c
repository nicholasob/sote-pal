#include "area.h"
#include "frame_time.h"

/*
 * The actors of the kind 'Plat', platforms that go round one fixed course without end. No level has a real one,
 * only an empty record: the platforms of the game are movers, see mover.h.
 */

/* Platform.step, the parts of the course */
#define STEP_OUT 0
#define STEP_UP 1
#define STEP_ACROSS 2
#define STEP_BACK 3
#define STEP_HOME 4

typedef struct Platform {
    char unk0[0x20];            /* kind, id and flags as in Actor */
    Mat4 matrix;                /* 0x20 */
    int unk60;
    Area *area;                 /* 0x64 */
    Vec3 position;              /* 0x68 */
    int unk74;
    Vec3 velocity;              /* 0x78 */
    unsigned short step;        /* 0x84, STEP_* */
} Platform;

/* guess: no arguments. Even an unused Actor * changes the return delay slot. */
void platformUpdate(void)
{
}

/* Moves a platform on. At the end of each part it gets the velocity of the next one. */
void platformUpdateLate(Platform *platform)
{
    vec3AddScaled(platform->position, platform->position, gFrameSeconds, platform->velocity);
    switch (platform->step) {
    case STEP_OUT:
        if (platform->position[1] < -10.0f) {
            platform->velocity[0] = 0.0f;
            platform->velocity[1] = -2.0f;
            platform->velocity[2] = 2.0f;
            platform->step = STEP_UP;
        }
        break;
    case STEP_UP:
        if (platform->position[2] > 47.0f) {
            platform->velocity[0] = 4.0f;
            platform->velocity[1] = 2.0f;
            platform->velocity[2] = 0.0f;
            platform->step = STEP_ACROSS;
        }
        break;
    case STEP_ACROSS:
        if (platform->position[0] > 30.0f) {
            platform->velocity[0] = -platform->position[0] / 5.0f;
            platform->velocity[1] = -platform->position[1] / 5.0f;
            platform->velocity[2] = 0.0f;
            platform->step = STEP_BACK;
        }
        break;
    case STEP_BACK:
        if (platform->position[0] < 0.0f) {
            platform->velocity[0] = -platform->position[0] * 0.125f;
            platform->velocity[1] = -platform->position[1] * 0.125f;
            platform->velocity[2] = -platform->position[2] * 0.125f;
            platform->step = STEP_HOME;
        }
        break;
    case STEP_HOME:
        if (platform->position[2] < 0.0f) {
            platform->velocity[0] = 0.0f;
            platform->velocity[1] = -4.0f;
            platform->velocity[2] = 0.0f;
            platform->step = STEP_OUT;
        }
        break;
    default:
        platform->step = STEP_OUT;
        break;
    }
    platform->matrix[3][0] = platform->position[0];
    platform->matrix[3][1] = platform->position[1];
    platform->matrix[3][2] = platform->position[2];
}

void platformDraw(Platform *platform)
{
    Node *node;

    if (platform->area != 0) {
        node = areaGetItem(platform->area, ITEM_PLATFORM);
        if (node != 0) {
            nodeSetMatrix(node, platform->matrix);
        }
    }
}

void platformReceive(Platform *platform, void *message, void *sameMessage)
{
}
