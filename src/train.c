#include "actor_lists.h"
#include "camera.h"
#include "frame_time.h"
#include "level_state.h"
#include "message_kinds.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "train.h"
#include "transform.h"

/* Train cars and the actors riding on them. */

/* The shapes of the cars are ten times as large as the level. */
#define HULL_SCALE 10.0f
#define NOTHING_HIT 200000.0f
#define SPEED_CHANGE_FRACTION 0.008f    /* part of the gap to goalSpeed closed in one update */

#define TRAIN(index) ((Train *)((char *)gTrains + (index) * sizeof(Train)))

#define NEGATE3(out, v) \
    (out)[0] = -(v)[0]; (out)[1] = -(v)[1]; (out)[2] = -(v)[2]

#define LAST_START { NO_CAR, { -1, -1, -1, -1 }, 0.0f, 0.0f, 0.0f, 0, 0.0f, NO_CAR, NO_CAR, 0, COUPLED_NONE }

/*
 * Where the cars stand and how they move after 'RSet', one list for each
 * checkpoint of the ride (0 to 8, gRailCheckpoint).
 * The records are taken in order, so the second one of car 0 in the list for start 8 counts.
 * car, points of the path, speed, t, length, branch, goal speed, next car, previous car, changes speed, coupling
 */
TrainStart gTrainStart0[] = {   /* start 0 */
    { 0, { 0, 1, 2, 3 }, 0.0f, 0.7f, 70.00751f, 0, 0.06f, NO_CAR, 1, 1, COUPLED_NONE },
    { 1, { 12, 13, 14, 15 }, 0.0f, 0.8f, 46.631985f, 0, 0.06f, 0, 2, 0, COUPLED_NONE },
    { 2, { 119, 120, 121, 122 }, 0.0f, 0.7f, 36.060493f, 0, 0.06f, 1, NO_CAR, 0, COUPLED_NONE },
    { 3, { 119, 120, 121, 122 }, 0.0f, 0.559763f, 37.025913f, 0, 0.06f, NO_CAR, 2, 0, COUPLED_TO_PREVIOUS },
    { 4, { 28, 29, 30, 31 }, 0.0f, 0.7f, 54.491035f, 0, 0.06f, 1, 5, 0, COUPLED_NONE },
    { 5, { 28, 29, 30, 31 }, 0.0f, 0.887892f, 52.42968f, 0, 0.06f, 4, 6, 0, COUPLED_TO_NEXT },
    { 6, { 114, 115, 116, 117 }, 0.0f, 0.9f, 69.74704f, 0, 0.06f, 5, 7, 0, COUPLED_NONE },
    { 7, { 115, 116, 117, 56 }, 0.0f, 0.045128f, 64.29199f, 0, 0.06f, 6, 8, 0, COUPLED_TO_NEXT },
    { 8, { 115, 116, 117, 56 }, 0.0f, 0.198112f, 61.64427f, 0, 0.06f, 7, 9, 0, COUPLED_TO_NEXT },
    { 9, { 115, 116, 117, 56 }, 0.0f, 0.353844f, 61.682293f, 0, 0.06f, 8, 10, 0, COUPLED_TO_NEXT },
    { 10, { 70, 71, 72, 73 }, 0.0f, 0.7f, 47.235016f, 0, 0.06f, 9, 11, 0, COUPLED_NONE },
    { 11, { 70, 71, 72, 73 }, 0.0f, 0.910049f, 46.502594f, 0, 0.06f, 10, 12, 0, COUPLED_TO_NEXT },
    { 12, { 71, 72, 73, 74 }, 0.0f, 0.119549f, 46.14125f, 0, 0.06f, 11, 13, 0, COUPLED_TO_NEXT },
    { 13, { 71, 72, 73, 74 }, 0.0f, 0.330686f, 47.442505f, 0, 0.06f, 12, 14, 0, COUPLED_TO_NEXT },
    { 14, { 83, 84, 85, 86 }, 0.0f, 0.7f, 52.39334f, 0, 0.06f, 13, 16, 0, COUPLED_NONE },
    { 15, { 83, 84, 85, 86 }, 0.0f, 0.884086f, 53.61862f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 16, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, 14, 17, 0, COUPLED_TO_NEXT },
    { 17, { 99, 100, 101, 102 }, 0.0f, 0.906765f, 47.117393f, 0, 0.06f, 16, NO_CAR, 0, COUPLED_TO_NEXT },
    { 18, { 129, 130, 131, 132 }, 0.0f, 0.7f, 67.86189f, 0, 0.06f, NO_CAR, 5, 0, COUPLED_NONE },
    { 19, { 132, 133, 134, 135 }, 0.0f, 0.7f, 64.53046f, 0, 0.06f, 4, 20, 0, COUPLED_NONE },
    { 20, { 136, 137, 138, 139 }, 0.0f, 0.7f, 78.78191f, 0, 0.06f, 4, 21, 0, COUPLED_NONE },
    { 21, { 138, 139, 140, 141 }, 0.0f, 0.7f, 76.1267f, 0, 0.06f, 20, NO_CAR, 0, COUPLED_NONE },
    { 22, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, NO_CAR, 16, 0, COUPLED_TO_PREVIOUS },
    LAST_START
};

