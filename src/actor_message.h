#ifndef SOTE_ACTOR_MESSAGE_H
#define SOTE_ACTOR_MESSAGE_H

#include "actor.h"

struct Area;
struct Prop;

/*
 * What the actors tell each other with actorSend. Every message begins with its kind, see message_kinds.h. The
 * handler of an actor gets the same message twice, as message and as sameMessage.
 * guess: which messages are of one type.
 */

/* Messages with one value, or none. See message_kinds.h for the kinds. */
typedef struct KindMessage {
    int kind;                   /* and nothing else, for example MESSAGE_WAKE */
} KindMessage;

typedef struct ValueMessage {
    int kind;
    int value;                  /* 0x04 */
} ValueMessage;

typedef struct AmountMessage {
    int kind;
    float amount;               /* 0x04 */
} AmountMessage;

typedef struct ActorMessage {
    int kind;
    Actor *actor;               /* 0x04, the sender, or whom the message is about */
} ActorMessage;

typedef struct PropMessage {
    int kind;                   /* MESSAGE_TOUCH */
    struct Prop *prop;          /* 0x04 */
} PropMessage;

typedef struct VectorMessage {
    int kind;
    float *vector;              /* 0x04 */
} VectorMessage;

typedef struct FloatMessage {
    int kind;
    float values[3];            /* 0x04, a position for example */
} FloatMessage;

/*
 * The walker reads through +0x18. Both the shot and
 * the impact from a boss also supply the direction at +0x1C.
 */
typedef struct ShotMessage {
    int kind;                   /* MESSAGE_SHOT, or MESSAGE_HURT in a reply */
    Actor *sender;              /* 0x04 */
    unsigned int flags;         /* 0x08 */
    float *position;            /* 0x0C */
    float *normal;              /* 0x10 */
    float strength;             /* 0x14 */
    Actor *part;                /* 0x18 */
} ShotMessage;

typedef struct DirectedShot {
    ShotMessage hit;
    float *direction;           /* 0x1C */
} DirectedShot;

typedef struct NoiseMessage {
    int kind;                   /* MESSAGE_NOISE */
    float *position;            /* 0x04 */
    int rangeSquared;           /* 0x08 */
} NoiseMessage;

/* MESSAGE_BOSS_HEALTH, to the player for the display. The dianoga sends it to whoever hit it. */
typedef struct HealthMessage {
    int kind;
    int name;                   /* 0x04, BOSS_* of actor_kinds.h */
    float part;                 /* 0x08, 0 to 1 */
} HealthMessage;

/* MESSAGE_BLAST */
typedef struct BlastMessage {
    int kind;
    float distanceSquared;      /* 0x04 */
    int senderKind;             /* 0x08 */
    Vec3 position;              /* 0x0C, of the sender, only set by actorSendBlast */
} BlastMessage;

typedef struct DistanceMessage {
    int kind;                   /* MESSAGE_SET_DISTANCE */
    float distances[2];         /* 0x04, a chaser reads the first one only */
} DistanceMessage;

/* MESSAGE_CHANGE_AREA, or MESSAGE_SHIFT with a step along x and without an area */
typedef struct MoveMessage {
    int kind;
    Vec3 step;                  /* 0x04 */
    struct Area *area;          /* 0x10, the new one */
} MoveMessage;

/* MESSAGE_BEGIN, to the TIE fighters */
typedef struct SpawnMessage {
    int kind;
    Vec3 position;              /* 0x04 */
    int type;                   /* 0x10, TIE_TYPE_*, or several of them */
    int count;                  /* 0x14 */
} SpawnMessage;

/* MESSAGE_APPEAR, to the actors of a stage on Hoth. An AT-AT and a probe droid read only the place. */
typedef struct AppearMessage {
    int kind;
    union {
        Pose *place;
        int firstPoint;         /* of the four path points of another speeder */
    } start;                    /* 0x04 */
    int goal;                   /* 0x08, number of the AT-AT to stay with, or -1 */
    int index;                  /* 0x0C, which AT-ST of the stage it is */
} AppearMessage;

/* What a RadarEntry says, the last argument of actorSendRadarPing */
#define RADAR_AIMS 1                /* a probe or a walker aims at the speeder or the ship */
#define RADAR_ALLY 4                /* blue on the radar and never marked by the four corners; for TIE_ALLY */
#define RADAR_TYPE(flags) ((flags) >> 24)   /* TIE_TYPE_* of a fighter */

/* A friend or an enemy on the radar of the speeder or the ship */
typedef struct RadarEntry {
    int kind;                   /* 0x00, KIND_* */
    int id;                     /* 0x04 */
    Vec3 position;              /* 0x08 */
    float distSq;               /* 0x14, squared, in the plane of x and y. Only the ship uses it */
    float health;               /* 0x18, 0 to 1 */
    int flags;                  /* 0x1C, RADAR_* */
} RadarEntry;

typedef struct PingMessage {
    int kind;                   /* MESSAGE_RADAR */
    RadarEntry entry;           /* 0x04 */
    int unk24;                  /* guess: the frame of actorSendRadarPing has room for it, as in actorSendBlast */
} PingMessage;

#endif
