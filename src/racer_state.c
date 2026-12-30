#include "racer_state.h"

/* guess: D_800DDEA8..D_800DE000 originally shared a file with bike.c and
 * racer_move.c. They form a separate data unit because 60 unreferenced
 * bytes of unmapped data at 0x800DE004..0x800DE03F separate D_800DE000 from
 * D_800DE040, and 8 zero bytes at 0x800DDEA0 precede D_800DDEA8. */
float D_800DDEA8 = 0.0f;        /* time left of the flash after a crash */
float D_800DDEAC = 0.0f;        /* time left of a second kind of flash */
int D_800DDEB0 = 0;             /* message on the screen */
float D_800DDEB4 = 0.0f;        /* time left until the next message */
short D_800DDEB8 = 0;           /* guess: frames without acceleration */
short D_800DDEBC = 0;           /* guess: frames without braking */
float D_800DDEC0 = 0.0f;
float D_800DDEC4 = 0.0f;        /* guess: steering, -1 to 1 */
float D_800DDEC8 = 0.0f;
float D_800DDECC = 0.0f;        /* raises the pitch of the engine */
int D_800DDED0 = 0;             /* guess: steering held at a limit */
int D_800DDED4 = 0;             /* the gang has arrived */
float D_800DDED8 = 3.5f;        /* guess: clip of the rider to blend from */
float D_800DDEDC = 4.0f;        /* and to */
float D_800DDEE0 = 0.0f;        /* and how far */
float D_800DDEE4[2] = { 0.0f, 0.0f }; /* phases, in turns */
float D_800DDEEC = 0.0f;        /* guess: smoothed turn and previous value */
float D_800DDEF0 = 0.0f;
float D_800DDEF4 = 0.0f;        /* sideways offset and previous value */
float D_800DDEF8 = 0.0f;
float D_800DDEFC = 0.0f;        /* guess: smoothed bank and previous value */
float D_800DDF00 = 0.0f;
float D_800DDF04 = 0.0f;
float D_800DDF08 = 0.0f;
float D_800DDF0C = 0.0f;        /* time since arrival */

/* Places where the player can start again; ends at position[2] < -100.0f. */
Pose D_800DDF10[10] = {
    { { -827.0f, -438.0f, 2.0f }, { 180.0f, 0.0f, 0.0f } },
    { { -405.0f, 140.0f, 2.0f }, { 180.0f, 0.0f, 0.0f } },
    { { -43.0f, 72.0f, 2.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 463.0f, -202.0f, 2.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 850.0f, 95.0f, 2.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 1497.0f, -200.0f, 2.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 1298.0f, 197.0f, 2.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 1690.0f, 720.0f, 14.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 1698.0f, -44.0f, 4.0f }, { 180.0f, 0.0f, 0.0f } },
    { { -1000.0f, -1000.0f, -1000.0f }, { 0.0f, 0.0f, 0.0f } },
};

short D_800DE000 = 0;           /* restart place in use */