TrainStart gTrainStart1[] = {   /* start 1 */
    { 0, { 11, 12, 13, 14 }, 0.06f, 0.438625f, 52.609734f, 0, 0.06f, NO_CAR, 1, 0, COUPLED_NONE },
    { 1, { 12, 13, 14, 15 }, 0.0f, 0.8f, 46.631985f, 0, 0.06f, 0, 2, 0, COUPLED_NONE },
    { 2, { 119, 120, 121, 122 }, 0.0f, 0.7f, 36.060493f, 0, 0.06f, 1, NO_CAR, 0, COUPLED_NONE },
    { 3, { 119, 120, 121, 122 }, 0.0f, 0.559763f, 37.025913f, 0, 0.06f, NO_CAR, 2, 0, COUPLED_TO_PREVIOUS },
    { 4, { 28, 29, 30, 31 }, 0.0f, 0.7f, 54.491035f, 0, 0.06f, 1, 5, 0, COUPLED_NONE },
    { 5, { 28, 29, 30, 31 }, 0.0f, 0.887892f, 52.42968f, 0, 0.06f, 4, 6, 0, COUPLED_TO_NEXT },
    { 6, { 114, 115, 116, 117 }, 0.0f, 0.9f, 69.74704f, 0, 0.06f, 5, 7, 0, COUPLED_NONE },
    { 7, { 115, 116, 117, 56 }, 0.0f, 0.045128f, 64.29199f, 0, 0.06f, 6, 8, 0, COUPLED_TO_NEXT },
    { 8, { 115, 116, 117, 56 }, 0.0f, 0.198112f, 61.64427f, 0, 0.06f, 7, 9, 0, COUPLED_TO_NEXT },
    { 9, { 115, 116, 117, 56 }, 0.0f, 0.353844f, 61.682293f, 0, 0.06f, 8, 10, 0, COUPLED_TO_NEXT },
    { 10, { 70, 71, 72, 73 }, 0.0f, 0.7f, 47.235016f, 0, 0.06f, 9, 11, 0, COUPLED_NONE },
    { 11, { 70, 71, 72, 73 }, 0.0f, 0.910049f, 46.502594f, 0, 0.06f, 10, 12, 0, COUPLED_TO_NEXT },
    { 12, { 71, 72, 73, 74 }, 0.0f, 0.119549f, 46.14125f, 0, 0.06f, 11, 13, 0, COUPLED_TO_NEXT },
    { 13, { 71, 72, 73, 74 }, 0.0f, 0.330686f, 47.442505f, 0, 0.06f, 12, 14, 0, COUPLED_TO_NEXT },
    { 14, { 83, 84, 85, 86 }, 0.0f, 0.7f, 52.39334f, 0, 0.06f, 13, 16, 0, COUPLED_NONE },
    { 15, { 83, 84, 85, 86 }, 0.0f, 0.884087f, 53.61863f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 16, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628098f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 17, { 99, 100, 101, 102 }, 0.0f, 0.906765f, 47.117393f, 0, 0.06f, 16, 0, 0, COUPLED_TO_NEXT },
    { 18, { 129, 130, 131, 132 }, 0.0f, 0.7f, 67.86189f, 0, 0.06f, NO_CAR, 5, 0, COUPLED_NONE },
    { 19, { 132, 133, 134, 135 }, 0.0f, 0.7f, 64.53046f, 0, 0.06f, 4, 20, 0, COUPLED_NONE },
    { 20, { 136, 137, 138, 139 }, 0.0f, 0.7f, 78.78191f, 0, 0.06f, 4, 21, 0, COUPLED_NONE },
    { 21, { 138, 139, 140, 141 }, 0.0f, 0.7f, 76.1267f, 0, 0.06f, 20, NO_CAR, 0, COUPLED_NONE },
    { 22, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, NO_CAR, 16, 0, COUPLED_TO_PREVIOUS },
    LAST_START
};

TrainStart gTrainStart3[] = {   /* start 3 */
    { 0, { 18, 19, 20, 21 }, 0.0f, 0.239707f, 63.115425f, 0, 0.0f, NO_CAR, 1, 0, COUPLED_NONE },
    { 1, { 26, 27, 28, 29 }, 0.06f, 0.953216f, 51.55883f, 0, 0.06f, 0, 2, 0, COUPLED_NONE },
    { 2, { 123, 124, 125, 126 }, 0.059964f, 0.050352f, 51.886024f, 0, 0.06f, 1, NO_CAR, 0, COUPLED_TO_NEXT },
    { 3, { 122, 123, 124, 125 }, 0.059964f, 0.951177f, 51.552048f, 0, 0.06f, NO_CAR, 2, 0, COUPLED_TO_PREVIOUS },
    { 4, { 28, 29, 30, 31 }, 0.0f, 0.7f, 54.491035f, 0, 0.06f, 1, 5, 0, COUPLED_NONE },
    { 5, { 28, 29, 30, 31 }, 0.0f, 0.887892f, 52.42968f, 0, 0.06f, 4, 6, 0, COUPLED_TO_NEXT },
    { 6, { 114, 115, 116, 117 }, 0.0f, 0.9f, 69.74704f, 0, 0.06f, 5, 7, 0, COUPLED_NONE },
    { 7, { 115, 116, 117, 56 }, 0.0f, 0.045128f, 64.29199f, 0, 0.06f, 6, 8, 0, COUPLED_TO_NEXT },
    { 8, { 115, 116, 117, 56 }, 0.0f, 0.198112f, 61.64427f, 0, 0.06f, 7, 9, 0, COUPLED_TO_NEXT },
    { 9, { 115, 116, 117, 56 }, 0.0f, 0.353844f, 61.682293f, 0, 0.06f, 8, 10, 0, COUPLED_TO_NEXT },
    { 10, { 70, 71, 72, 73 }, 0.0f, 0.7f, 47.235016f, 0, 0.06f, 9, 11, 0, COUPLED_NONE },
    { 11, { 70, 71, 72, 73 }, 0.0f, 0.910049f, 46.502594f, 0, 0.06f, 10, 12, 0, COUPLED_TO_NEXT },
    { 12, { 71, 72, 73, 74 }, 0.0f, 0.119549f, 46.14125f, 0, 0.06f, 11, 13, 0, COUPLED_TO_NEXT },
    { 13, { 71, 72, 73, 74 }, 0.0f, 0.330686f, 47.442505f, 0, 0.06f, 12, 14, 0, COUPLED_TO_NEXT },
    { 14, { 83, 84, 85, 86 }, 0.0f, 0.7f, 52.39334f, 0, 0.06f, 13, 16, 0, COUPLED_NONE },
    { 15, { 83, 84, 85, 86 }, 0.0f, 0.884087f, 53.61863f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 16, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628098f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 17, { 99, 100, 101, 102 }, 0.0f, 0.906765f, 47.117393f, 0, 0.06f, 16, 0, 0, COUPLED_TO_NEXT },
    { 18, { 129, 130, 131, 132 }, 0.0f, 0.7f, 67.86189f, 0, 0.06f, NO_CAR, 5, 0, COUPLED_NONE },
    { 19, { 132, 133, 134, 135 }, 0.0f, 0.7f, 64.53046f, 0, 0.06f, 4, 20, 0, COUPLED_NONE },
    { 20, { 136, 137, 138, 139 }, 0.0f, 0.7f, 78.78191f, 0, 0.06f, 4, 21, 0, COUPLED_NONE },
    { 21, { 138, 139, 140, 141 }, 0.0f, 0.7f, 76.1267f, 0, 0.06f, 20, NO_CAR, 0, COUPLED_NONE },
    { 22, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, NO_CAR, 16, 0, COUPLED_TO_PREVIOUS },
    LAST_START
};

