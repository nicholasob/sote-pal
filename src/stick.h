#ifndef SOTE_STICK_H
#define SOTE_STICK_H

/* guess: signed travel beyond the dead zone. Both axes stay double until
 * after division by 0.95 in the on-foot and train updates. */
typedef struct StickTravel {
    double x;
    double y;
} StickTravel;

/* guess: the two camera distance limits follow the message in both frames.
 * Only the on-foot path uses both. The rider takes pitch from a separate slot. */
typedef struct DollyLimits {
    float pitch;
    float yaw;
} DollyLimits;

typedef struct DistMessage {
    int kind;                   /* 0x00, 'dist' */
    float value[2];
} DistMessage;

#endif
