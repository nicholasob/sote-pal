#include "actor.h"
#include "frame_time.h"
#include "transform.h"

/* The turning field of asteroids, 'AstF'. */

/* An object that turns and shows only the parts on the side of the viewer. */
typedef struct AsteroidField {
    char unk0[8];
    Node *node;                 /* 0x08 */
    float angle;                /* 0x0C, degrees */
    Node *parts[8];             /* 0x10 */
    float (*view)[4];           /* 0x30, ShipTurret.matrix */
    int sector;                 /* 0x34, 0 to 7 */
} AsteroidField;

/* The part for each eighth of the circle (indexed by AsteroidField.sector, 0..7). */
int gAsteroidFieldSectors[8] = { 7, 2, 0, 1, 5, 4, 6, 3 };

/* Finds the eighth of the circle around the origin in which x and y of the view lie. */
void asteroidFieldUpdate(AsteroidField *field)
{
    float x;
    float y;
    float sum;
    int sector;

    x = field->view[3][0];
    y = field->view[3][1];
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
    field->sector = sector;
}

/* Turns the field by 20 degrees a second. */
void asteroidFieldUpdateLate(AsteroidField *field)
{
    field->angle += gFrameSeconds * 20.0;
    if (field->angle > 360.0f) {
        field->angle -= 360.0f;
    }
}

/* Shows the three of the eight parts that lie on the side of the viewer, and turns the field. */
void asteroidFieldDraw(AsteroidField *field)
{
    int index;
    Mat4 matrix;
    for (index = 0; index < 8; index++) {
        if (field->parts[index]) {
            HIDE_NODE(field->parts[index]);
        }
    }
    index = gAsteroidFieldSectors[field->sector] + (382.5f - field->angle) / 45.0f;
    index %= 8;
    if (field->parts[index]) {
        SHOW_NODE(field->parts[index]);
    }
    index++;
    index %= 8;
    if (field->parts[index]) {
        SHOW_NODE(field->parts[index]);
    }
    index++;
    index %= 8;
    if (field->parts[index]) {
        SHOW_NODE(field->parts[index]);
    }
    mat4FromAngles(matrix, field->angle, 0.0f, 0.0f);
    if (field->node) {
        nodeSetMatrix(field->node, matrix);
    }
}

/* The field takes no messages. */
void asteroidFieldReceive(Actor *actor, void *message, void *sameMessage)
{
}