TrainStart gTrainStart6[] = {   /* start 6 */
    { 0, { 18, 19, 20, 21 }, 0.0f, 0.239707f, 63.115425f, 0, 0.0f, NO_CAR, 1, 0, COUPLED_NONE },
    { 1, { 53, 54, 55, 118 }, 0.06f, 0.900578f, 52.293182f, 0, 0.06f, 0, 2, 0, COUPLED_NONE },
    { 2, { 125, 126, 127, 128 }, 0.488454f, 1.0f, 52.380753f, 0, 0.06f, 1, NO_CAR, 0, COUPLED_TO_NEXT },
    { 3, { 125, 126, 127, 128 }, 0.471356f, 1.0f, 52.380753f, 0, 0.06f, NO_CAR, 2, 0, COUPLED_TO_PREVIOUS },
    { 4, { 54, 55, 118, 57 }, 0.060006f, 0.091582f, 52.941597f, 0, 0.06f, 1, 5, 0, COUPLED_TO_NEXT },
    { 5, { 54, 55, 118, 57 }, 0.060023f, 0.281154f, 52.9932f, 0, 0.06f, 4, 6, 0, COUPLED_TO_NEXT },
    { 6, { 116, 117, 56, 57 }, 0.063056f, 0.464468f, 51.990494f, 0, 0.06f, 5, 7, 0, COUPLED_TO_NEXT },
    { 7, { 116, 117, 56, 57 }, 0.063051f, 0.659013f, 49.741608f, 0, 0.06f, 6, 8, 0, COUPLED_TO_NEXT },
    { 8, { 116, 117, 56, 57 }, 0.06304f, 0.858239f, 48.041588f, 0, 0.06f, 7, 9, 0, COUPLED_TO_NEXT },
    { 9, { 117, 56, 57, 58 }, 0.063024f, 0.063847f, 46.902252f, 0, 0.06f, 8, 10, 0, COUPLED_TO_NEXT },
    { 10, { 70, 71, 72, 73 }, 0.0f, 0.7f, 47.235016f, 0, 0.06f, 9, 11, 0, COUPLED_NONE },
    { 11, { 70, 71, 72, 73 }, 0.0f, 0.910049f, 46.502594f, 0, 0.06f, 10, 12, 0, COUPLED_TO_NEXT },
    { 12, { 71, 72, 73, 74 }, 0.0f, 0.119549f, 46.14125f, 0, 0.06f, 11, 13, 0, COUPLED_TO_NEXT },
    { 13, { 71, 72, 73, 74 }, 0.0f, 0.330686f, 47.442505f, 0, 0.06f, 12, 14, 0, COUPLED_TO_NEXT },
    { 14, { 83, 84, 85, 86 }, 0.0f, 0.7f, 52.39334f, 0, 0.06f, 13, 16, 0, COUPLED_NONE },
    { 15, { 83, 84, 85, 86 }, 0.0f, 0.884087f, 53.61863f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 16, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628098f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 17, { 99, 100, 101, 102 }, 0.0f, 0.906765f, 47.117393f, 0, 0.06f, 16, 0, 0, COUPLED_TO_NEXT },
    { 18, { 129, 130, 131, 132 }, 0.0f, 0.7f, 67.27132f, 0, 0.06f, NO_CAR, 1, 0, COUPLED_NONE },
    { 19, { 132, 133, 134, 135 }, 0.0f, 0.7f, 64.53046f, 0, 0.06f, 4, 20, 0, COUPLED_NONE },
    { 20, { 135, 136, 137, 138 }, 0.0f, 0.7f, 42.03486f, 0, 0.06f, 4, 21, 0, COUPLED_NONE },
    { 21, { 138, 139, 140, 141 }, 0.0f, 0.7f, 76.1267f, 0, 0.06f, 20, NO_CAR, 0, COUPLED_NONE },
    { 22, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, NO_CAR, 16, 0, COUPLED_TO_PREVIOUS },
    LAST_START
};

TrainStart gTrainStart7[] = {   /* start 7 */
    { 0, { 18, 19, 20, 21 }, 0.0f, 0.239707f, 63.115425f, 0, 0.0f, NO_CAR, 1, 0, COUPLED_NONE },
    { 1, { 58, 59, 60, 61 }, 0.0f, 0.278902f, 70.054924f, 0, 0.0f, 0, 2, 0, COUPLED_NONE },
    { 2, { 123, 124, 125, 126 }, 0.0f, 0.548307f, 53.138596f, 0, 0.06f, 1, NO_CAR, 0, COUPLED_TO_NEXT },
    { 3, { 123, 124, 125, 126 }, 0.0f, 0.451567f, 52.917267f, 0, 0.06f, NO_CAR, 2, 0, COUPLED_TO_PREVIOUS },
    { 4, { 58, 59, 60, 61 }, 0.0f, 0.419628f, 70.302864f, 0, 0.06f, 1, 5, 0, COUPLED_TO_NEXT },
    { 5, { 58, 59, 60, 61 }, 0.0f, 0.559716f, 68.45409f, 0, 0.06f, 4, 6, 0, COUPLED_TO_NEXT },
    { 6, { 64, 65, 66, 67 }, 0.0f, 0.684345f, 53.21753f, 0, 0.0f, 5, 7, 0, COUPLED_NONE },
    { 7, { 66, 67, 68, 69 }, 0.0f, 0.931467f, 48.096096f, 0, 0.0f, 6, 8, 0, COUPLED_NONE },
    { 8, { 67, 68, 69, 70 }, 0.042137f, 0.685445f, 51.08233f, 0, 0.0f, 7, 9, 1, COUPLED_NONE },
    { 9, { 67, 68, 69, 70 }, 0.06f, 0.958484f, 49.108128f, 0, 0.06f, 8, 10, 0, COUPLED_NONE },
    { 10, { 68, 69, 70, 71 }, -0.077119f, 0.938334f, 51.590897f, 0, 0.06f, 9, 11, 0, COUPLED_TO_NEXT },
    { 11, { 69, 70, 71, 72 }, -0.077163f, 0.133011f, 50.106506f, 0, 0.06f, 10, 12, 0, COUPLED_TO_NEXT },
    { 12, { 69, 70, 71, 72 }, -0.077148f, 0.330898f, 49.693947f, 0, 0.06f, 11, 13, 0, COUPLED_TO_NEXT },
    { 13, { 69, 70, 71, 72 }, -0.077144f, 0.530995f, 49.001247f, 0, 0.06f, 12, 14, 0, COUPLED_TO_NEXT },
    { 14, { 83, 84, 85, 86 }, 0.0f, 0.7f, 52.39334f, 0, 0.06f, 13, 16, 0, COUPLED_NONE },
    { 15, { 83, 84, 85, 86 }, 0.0f, 0.884087f, 53.61863f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 16, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628098f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 17, { 99, 100, 101, 102 }, 0.0f, 0.906765f, 47.117393f, 0, 0.06f, 16, 0, 0, COUPLED_TO_NEXT },
    { 18, { 129, 130, 131, 132 }, 0.0f, 0.7f, 67.27132f, 0, 0.06f, NO_CAR, 1, 0, COUPLED_NONE },
    { 19, { 132, 133, 134, 135 }, 0.0f, 0.7f, 64.53046f, 0, 0.06f, 4, 20, 0, COUPLED_NONE },
    { 20, { 135, 136, 137, 138 }, 0.0f, 0.7f, 42.03486f, 0, 0.06f, 4, 21, 0, COUPLED_NONE },
    { 21, { 138, 139, 140, 141 }, 0.0f, 0.7f, 76.1267f, 0, 0.06f, 20, NO_CAR, 0, COUPLED_NONE },
    { 22, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, NO_CAR, 16, 0, COUPLED_TO_PREVIOUS },
    LAST_START
};

