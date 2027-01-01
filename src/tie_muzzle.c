#include "tie_flight.h"

/*
 * The place in a fighter from which it shoots.
 *
 * guess: the file name. This is a separate fragment because neither stretch of unused data around the live vector
 * has been identified.
 */

/* From where all of them shoot. An X-wing moves it to one of its four guns, and there it stays for the others. */
Vec3 gTieFighterMuzzleOffset = { 0.0f, 0.0f, -1.0f };
