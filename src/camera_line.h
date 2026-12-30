#ifndef SOTE_CAMERA_LINE_H
#define SOTE_CAMERA_LINE_H

#include "vector.h"

/*
 * guess: the trace between the player and the near camera. On the train
 * the offset gives a point just behind the rider and the trace uses
 * separate endpoints. On foot the eyes and desired place are already
 * available, so only the offset from the eyes is needed here.
 */
typedef struct CameraLine {
    Vec3 offset;
    Vec3 end;
    Vec3 start;
} CameraLine;

#endif