TrainStart gTrainStart8[] = {   /* start 8 */
    { 0, { 18, 19, 20, 21 }, 0.0f, 0.239707f, 63.115425f, 0, 0.0f, NO_CAR, 1, 0, COUPLED_NONE },
    { 0, { 41, 42, 43, 44 }, 0.06f, 0.472191f, 84.63299f, 0, 0.06f, NO_CAR, NO_CAR, 0, COUPLED_NONE },
    { 1, { 58, 59, 60, 61 }, 0.0f, 0.278902f, 70.054924f, 0, 0.0f, 0, 2, 0, COUPLED_NONE },
    { 2, { 123, 124, 125, 126 }, 0.0f, 0.548307f, 53.138596f, 0, 0.06f, 1, NO_CAR, 0, COUPLED_TO_NEXT },
    { 3, { 123, 124, 125, 126 }, 0.0f, 0.451567f, 52.917267f, 0, 0.06f, NO_CAR, 2, 0, COUPLED_TO_PREVIOUS },
    { 4, { 58, 59, 60, 61 }, 0.0f, 0.419628f, 70.302864f, 0, 0.06f, 1, 5, 0, COUPLED_TO_NEXT },
    { 5, { 58, 59, 60, 61 }, 0.0f, 0.559716f, 68.45409f, 0, 0.06f, 4, 6, 0, COUPLED_TO_NEXT },
    { 6, { 64, 65, 66, 67 }, 0.0f, 0.684345f, 53.21753f, 0, 0.0f, 5, 7, 0, COUPLED_NONE },
    { 7, { 66, 67, 68, 69 }, 0.0f, 0.931467f, 48.096096f, 0, 0.0f, 6, 8, 0, COUPLED_NONE },
    { 8, { 68, 69, 70, 71 }, 0.0f, 0.747476f, 53.52417f, 0, 0.0f, 7, 9, 0, COUPLED_NONE },
    { 9, { 73, 74, 75, 76 }, 0.0f, 0.009812f, 51.43338f, 0, 0.0f, 8, 10, 0, COUPLED_NONE },
    { 10, { 77, 78, 79, 80 }, 0.022076f, 0.890425f, 89.07714f, 0, 0.0f, 9, 11, 1, COUPLED_NONE },
    { 11, { 80, 81, 82, 83 }, 0.06f, 0.227753f, 49.911644f, 0, 0.0f, 10, 12, 1, COUPLED_NONE },
    { 12, { 80, 81, 82, 83 }, 0.055481f, 0.383214f, 50.49785f, 0, 0.05f, 11, 13, 1, COUPLED_NONE },
    { 13, { 80, 81, 82, 83 }, 0.055452f, 0.578279f, 50.928234f, 0, 0.06f, 12, 14, 0, COUPLED_TO_NEXT },
    { 14, { 83, 84, 85, 86 }, 0.0f, 0.7f, 52.39334f, 0, 0.06f, 13, 16, 0, COUPLED_NONE },
    { 15, { 83, 84, 85, 86 }, 0.0f, 0.884087f, 53.61863f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 16, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628098f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 17, { 99, 100, 101, 102 }, 0.0f, 0.906765f, 47.117393f, 0, 0.06f, 16, 0, 0, COUPLED_TO_NEXT },
    { 18, { 129, 130, 131, 132 }, 0.0f, 0.7f, 67.27132f, 0, 0.06f, NO_CAR, 1, 0, COUPLED_NONE },
    { 19, { 132, 133, 134, 135 }, 0.0f, 0.7f, 64.53046f, 0, 0.06f, 4, 20, 0, COUPLED_NONE },
    { 20, { 135, 136, 137, 138 }, 0.0f, 0.7f, 42.03486f, 0, 0.06f, 4, 21, 0, COUPLED_NONE },
    { 21, { 138, 139, 140, 141 }, 0.0f, 0.7f, 76.1267f, 0, 0.06f, 20, NO_CAR, 0, COUPLED_NONE },
    { 22, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, NO_CAR, 16, 0, COUPLED_TO_PREVIOUS },
    LAST_START
};

