#include "actor.h"
#include "transform.h"
#include "motion.h"

/* guess: all names. */

typedef struct View {
    char unk0[0x30];
    float x;                    /* 0x30 */
    float y;                    /* 0x34 */
} View;

/* An object that turns and shows only the parts on the side of the viewer. */
typedef struct Turntable {
    char unk0[8];
    Node *node;                 /* 0x08 */
    float angle;                /* 0x0C, degrees */
    Node *parts[8];             /* 0x10 */
    View *view;                 /* 0x30 */
    int sector;                 /* 0x34, 0 to 7 */
} Turntable;

/* The part for each eighth of the circle (indexed by Turntable.sector, 0..7). */
int D_800DDE80[8] = { 7, 2, 0, 1, 5, 4, 6, 3 };

/* Finds the eighth of the circle in which the view direction lies. */
void func_80028F80(Turntable *table)
{
    float x;
    float y;
    float sum;
    int sector;

    x = table->view->x;
    y = table->view->y;
    sum = x + y;
    sector = 0;
    if (x < 0.0f) {
        sector += 1;
    }
    if (y < 0.0f) {
        sector += 6;
    }
    if (sum < 0.0f) {
        sector -= 2;
    }
    if (x < y) {
        sector += 2;
    }
    table->sector = sector;
}

void func_80028FEC(Turntable *table)
{
    table->angle += D_80190068 * 20.0;
    if (table->angle > 360.0f) {
        table->angle -= 360.0f;
    }
}

/* Shows three of the eight parts. */
void func_80029044(Turntable *table)
{
    int index;
    Mat4 matrix;
    for (index = 0; index < 8; index++) {
        if (table->parts[index]) {
            func_8001193C(table->parts[index], 0, 0, 0, 0);
        }
    }
    index = D_800DDE80[table->sector] + (382.5f - table->angle) / 45.0f;
    index %= 8;
    if (table->parts[index]) {
        func_8001193C(table->parts[index], 0, 0xFFFF, 0, 0);
    }
    index++;
    index %= 8;
    if (table->parts[index]) {
        func_8001193C(table->parts[index], 0, 0xFFFF, 0, 0);
    }
    index++;
    index %= 8;
    if (table->parts[index]) {
        func_8001193C(table->parts[index], 0, 0xFFFF, 0, 0);
    }
    func_80010AF8(matrix, table->angle, 0.0f, 0.0f);
    if (table->node) {
        func_80011378(table->node, matrix);
    }
}

void func_800291F0(Actor *actor, void *message, void *sameMessage)
{
}