TrainStart gTrainStart2[] = {   /* start 2 */
    { 0, { 19, 20, 21, 22 }, 0.01233f, 0.692392f, 69.396095f, 0, 0.0f, NO_CAR, 1, 1, COUPLED_NONE },
    { 1, { 22, 23, 24, 25 }, 0.06f, 0.68349f, 37.26126f, 0, 0.06f, 0, 2, 0, COUPLED_NONE },
    { 2, { 119, 120, 121, 122 }, 0.024444f, 0.050031f, 37.002182f, 0, 0.06f, 1, NO_CAR, 0, COUPLED_TO_NEXT },
    { 3, { 119, 120, 121, 122 }, 0.012929f, 0.009051f, 36.876534f, 0, 0.06f, NO_CAR, 2, 0, COUPLED_TO_PREVIOUS },
    { 4, { 28, 29, 30, 31 }, 0.0f, 0.7f, 54.491035f, 0, 0.06f, 1, 5, 0, COUPLED_NONE },
    { 5, { 28, 29, 30, 31 }, 0.0f, 0.88175f, 52.510384f, 0, 0.06f, 4, 6, 0, COUPLED_TO_NEXT },
    { 6, { 114, 115, 116, 117 }, 0.0f, 0.9f, 69.74704f, 0, 0.06f, 5, 7, 0, COUPLED_NONE },
    { 7, { 115, 116, 117, 56 }, 0.0f, 0.043768f, 64.3331f, 0, 0.06f, 6, 8, 0, COUPLED_TO_NEXT },
    { 8, { 115, 116, 117, 56 }, 0.0f, 0.196304f, 61.656227f, 0, 0.06f, 7, 9, 0, COUPLED_TO_NEXT },
    { 9, { 115, 116, 117, 56 }, 0.0f, 0.353008f, 61.678192f, 0, 0.06f, 8, 10, 0, COUPLED_TO_NEXT },
    { 10, { 70, 71, 72, 73 }, 0.0f, 0.7f, 47.235016f, 0, 0.06f, 9, 11, 0, COUPLED_NONE },
    { 11, { 70, 71, 72, 73 }, 0.0f, 0.906663f, 46.51618f, 0, 0.06f, 10, 12, 0, COUPLED_TO_NEXT },
    { 12, { 71, 72, 73, 74 }, 0.0f, 0.116139f, 46.13128f, 0, 0.06f, 11, 13, 0, COUPLED_TO_NEXT },
    { 13, { 71, 72, 73, 74 }, 0.0f, 0.323964f, 47.388443f, 0, 0.06f, 12, 14, 0, COUPLED_TO_NEXT },
    { 14, { 83, 84, 85, 86 }, 0.0f, 0.7f, 52.39334f, 0, 0.06f, 13, 16, 0, COUPLED_NONE },
    { 15, { 83, 84, 85, 86 }, 0.0f, 0.884087f, 53.618618f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 16, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.62808f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 17, { 99, 100, 101, 102 }, 0.0f, 0.906765f, 47.117397f, 0, 0.06f, 16, 0, 0, COUPLED_TO_NEXT },
    { 18, { 129, 130, 131, 132 }, 0.0f, 0.7f, 67.86189f, 0, 0.06f, NO_CAR, 5, 0, COUPLED_NONE },
    { 19, { 132, 133, 134, 135 }, 0.0f, 0.7f, 64.53046f, 0, 0.06f, 4, 20, 0, COUPLED_NONE },
    { 20, { 136, 137, 138, 139 }, 0.0f, 0.7f, 78.78191f, 0, 0.06f, 4, 21, 0, COUPLED_NONE },
    { 21, { 138, 139, 140, 141 }, 0.0f, 0.7f, 76.1267f, 0, 0.06f, 20, NO_CAR, 0, COUPLED_NONE },
    { 22, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, NO_CAR, 16, 0, COUPLED_TO_PREVIOUS },
    LAST_START
};

TrainStart gTrainStart4[] = {   /* start 4 */
    { 0, { 26, 27, 28, 29 }, 0.056903f, 0.694356f, 50.790245f, 0, 0.06f, NO_CAR, 1, 1, COUPLED_NONE },
    { 1, { 36, 37, 38, 39 }, 0.06f, 0.8364f, 61.867332f, 0, 0.06f, 0, 2, 0, COUPLED_NONE },
    { 2, { 125, 126, 127, 128 }, 0.044925f, 1.0f, 52.380753f, 0, 0.06f, 1, NO_CAR, 0, COUPLED_TO_NEXT },
    { 3, { 125, 126, 127, 128 }, 0.028365f, 1.0f, 52.380753f, 0, 0.06f, NO_CAR, 2, 0, COUPLED_TO_PREVIOUS },
    { 4, { 36, 37, 38, 39 }, 0.060074f, 0.995651f, 60.016415f, 0, 0.06f, 1, 5, 0, COUPLED_TO_NEXT },
    { 5, { 37, 38, 39, 40 }, 0.060118f, 0.160401f, 58.106358f, 0, 0.06f, 4, 6, 0, COUPLED_TO_NEXT },
    { 6, { 114, 115, 116, 117 }, 0.0f, 0.9f, 69.74704f, 0, 0.06f, 5, 7, 0, COUPLED_NONE },
    { 7, { 115, 116, 117, 56 }, 0.0f, 0.043768f, 64.333115f, 0, 0.06f, 6, 8, 0, COUPLED_TO_NEXT },
    { 8, { 115, 116, 117, 56 }, 0.0f, 0.196304f, 61.656254f, 0, 0.06f, 7, 9, 0, COUPLED_TO_NEXT },
    { 9, { 115, 116, 117, 56 }, 0.0f, 0.353008f, 61.678185f, 0, 0.06f, 8, 10, 0, COUPLED_TO_NEXT },
    { 10, { 70, 71, 72, 73 }, 0.0f, 0.7f, 47.235016f, 0, 0.06f, 9, 11, 0, COUPLED_NONE },
    { 11, { 70, 71, 72, 73 }, 0.0f, 0.906663f, 46.516197f, 0, 0.06f, 10, 12, 0, COUPLED_TO_NEXT },
    { 12, { 71, 72, 73, 74 }, 0.0f, 0.116139f, 46.131294f, 0, 0.06f, 11, 13, 0, COUPLED_TO_NEXT },
    { 13, { 71, 72, 73, 74 }, 0.0f, 0.323964f, 47.388443f, 0, 0.06f, 12, 14, 0, COUPLED_TO_NEXT },
    { 14, { 83, 84, 85, 86 }, 0.0f, 0.7f, 52.39334f, 0, 0.06f, 13, 16, 0, COUPLED_NONE },
    { 15, { 83, 84, 85, 86 }, 0.0f, 0.884087f, 53.61863f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 16, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628086f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 17, { 99, 100, 101, 102 }, 0.0f, 0.906765f, 47.117397f, 0, 0.06f, 16, 0, 0, COUPLED_TO_NEXT },
    { 18, { 132, 133, 134, 135 }, 0.059954f, 0.984745f, 61.52945f, 0, 0.06f, NO_CAR, 5, 0, COUPLED_TO_PREVIOUS },
    { 19, { 133, 134, 135, 136 }, 0.057829f, 0.157996f, 59.065155f, 0, 0.06f, 4, 20, 0, COUPLED_TO_NEXT },
    { 20, { 136, 137, 138, 139 }, 0.0f, 0.7f, 78.78191f, 0, 0.06f, 4, 21, 0, COUPLED_NONE },
    { 21, { 138, 139, 140, 141 }, 0.0f, 0.7f, 76.1267f, 0, 0.06f, 20, NO_CAR, 0, COUPLED_NONE },
    { 22, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, NO_CAR, 16, 0, COUPLED_TO_PREVIOUS },
    LAST_START
};

TrainStart gTrainStart5[] = {   /* start 5 */
    { 0, { 36, 37, 38, 39 }, 0.06f, 0.467556f, 63.517952f, 0, 0.06f, NO_CAR, 1, 0, COUPLED_NONE },
    { 1, { 46, 47, 48, 49 }, 0.06f, 0.175579f, 50.27272f, 0, 0.06f, 0, 2, 0, COUPLED_NONE },
    { 2, { 124, 125, 126, 127 }, 0.034539f, 0.465762f, 55.81113f, 0, 0.06f, 1, NO_CAR, 0, COUPLED_TO_NEXT },
    { 3, { 124, 125, 126, 127 }, 0.034533f, 0.376912f, 55.95233f, 0, 0.06f, NO_CAR, 2, 0, COUPLED_TO_PREVIOUS },
    { 4, { 46, 47, 48, 49 }, 0.059933f, 0.369636f, 50.3043f, 0, 0.06f, 1, 5, 0, COUPLED_TO_NEXT },
    { 5, { 46, 47, 48, 49 }, 0.05989f, 0.561977f, 51.059837f, 0, 0.06f, 4, 6, 0, COUPLED_TO_NEXT },
    { 6, { 114, 115, 116, 117 }, 0.0f, 0.9f, 69.74704f, 0, 0.06f, 5, 7, 0, COUPLED_NONE },
    { 7, { 115, 116, 117, 56 }, 0.0f, 0.043768f, 64.333115f, 0, 0.06f, 6, 8, 0, COUPLED_TO_NEXT },
    { 8, { 115, 116, 117, 56 }, 0.0f, 0.196304f, 61.656254f, 0, 0.06f, 7, 9, 0, COUPLED_TO_NEXT },
    { 9, { 115, 116, 117, 56 }, 0.0f, 0.353007f, 61.678207f, 0, 0.06f, 8, 10, 0, COUPLED_TO_NEXT },
    { 10, { 70, 71, 72, 73 }, 0.0f, 0.7f, 47.235016f, 0, 0.06f, 9, 11, 0, COUPLED_NONE },
    { 11, { 70, 71, 72, 73 }, 0.0f, 0.906663f, 46.51618f, 0, 0.06f, 10, 12, 0, COUPLED_TO_NEXT },
    { 12, { 71, 72, 73, 74 }, 0.0f, 0.116139f, 46.13128f, 0, 0.06f, 11, 13, 0, COUPLED_TO_NEXT },
    { 13, { 71, 72, 73, 74 }, 0.0f, 0.323964f, 47.388443f, 0, 0.06f, 12, 14, 0, COUPLED_TO_NEXT },
    { 14, { 83, 84, 85, 86 }, 0.0f, 0.7f, 52.39334f, 0, 0.06f, 13, 16, 0, COUPLED_NONE },
    { 15, { 83, 84, 85, 86 }, 0.0f, 0.884087f, 53.61863f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 16, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628086f, 0, 0.06f, 14, NO_CAR, 0, COUPLED_TO_NEXT },
    { 17, { 99, 100, 101, 102 }, 0.0f, 0.906765f, 47.11738f, 0, 0.06f, 16, 0, 0, COUPLED_TO_NEXT },
    { 18, { 138, 139, 140, 141 }, 0.009971f, 0.183674f, 86.85609f, 0, 0.0f, NO_CAR, 4, 1, COUPLED_NONE },
    { 19, { 139, 140, 141, 142 }, 0.185358f, 1.0f, 290.8518f, 0, 0.06f, 1, 20, 0, COUPLED_TO_PREVIOUS },
    { 20, { 139, 140, 141, 142 }, 0.222886f, 1.0f, 290.8518f, 0, 0.06f, 1, 21, 0, COUPLED_TO_NEXT },
    { 21, { 139, 140, 141, 142 }, 0.255339f, 1.0f, 290.8518f, 0, 0.06f, 20, NO_CAR, 0, COUPLED_TO_NEXT },
    { 22, { 99, 100, 101, 102 }, 0.0f, 0.709953f, 51.628082f, 0, 0.06f, NO_CAR, 16, 0, COUPLED_TO_PREVIOUS },
    LAST_START
};

TrainStart *gTrainStarts[] = {
    gTrainStart0, gTrainStart1, gTrainStart2,
    gTrainStart3, gTrainStart4, gTrainStart5,
    gTrainStart6, gTrainStart7, gTrainStart8
};

int gTrainResetting = 0;        /* set while trainReset places cars so end-of-track sounds do not play */

/* Resets all train cars to a checkpoint layout and steps them twice. */
void trainReset(int start)
{
    TrainStart *starts;
    int index;
    Train *train;
    Train *next;
    Train *previous;
    int i;
    float duration;

    gTrainResetting = 1;
    starts = gTrainStarts[start];
    i = 0;
    while (starts[i].index != NO_CAR) {
        start = starts[i].index; /* guess: the parameter is used again; its register agrees with PAL only then */
        train = TRAIN(start);
        if (starts[i].next == NO_CAR) {
            next = 0;
        } else {
            index = starts[i].next;
            next = TRAIN(index);
        }
        if (starts[i].previous == NO_CAR) {
            previous = 0;
        } else {
            index = starts[i].previous;
            previous = TRAIN(index);
        }
        train->path.points[0] = starts[i].points[0];
        train->path.points[1] = starts[i].points[1];
        train->path.points[2] = starts[i].points[2];
        train->path.points[3] = starts[i].points[3];
        train->path.speed = starts[i].speed;
        train->path.t = starts[i].t;
        train->path.length = starts[i].length;
        train->path.atEnd = 0;
        train->path.atStart = 0;
        train->path.branch = starts[i].branch;
        train->goalSpeed = starts[i].goalSpeed;
        train->changesSpeed = starts[i].changesSpeed;
        train->coupling = starts[i].coupling;
        train->next = next;
        train->previous = previous;
        i++;
    }
    duration = gFrameSeconds;
    gFrameSeconds = 0.05;
    for (i = 0; i < gTrainList.count; i++) {
        train = TRAIN(i);
        trainUpdateLate(train);
    }
    for (i = 0; i < gTrainList.count; i++) {
        train = TRAIN(i);
        trainUpdateLate(train);
    }
    gFrameSeconds = duration;
    gTrainResetting = 0;
}

/* Smoothly eases a car's speed toward its goalSpeed while changesSpeed is set.
 * trainUpdateLate scales the speed for difficulty just while pathFollow moves the car. */
void trainUpdate(Train *train)
{
    float difference;

    if (train->changesSpeed == 1) {
        difference = train->goalSpeed - train->path.speed;
        if (difference > 0.002f || difference < -0.002f) {
            train->path.speed += difference * SPEED_CHANGE_FRACTION;
        } else {
            train->path.speed = train->goalSpeed;
            train->changesSpeed = 0;
        }
    }
}

/* Advances a car along its track, applies coupling to neighbor cars and moves riding pickups. */
void trainUpdateLate(Train *train)
{
    Train *previous;
    Train *next;
    Vec3 otherForward;
    Vec3 nextForward;
    Vec3 forward;
    Vec3 backward;
    Vec3 front;
    Vec3 back;
    Vec3 distance;
    float correction;
    Pose last;

    /* guess: speed on each difficulty, reversal at the end of the line and car spacing. */
    const float easySpeedScale = 0.75f;
    const float mediumSpeedScale = 0.9f;
    const float reverseStartSpeed = -0.01f;
    const float reverseGoalSpeed = -0.05f;
    const float heightAboveTrack = 0.18f;
    const float couplingScale = 300.0f;

    Vec3 place;
    const int endSound = SOUND_SPLASH;
    Prop *frontProp;
    Prop *backProp;
    int atEnd;
    float speed;

    mat4Copy(train->lastMatrix, train->matrix);
    mat4Copy(train->lastInverse, train->inverse);
    mat4ToPose(train->matrix, &last);
    speed = train->path.speed;
    atEnd = train->path.atEnd;
    if (DIFFICULTY == EASY) {
        train->path.speed *= easySpeedScale;
    } else if (DIFFICULTY == MEDIUM) {
        train->path.speed *= mediumSpeedScale;
    }
    pathFollow(&train->path, train->matrix);
    train->path.speed = speed;
    /* Cars 2 and 3 reverse after reaching the end of their siding. */
    if ((train->id == 2 || train->id == 3) && atEnd != 0) {
        train->path.speed = reverseStartSpeed;
        train->goalSpeed = reverseGoalSpeed;
        train->changesSpeed = 1;
        train->coupling = COUPLED_NONE;
        train->path.atEnd = 0;
    }
    /* Cars reaching the end of the track in areas 22 or 23 trigger the end-of-line splash sound. */
    if (gTrainResetting == 0 && atEnd == 0 && train->path.atEnd != 0
        && (train->area->id == 22 || train->area->id == 23)) {
        soundPlay(endSound, 4, 0.1f, 32000, 0);
        soundPlay(endSound, 4, 0.1f, 32000, 0);
    }
    train->matrix[3][2] += heightAboveTrack;
    previous = train->previous;
    next = train->next;
    if (train->coupling == COUPLED_TO_PREVIOUS && previous != 0) {
        COPY3(forward, train->matrix[1]);
        NEGATE3(otherForward, previous->matrix[1]);
        vec3Normalize(forward);
        vec3Normalize(otherForward);
        vec3AddScaled(front, train->matrix[3], train->halfLength + train->gap, forward);
        vec3AddScaled(back, previous->matrix[3], previous->halfLength + previous->gap, otherForward);
        SUBTRACT3(distance, back, front);
        correction = vec3Dot(forward, distance) / couplingScale;
        train->path.speed = previous->path.speed + correction;
    } else if (train->coupling == COUPLED_TO_NEXT && next != 0) {
        COPY3(forward, train->matrix[1]);
        COPY3(nextForward, next->matrix[1]);
        vec3Normalize(forward);
        NEGATE3(backward, forward);
        vec3Normalize(nextForward);
        vec3AddScaled(front, next->matrix[3], next->halfLength + next->gap, nextForward);
        vec3AddScaled(back, train->matrix[3], train->halfLength + train->gap, backward);
        SUBTRACT3(distance, back, front);
        correction = vec3Dot(forward, distance) / couplingScale;
        train->path.speed = next->path.speed - correction;
    }
    mat4ToPose(train->matrix, &train->pose);
    SUBTRACT3(train->moved.position, train->pose.position, last.position);
    SUBTRACT3(train->moved.angles, train->pose.angles, last.angles);
    mat4InverseRigid(train->inverse, train->matrix);
    train->area = areaNearest(train->matrix[3]);
    frontProp = train->frontProp;
    if (frontProp != 0) {
        if (frontProp->type == PICKUP_NONE || frontProp->type == PICKUP_TAKEN) {
            train->frontProp = 0;
        } else {
            mat4TransformPoint(place, train->frontPlace, train->matrix);
            propPutAt(train->frontProp, place, train->area);
        }
    }
    backProp = train->backProp;
    if (backProp != 0) {
        if (backProp->type == PICKUP_NONE || backProp->type == PICKUP_TAKEN) {
            train->backProp = 0;
        } else {
            mat4TransformPoint(place, train->backPlace, train->matrix);
            propPutAt(train->backProp, place, train->area);
        }
    }
}

/* Shows or hides a car's model based on its area and positions it relative to the camera. */
void trainDraw(Train *train)
{
    Node *node;

    node = train->node;
    if (node != 0) {
        if (train->area == 0 || !(train->area->flags & AREA_SHOWN)) {
            HIDE_NODE(node);
        } else {
            SHOW_NODE(node);
            SUBTRACT3(train->matrix[3], train->matrix[3], gViewOrigin);
            nodeSetMatrix(train->node, train->matrix);
            vec3Add(train->matrix[3], train->matrix[3], gViewOrigin);
        }
    }
}

/* Handles track switches, uncoupling, speed targets, neighbor links and checkpoint resets. */
void trainReceive(Train *train, ValueMessage *message, FloatMessage *sameMessage)
{
    switch (message->kind) {
        case MESSAGE_TAKE_BRANCH:
            train->path.branch = 1;
            break;
        case MESSAGE_UNCOUPLE:
            train->coupling = COUPLED_NONE;
            train->changesSpeed = 1;
            train->goalSpeed = sameMessage->values[0];
            break;
        case MESSAGE_BEGIN:
            train->changesSpeed = 1;
            train->goalSpeed = sameMessage->values[0];
            break;
        case MESSAGE_SEEK_SPEED:
            train->changesSpeed = 1;
            train->goalSpeed = sameMessage->values[0];
            break;
        case MESSAGE_SET_COUPLING:
            train->coupling = message->value;
            break;
        case MESSAGE_SET_PREVIOUS:
            train->previous = TRAIN(message->value);
            break;
        case MESSAGE_SET_NEXT:
            train->next = TRAIN(message->value);
            break;
        case MESSAGE_RESET:
            trainReset(message->value);
            break;
    }
}

/* Moves something along with a car. */
void trainCarry(Pose *pose, const Train *train)
{
    if (train != 0) {
        pose->position[0] = pose->position[0] + train->moved.position[0];
        pose->position[1] = pose->position[1] + train->moved.position[1];
        pose->position[2] = pose->position[2] + train->moved.position[2];
        pose->angles[0] = pose->angles[0] + train->moved.angles[0];
        pose->angles[1] = pose->angles[1] + train->moved.angles[1];
        pose->angles[2] = pose->angles[2] + train->moved.angles[2];
    }
}

/*
 * guess: shared hull-hit geometry workspace in the train ray tests.
 * In trainFindCarGround (entry sp -0x94..-0x25) all five members are used:
 * hit (-0x30), normal (-0x3C), arm (-0x48), turnedArm (-0x54), turn (-0x94).
 * In trainRaycast (shifted -0x08 by i and best), hit (-0x38) and normal (-0x44)
 * sit at the same relative offsets.
 */
typedef struct TrainHitWork {
    Mat4 turn;
    Vec3 turnedArm;
    Vec3 arm;
    Vec3 normal;
    Vec3 hit;
} TrainHitWork;

/*
 * guess: the one-car tests share a contact flag and room for the ground calculation.
 * At 0x800A3884 the flag is at 0x20(sp), immediately before the turn matrix at
 * 0x24(sp). The sphere test only uses the flag. Its center is pushed in place.
 */
typedef struct TrainContact {
    int found;
    TrainHitWork work;
} TrainContact;

/* Looks for a higher ground on one car. Also gives how far and in what direction the car has moved the point. */
int trainFindCarGround(int index, Vec3 ground, const Vec3 point, const Vec3 from, Vec3 moved, Vec3 turned)
{
    Train *train;
    Ray ray;
    float distance;
    TrainContact contact;

    train = TRAIN(index);
    contact.found = 0;
    ray.length = 50.0f;
    mat4TransformPoint(ray.origin, from, train->lastInverse);
    ray.origin[0] *= HULL_SCALE;
    ray.origin[1] *= HULL_SCALE;
    ray.origin[2] *= HULL_SCALE;
    NEGATE3(ray.direction, train->lastInverse[2]);
    distance = nodeRaycast(train->hull, &ray, contact.work.hit, contact.work.normal);
    if (distance > 0.0f) {
        ray.length = distance;
        contact.work.hit[0] *= 0.1f;
        contact.work.hit[1] *= 0.1f;
        contact.work.hit[2] *= 0.1f;
        mat4TransformPoint(contact.work.hit, contact.work.hit, train->lastMatrix);
        if (contact.work.hit[2] > ground[2]) {
            contact.found = 1;
            ground[2] = contact.work.hit[2];
            COPY3(moved, train->moved.position);
            COPY3(turned, train->moved.angles);
            mat4FromAngles(contact.work.turn, turned[0], turned[1], turned[2]);
            SUBTRACT3(contact.work.arm, point, train->lastMatrix[3]);
            mat4TransformDirection(contact.work.turnedArm, contact.work.arm, contact.work.turn);
            SUBTRACT3(contact.work.turnedArm, contact.work.turnedArm, contact.work.arm);
            TRAIN_ADD3(moved, moved, contact.work.turnedArm);
        }
    }
    return contact.found;
}

/* The same for all cars, first for the one given, until one has higher ground. Returns its number or -1. */
int trainFindGround(int index, Vec3 ground, const Vec3 point, Vec3 moved, Vec3 turned)
{
    int found;
    Vec3 from;
    int i;

    from[0] = point[0];
    from[1] = point[1];
    from[2] = point[2] + 0.21f;
    found = NO_CAR;
    if (index != NO_CAR && trainFindCarGround(index, ground, point, from, moved, turned)) {
        found = index;
    } else {
        for (i = 0; i < gTrainList.count; i++) {
            if (i != index && trainFindCarGround(i, ground, point, from, moved, turned)) {
                found = i;
                i = gTrainList.count + 1;
            }
        }
    }
    return found;
}

/* Casts a ray against all train car hulls and returns the closest hit distance or -1. */
float trainRaycast(const Ray *ray, Vec3 hit, Vec3 normal, float (**matrix)[4], Actor **target)
{
    int i;
    Train *train;
    Ray local;
    float distance;
    float best;
    TrainHitWork work;
    /* guess: hull scale factors and hit car matrix held in registers across the loop. */
    float scale;
    float invScale;
    Vec4 *carMatrix;

    scale = HULL_SCALE;
    invScale = 0.1f;
    best = NOTHING_HIT;
    for (i = 0; i < gTrainList.count; i++) {
        train = TRAIN(i);
        mat4TransformDirection(local.direction, ray->direction, train->inverse);
        mat4TransformPoint(local.origin, ray->origin, train->inverse);
        local.origin[0] *= scale;
        local.origin[1] *= scale;
        local.origin[2] *= scale;
        local.length = ray->length * scale;
        distance = nodeRaycast(train->hull, &local, work.hit, work.normal) * invScale;
        if (distance > 0.0f && distance < best) {
            best = distance;
            work.hit[0] *= invScale;
            work.hit[1] *= invScale;
            work.hit[2] *= invScale;
            carMatrix = train->matrix;
            mat4TransformPoint(hit, work.hit, carMatrix);
            mat4TransformDirection(normal, work.normal, carMatrix);
            *matrix = carMatrix;
            *target = (Actor *)train;
        }
    }
    if (best < NOTHING_HIT) {
        return best;
    }
    return -1.0f;
}

/* Pushes a sphere out of one car. */
int trainPushSphere(int index, Vec3 center, float radius)
{
    Train *train;
    const Vec4 *worldToCar;
    const Vec4 *carToWorld;
    const float toHull = HULL_SCALE;
    const float fromHull = 0.1f;
    const int moveUp = 1;
    int pushed;
    TrainContact contact;
    Vec3 local;

    radius *= toHull;
    contact.found = 0;
    if (index < 0) {
        return 0;
    }
    train = TRAIN(index);
    worldToCar = train->inverse;
    mat4TransformPoint(local, center, worldToCar);
    local[0] *= toHull;
    local[1] *= toHull;
    local[2] *= toHull;
    /* Both passes can move the center. Keep the first hit if the second pass misses. */
    pushed = nodePushSphere(train->hull, local, radius, moveUp);
    if (pushed) {
        contact.found = 1;
    }
    pushed = nodePushSphere(train->hull, local, radius, moveUp);
    if (pushed) {
        contact.found = 1;
    }
    if (contact.found) {
        local[0] *= fromHull;
        local[1] *= fromHull;
        local[2] *= fromHull;
        carToWorld = train->matrix;
        mat4TransformPoint(center, local, carToWorld);
    }
    return contact.found;
}

/* Pushes a sphere out of the first overlapping train car. */
int trainPushSphereFirst(Vec3 center, float radius)
{
    int i;
    int found;

    found = 0;
    for (i = 0; i < gTrainList.count && !found; i++) {
        found = trainPushSphere(i, center, radius);
    }
    return found;
}
