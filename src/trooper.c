#include "actor_kinds.h"
#include "angles.h"
#include "block.h"
#include "box.h"
#include "control_layout.h"
#include "frame_time.h"
#include "human.h"
#include "level.h"
#include "level_state.h"
#include "menu.h"
#include "message_kinds.h"
#include "numbers.h"
#include "options.h"
#include "particle_spawn.h"
#include "render.h"
#include "scene.h"
#include "shot.h"
#include "trace.h"
#include "transform.h"
#include "trooper.h"

/*
 * Trooper actions, movement and messages on foot.
 * guess: the grouping. The kinds differ in actions, sounds and weapons.
 * Dianogas end in smoke, the golden droid explodes, and only TROOP_KIND_TROOPER speaks.
 * guess: the frames of the original have more locals than the code needs. Names like scale, time, pitch
 * and turnError stand for values that are used and that fill these places.
 */
typedef struct TroopShot {
    int flags;                  /* of the shot, see shotFire */
    float strength;
    float time;
    float speed;
    float length;
} TroopShot;

/* guess: the two group arrays belonged to the trooper update. */
short gDianogaIds[GROUP_SIZE];
short gDianogaCount;             /* parts of the dianoga in gDianogaIds, the dead ones too */
/* seconds until each dianoga tentacle dies after the eye falls, or negative while inactive */
float gDianogaDeathTimers[GROUP_SIZE];

/* guess: the first short belongs with this state. No listed function reads it. */
short D_800E7320 = 100;
/* time when the player last shot a wampa; wampas favor the player for 15 seconds */
float gWampaHitByPlayerTime = 0.0f;
/* time when a trooper last shot a wampa; wampas favor troopers for 15 seconds */
float gWampaHitByTrooperTime = 0.0f;
Vec3 gDianogaAnchors[GROUP_SIZE] = {     /* where the cables of the leaders and members end */
    { 675.0f, 18.0f, 69.0f },
    { 703.0f, -8.0f, 57.0f },
    { 690.0f, -21.0f, 77.0f },
    { 672.0f, -36.0f, 47.0f },
    { 644.0f, -8.0f, 53.0f },
};
Vec3 gDianogaRoomCenter = { 672.0f, -10.0f, 31.0f };    /* the middle of their room */
Troop *gWatchedTrooper = 0;
float gWatchedHeightOffset = 0.0f;  /* height that the camera adds to it */
float gWatchedShootTime = 0.0f;     /* guess: set when it begins to shoot, then counts down; nothing else reads it */

/*
 * The actions of each kind. trooperSetState starts TROOP_ACTION_WAIT for _WAITS, _AIM for _AIMS,
 * _SHOOT for _SHOOTS, _HIT for _HIT, and _FALL for _FALLS. trooperUpdateLate starts _WALK for _WALKS.
 * id, clip, start, blend, rate, minimum time, length, next, priority
 */
Action gTrooperActions[] = {            /* TROOP_KIND_TROOPER */
    { TROOP_ACTION_WAIT, 'trSt', 0.0f, 0.4f, 2.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'trTr', 0.0f, 0.2f, 15.0f, 0.0f, 0.1f, TROOP_ACTION_WAIT, 0 },
    { TROOP_ACTION_AIM, 'trSh', 0.2f, 0.4f, 0.5f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_SHOOT, 'trSh', 4.0f, 0.2f, 12.0f, 0.2f, 0.5f, TROOP_ACTION_AIM, 0 },
    { TROOP_ACTION_FALL, 'trDi', 0.0f, 0.2f, 15.0f, 5.0f, 5.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'trOu', 0.0f, 0.2f, 15.0f, 0.0f, 8.0f, TROOP_ACTION_NONE, 5 },
    { TROOP_ACTION_NONE }
};
Action gDianogaActions[] = {            /* TROOP_KIND_DIANOGA */
    { TROOP_ACTION_WAIT, 'diTr', 0.0f, 0.6f, 2.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'diTr', 0.0f, 0.6f, 12.0f, 0.6f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_SHOOT, 'diTr', 0.0f, 0.3f, 15.0f, 0.4f, 1.0f, TROOP_ACTION_WALK, 0 },
    { TROOP_ACTION_AIM, 'diTr', 0.0f, 0.6f, 2.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_FALL, 'diTr', 0.0f, 3.0f, 10.0f, 10.0f, 10.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'diTr', 0.0f, 0.2f, 40.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 5 },
    { TROOP_ACTION_NONE }
};
Action gLargeDianogaActions[] = {       /* TROOP_KIND_LARGE_DIANOGA */
    { TROOP_ACTION_WAIT, 'diSt', 0.0f, 0.6f, 2.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'diTr', 0.0f, 0.6f, 12.0f, 0.6f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_SHOOT, 'diSh', 0.0f, 0.2f, 8.0f, 0.4f, 1.0f, TROOP_ACTION_WALK, 0 },
    { TROOP_ACTION_AIM, 'diSt', 0.0f, 0.6f, 2.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_FALL, 'diDi', 0.0f, 3.0f, 10.0f, 10.0f, 10.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'diOu', 0.0f, 0.1f, 40.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 5 },
    { TROOP_ACTION_NONE }
};
Action gWampaActions[] = {              /* TROOP_KIND_WAMPA */
    { TROOP_ACTION_WAIT, 'waSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'waTr', 0.0f, 0.3f, 15.0f, 0.0f, 0.1f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_SHOOT, 'waSh', 22.0f, 0.2f, 20.0f, 1.0f, 1.0f, TROOP_ACTION_WALK, 0 },
    { TROOP_ACTION_AIM, 'waSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_FALL, 'waDi', 0.0f, 0.2f, 9.0f, 12.0f, 12.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'waSt', 0.0f, 0.0f, 20.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 5 },
    { TROOP_ACTION_NONE }
};
Action gWhiteDroidActions[] = {         /* TROOP_KIND_WHITE_DROID */
    { TROOP_ACTION_WAIT, 'a1St', 0.0f, 0.4f, 1.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'a1Tr', 0.0f, 0.2f, 12.5f, 0.0f, 0.1f, TROOP_ACTION_WAIT, 0 },
    { TROOP_ACTION_AIM, 'a1St', 0.0f, 0.4f, 1.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_SHOOT, 'a1Sh', 15.0f, 0.2f, 15.0f, 0.4f, 1.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_FALL, 'a1Di', 0.0f, 0.2f, 10.0f, 10.0f, 10.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'a1Ou', 0.0f, 0.2f, 10.0f, 0.0f, 16.0f, TROOP_ACTION_NONE, 5 },
    { TROOP_ACTION_NONE }
};
Action gGoldDroidActions[] = {          /* TROOP_KIND_GOLD_DROID */
    { TROOP_ACTION_WAIT, 'a2St', 0.0f, 0.4f, 10.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'a2Tr', 0.0f, 0.2f, 30.0f, 0.0f, 0.1f, TROOP_ACTION_WAIT, 0 },
    { TROOP_ACTION_AIM, 'a2St', 0.0f, 0.0f, 10.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_SHOOT, 'a2Sh', 20.0f, 0.1f, 15.0f, 0.5f, 0.5f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_FALL, 'a2Di', 0.0f, 0.2f, 10.0f, 5.0f, 5.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'a2st', 0.0f, 0.0f, 20.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_NONE }
};
Action gGuardActions[] = {              /* TROOP_KIND_GUARD */
    { TROOP_ACTION_WAIT, 'tgSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'tgSt', 0.0f, 0.3f, 15.0f, 0.0f, 0.1f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_SHOOT, 'tgSh', 22.0f, 0.2f, 20.0f, 1.0f, 1.0f, TROOP_ACTION_WALK, 0 },
    { TROOP_ACTION_AIM, 'tgSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_FALL, 'tgDi', 0.0f, 0.2f, 9.0f, 12.0f, 12.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'tgSt', 0.0f, 0.0f, 20.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 5 },
    { TROOP_ACTION_NONE }
};

Action *gTrooperActionTables[] = {      /* one list for each kind */
    gTrooperActions, gDianogaActions, gWampaActions, gWhiteDroidActions,
    gGoldDroidActions, gGuardActions, gLargeDianogaActions
};

/* The shots of each kind: flags, strength, time, speed, length
 * The wampa swipe is an unseen shot. humanReceive also scales trooper hits on Jedi. */
TroopShot gTrooperShots[] = {
    { 0, 10.0f, 5.0f, 200.0f, 30.0f },          /* TROOP_KIND_TROOPER */
    { SHOT_UNSEEN, 20.0f, 1.2f, 2.0f, 9.0f },     /* TROOP_KIND_DIANOGA */
    { SHOT_UNSEEN, 50.0f, 1.2f, 2.0f, 5.0f },     /* TROOP_KIND_WAMPA */
    { 0, 10.0f, 5.0f, 200.0f, 30.0f },          /* TROOP_KIND_WHITE_DROID */
    { 0, 10.0f, 5.0f, 200.0f, 30.0f },          /* TROOP_KIND_GOLD_DROID */
    { SHOT_UNSEEN, 30.0f, 1.0f, 1.0f, 8.0f },     /* TROOP_KIND_GUARD */
    { SHOT_UNSEEN, 40.0f, 0.5f, 2.0f, 9.0f },     /* TROOP_KIND_LARGE_DIANOGA */
};

/* guess: the same pair follows the shot records in train_trooper.c at 0x800E7168. */
int D_800E7B0C[] = { -1, -1 };

/* Scene detail distances passed to nodeSelectDetail. */
float gTrooperDetailDistances[] = { 30.0f, -1.0f };
float gDianogaDetailDistances[] = { 60.0f, -1.0f };
float gLargeDianogaDetailDistances[] = { 200.0f, -1.0f };

#define VOICE_PITCH(middle) ((RANDOM_SIGNED() * 0.3 + 1.0) * (middle))
#define BY_STEP(easy, step) ((DIFFICULTY - 1) * (step) + (easy))

#define PLAY(id, id2, pitch, volume) soundPlayAt(id, id2, pitch, volume, troop->matrix[3], 0)

/* In three of four cases a step to one side */
#define STEP_ASIDE(troop) \
    if (RANDOM() < 0.75) { \
        if (RANDOM() < 0.5) { \
            (troop)->options |= TROOP_GOES_RIGHT; \
        } else { \
            (troop)->options |= TROOP_GOES_LEFT; \
        } \
    }

/* Puts a trooper and its record at a place. */
void trooperPutAt(Troop *troop, const Vec3 position, Area *area)
{
    propPutAt(troop->home, position, area);
    mat4SetRowVec3(troop->matrix, 3, position);
    COPY3(troop->pose.position, position);
}

/* Whether the way ahead is closed: another area, a forbidden one or a deep fall. */
int trooperWayIsClosed(Troop *troop, int anyArea)
{
    Vec3 point;
    Vec3 base;
    Area *area;

    COPY3(point, troop->pose.position);
    point[2] += 2.0;
    ADD_SCALED3(point, point, 1.5f, troop->matrix[1]);
    area = areaPutOnFloor(troop->area, point, base, 0, 0);
    if (!anyArea) {
        if ((troop->options & TROOP_KEEPS_AREA) && area != troop->area) {
            return 1;
        }
        if (area && (area->flags & AREA_BARS_TROOPS)) {
            return 1;
        }
    }
    if (troop->pose.position[2] - point[2] > 4.0f) {
        return 1;
    }
    return 0;
}

/* Starts a state with its action, its sounds and its time. */
void trooperSetState(Troop *troop, int state)
{
    float scale;
    float time;
    float rate;
    float delay;
    float *spot;
    Vec3 place;
    Vec3 up;
    int last;
    float pitch;
    int kind;
    int i;
    NoiseMessage message;

    last = troop->state;
    troop->state = state;
    kind = troop->options & TROOP_KIND;
    switch (state) {
    case TROOP_STATE_FROZEN:
        troop->time = 10.0f;
        break;
    case TROOP_STATE_WAITS:
        actionStartIndexed(TROOP_ACTION_WAIT, ACTION_AGAIN, &troop->action, &troop->motion,
                           gTrooperActionTables[kind]);
        troop->target = 0;
        troop->time = 1.5;
        break;
    case TROOP_STATE_AIMS:
        /* A wampa closes in instead of taking aim. */
        troop->options &= ~TROOP_GOES_RIGHT;
        troop->options &= ~TROOP_GOES_LEFT;
        if (kind == TROOP_KIND_WAMPA) {
            trooperSetState(troop, TROOP_STATE_WALKS);
            break;
        }
        time = RANDOM() + 1.5;
        troop->time = time;
        if (troop->target == 0) {
            trooperSetState(troop, TROOP_STATE_WAITS);
        }
        actionStartIndexed(TROOP_ACTION_AIM, ACTION_AGAIN, &troop->action, &troop->motion,
                           gTrooperActionTables[kind]);
        break;
    case TROOP_STATE_WALKS:
        if (troop->target == 0 && troop != gWatchedTrooper) {
            trooperSetState(troop, TROOP_STATE_WAITS);
        }
        time = RANDOM() + 1.0;
        troop->time = time;
        break;
    case TROOP_STATE_SHOOTS:
        /* Game Secret 4 (Jedi): wampas are friendly to the player. */
        if (secretIsUnlocked(SECRET_WAMPAS) && kind == TROOP_KIND_WAMPA && troop->target
            && troop->target->kind == KIND_HUMAN) {
            trooperSetState(troop, TROOP_STATE_WAITS);
            break;
        }
        if (troop == gWatchedTrooper) {
            troop->target = actorFind(KIND_HUMAN, 0);
        }
        troop->options &= ~TROOP_GOES_RIGHT;
        troop->options &= ~TROOP_GOES_LEFT;
        if (troop->target == 0) {
            trooperSetState(troop, TROOP_STATE_WAITS);
        }
        actionStartIndexed(TROOP_ACTION_SHOOT, ACTION_AGAIN, &troop->action, &troop->motion,
                           gTrooperActionTables[kind]);
        time = RANDOM_RANGE(1.0, 2.0);
        troop->time = time;

        /* Wampas and dianogas vary the speed and sound of each attack. */
        if (kind == TROOP_KIND_WAMPA) {
            rate = RANDOM_RANGE(20.0, 30.0);
            gWampaActions[TROOP_ACTION_SHOOT].rate = rate;
            PLAY(SOUND_WAMPA, 4, VOICE_PITCH(0.25), 30000);
        }
        if (kind == TROOP_KIND_DIANOGA) {
            rate = RANDOM_RANGE(15.0, 25.0);
            gDianogaActions[TROOP_ACTION_SHOOT].rate = rate;
            pitch = VOICE_PITCH(0.175);
            if ((troop->options & TROOP_LEADER) || (troop->options & TROOP_MEMBER)) {
                pitch /= 2;
            }
            PLAY(SOUND_DIANOGA, 4, pitch, 30000);
        }
        if (kind == TROOP_KIND_LARGE_DIANOGA) {
            rate = RANDOM_RANGE(30.0, 50.0);
            gLargeDianogaActions[TROOP_ACTION_SHOOT].rate = rate;
            PLAY(SOUND_DIANOGA, 4, VOICE_PITCH(0.125), 30000);
        }
        break;
    case TROOP_STATE_HIT:
        if (kind == TROOP_KIND_DIANOGA || kind == TROOP_KIND_LARGE_DIANOGA) {
            pitch = VOICE_PITCH(0.325);
            if ((troop->options & TROOP_LEADER) || (troop->options & TROOP_MEMBER)) {
                pitch /= 2;
            }
            PLAY(SOUND_DIANOGA, 4, pitch, 30000);
        }
        if (kind != TROOP_KIND_WAMPA && kind != TROOP_KIND_GOLD_DROID) {
            actionStartIndexed(TROOP_ACTION_HIT, ACTION_AGAIN, &troop->action, &troop->motion,
                               gTrooperActionTables[kind]);
        }
        if (kind == TROOP_KIND_TROOPER && !(troop->options & TROOP_SILENT)) {
            PLAY(SOUND_TROOPER_HURT, 4, RANDOM_RANGE(0.9, 1.1) * 0.25, 32000);
        }
        if (state != last) {
            troop->time = 1.0f;
        }
        break;
    case TROOP_STATE_FALLS:
        /* A fallen enemy can tell another actor that it died. */
        if (!(troop->options & TROOP_LEADER) && !(troop->options & TROOP_MEMBER)
            && !(troop->options & TROOP_REPORTED)) {
            troop->options |= TROOP_REPORTED;
            if (troop->home->target) {
                message.kind = MESSAGE_DEATH;
                actorSend(troop->home->target, &message);
            }
        }
        if (kind == TROOP_KIND_WAMPA) {
            PLAY(SOUND_GROWL, 4, 0.1875f, 25000);
        }
        if (kind == TROOP_KIND_TROOPER && !(troop->options & TROOP_SILENT)
            && !(troop->options & TROOP_SCREAMS)) {
            PLAY((unsigned int)randomNumber() % 2 + SOUND_TROOPER_DIES, 4, RANDOM_RANGE(0.9, 1.1) * 0.25, 32000);
        }
        if (kind == TROOP_KIND_GOLD_DROID) {
            SET3(up, 0.0f, 1.0f, 0.0f);
            COPY3(place, troop->matrix[3]);
            place[2] += 4.0;
            PLAY(SOUND_EXPLOSION, 4, 0.2f, 31000);
            scale = RANDOM() * 3.0f + 10.0;
            particleAddMark(place, 0, PARTICLE_KIND_PUFF, scale, MARK_IGNORED, 0);
            propRemove(troop->home);
        }
        if (kind == TROOP_KIND_DIANOGA || kind == TROOP_KIND_LARGE_DIANOGA) {
            SET3(up, 0.0f, 1.0f, 0.0f);
            COPY3(place, troop->matrix[3]);
            place[2] += 0.0;
            PLAY(SOUND_DIANOGA_DIES, 4, VOICE_PITCH(0.175), 30000);
            particleAddColored(place, 0, PARTICLE_KIND_PUFF, 12.0f, 0.6f, 8, 16, 8, 255, 1);
            particleAddColored(place, 0, PARTICLE_KIND_PUFF, 12.0f, 5.0f, 8, 16, 8, 40, 1);

            /* The tentacles grow back while the eye lives and die one by one when it falls. */
            if ((troop->options & TROOP_MEMBER) && !(troop->options & TROOP_LEADERLESS)) {
                for (i = 0; i < GROUP_SIZE && troop->id != gDianogaIds[i]; i++) {
                }
                if (i < GROUP_SIZE) {
                    spot = gDianogaAnchors[i];
                    COPY3(troop->matrix[3], spot);
                    COPY3(troop->pose.position, spot);
                }
                troop->health = BY_DIFFICULTY(10.0, 20.0, 100.0);
                trooperSetState(troop, TROOP_STATE_WALKS);
                return;
            }
            if (troop->options & TROOP_LEADER) {
                message.kind = MESSAGE_EYE_DIED;
                actorSendAll(KIND_TROOPER, &message);
                for (i = 0; i < GROUP_SIZE; i++) {
                    if (troop->id != gDianogaIds[i]) {
                        delay = (i + 1) * 1.5f;
                        gDianogaDeathTimers[i] = delay;
                    }
                }
            }
            propRemove(troop->home);
            if (troop->home->target) {
                message.kind = MESSAGE_DEATH;
                actorSend(troop->home->target, &message);
            }
        }
        MAKE_UNTOUCHABLE(troop)
        actionStartIndexed(TROOP_ACTION_FALL, ACTION_AGAIN, &troop->action, &troop->motion,
                           gTrooperActionTables[kind]);
        if (state != last) {
            troop->time = 3.0f;
        }
        break;
    case TROOP_STATE_DEAD:
        if (troop == gWatchedTrooper) {
            gWatchedTrooper = 0;
        }
        MAKE_UNTOUCHABLE(troop)
        break;
    case TROOP_STATE_AWAY:
        break;
    default:
        trooperSetState(troop, TROOP_STATE_WAITS);
        break;
    }
}

/* Lets the trooper turn to the goal if turns is set. Returns how well it faces the goal: 1 straight, -1 no target. */
float trooperFaceGoal(Troop *troop, int turns, const Vec3 goal)
{
    Vec3 way;

    if (troop == 0 || troop->target == 0) {
        return -1.0f;
    }
    SUBTRACT3(way, goal, troop->matrix[3]);
    if (turns) {
        troop->turn = atan2Degrees(-way[0], way[1]);
    }
    vec2Normalize(way);
    return way[0] * troop->matrix[1][0] + way[1] * troop->matrix[1][1];
}

/* Whether the trooper takes part and has the target near and not behind it. Walls do not matter, and dianogas also
 * notice what is behind them. Noise wakes a trooper too, see MESSAGE_NOISE. */
int trooperNoticesTarget(Troop *troop)
{
    float distance;
    float scale;
    Vec3 goal;
    Ray ray;                    /* guess: origin, direction and length as in lineTracePoint */
    const float sightFactor = 2.0f;
    unsigned char unused90[0x1C]; /* guess: remaining space between kind and the ray. */
    int kind;
    unsigned char unused[0x6C]; /* guess: original locals below kind are unknown. */

    if (troop->area == 0) {
        return 0;
    }
    if (troop->target == 0) {
        return 0;
    }
    if (!(troop && troop->home && troop->home->node && (troop->home->propFlags & PROP_SHOWN)
          && !(troop->home->flags & ACTOR_OFF))) {
        return 0;
    }
    kind = troop->options & TROOP_KIND;
    COPY3(goal, troop->target->matrix[3]);
    COPY3(ray.origin, troop->matrix[3]);
    SUBTRACT3(ray.direction, goal, ray.origin);
    ray.length = ray.direction[0] * ray.direction[0]
                 + ray.direction[1] * ray.direction[1]
                 + ray.direction[2] * ray.direction[2];
    /* The length holds the square until the range check. */
    if (ray.length > troop->sight * sightFactor) {
        return 0;
    }
    distance = sqrtf(ray.length);
    ray.length = distance;
    scale = 1.0f / ray.length;
    vec3Scale(ray.direction, scale, ray.direction);
    if (kind != TROOP_KIND_DIANOGA && kind != TROOP_KIND_LARGE_DIANOGA) {
        if (ray.direction[0] * troop->matrix[1][0] + ray.direction[1] * troop->matrix[1][1]
            + ray.direction[2] * troop->matrix[1][2] < -0.2f) {
            return 0;
        }
    }
    return 1;
}

/* Shoots at the goal when the clip has come to the right time, unless something else is in the way. */
void trooperShoot(Troop *troop, const Vec3 goal, int kind)
{
    float up;
    float ahead;
    float side;
    /* guess: these three names. The matched trainTrooperFire has them too, the first two at this place. */
    float turnError;
    float riseError;
    float pitch;
    Vec3 offset;
    Vec3 way;
    Vec3 place;
    Mat4 matrix;
    Area *area;
    float turn;
    float rise;
    float time;
    int fires;
    int isLeft;
    int count;
    float strength;
    TroopMessage message;       /* guess: same noise message as in trooperUpdate, at 0x5C */
    float traceDistance;
    float spread;
    Actor *hitActor;
    Area *hitArea;

    /* The attack animation sets the rhythm of the shots. */
    if (troop->motion.state == MOTION_PLAY) {
        time = troop->motion.current->time;
        if (kind == TROOP_KIND_GOLD_DROID) {
            if (time < 10.0f) {
                count = troop->options & TROOP_COUNT;
                if (count == 0) {
                    count = TROOP_COUNT_TWO;
                    fires = 1;
                    isLeft = 0;
                } else {
                    count -= TROOP_COUNT_ONE;
                    if (count == 0) {
                        fires = 1;
                        isLeft = 1;
                    } else {
                        fires = 0;
                    }
                }
                troop->options = (troop->options & ~TROOP_COUNT) | count;
            } else {
                troop->options &= ~TROOP_COUNT;
                fires = 0;
            }
        } else if (kind == TROOP_KIND_WHITE_DROID || kind == TROOP_KIND_DIANOGA
                   || kind == TROOP_KIND_LARGE_DIANOGA) {
            count = troop->options & TROOP_COUNT;
            if (count == 0) {
                if (time < troop->lastTime) {
                    fires = 1;
                    isLeft = 0;
                    troop->options |= TROOP_COUNT_ONE;
                } else {
                    fires = 0;
                }
            } else {
                troop->options &= ~TROOP_COUNT;
                fires = 1;
                isLeft = 1;
            }
        } else {
            if (time < troop->lastTime) {
                fires = 1;
            } else {
                fires = 0;
            }
        }

        /* Droids fire from either side and dianogas strike high and low. */
        if (fires) {
            switch (kind) {
            case TROOP_KIND_TROOPER:
                up = 3.75f;
                side = 0.8f;
                ahead = 2.7f;
                break;
            case TROOP_KIND_WHITE_DROID:
                side = 1.3f;
                up = 5.9f;
                ahead = 4.84f;
                if (isLeft) {
                    side = -side;
                }
                break;
            case TROOP_KIND_GOLD_DROID:
                side = 2.0f;
                up = 4.75f;
                ahead = 1.83f;
                if (isLeft) {
                    side = -side;
                }
                break;
            case TROOP_KIND_DIANOGA:
                up = -1.0f;
                side = 0;
                ahead = 2.2f;
                if (isLeft) {
                    up = 3.0f;
                }
                break;
            case TROOP_KIND_LARGE_DIANOGA:
                up = -4.0f;
                side = 0;
                ahead = 8.8f;
                if (isLeft) {
                    up = 12.0f;
                }
                break;
            case TROOP_KIND_WAMPA:
                up = 3.7f;
                side = 1.0f;
                ahead = 2.0f;
                break;
            case TROOP_KIND_GUARD:
                up = 3.7f;
                side = 1.0f;
                ahead = 2.0f;
                break;
            default:
                up = 3.7f;
                side = 1.0f;
                ahead = 2.0f;
                break;
            }
            if (troop->area == 0) {
                area = 0;
            } else {
                area = troop->area;
            }

            /* A shot can stray sideways or up and down; if the angle is too steep, the enemy steps aside instead. */
            SET3(offset, 0.0f, 0.0f, 0.0f);
            SUBTRACT3(way, goal, troop->matrix[3]);
            way[2] -= up;
            ADD_SCALED3(way, way, -side, troop->matrix[0]);
            ADD_SCALED3(way, way, -ahead, troop->matrix[1]);
            /* Before normalization the length of way is the distance from the muzzle to the goal. */
            vec3Normalize(way);
            turn = atan2Degrees(-way[0], way[1]);
            rise = asinDegrees(way[2]);
            spread = BY_DIFFICULTY(4.5, 4.5, 1.0);
            spread += troop->id % 4;
            if (spread > 8.0) {
                spread = 8.0f;
            }
            turnError = RANDOM_SIGNED();
            turn += turnError * spread;
            riseError = RANDOM_SIGNED();
            rise += riseError * spread;
            if (rise < -45.0f || rise > 45.0f) {
                trooperSetState(troop, TROOP_STATE_WALKS);
                troop->options &= ~TROOP_GOES_RIGHT;
                troop->options &= ~TROOP_GOES_LEFT;
                STEP_ASIDE(troop)
                return;
            }
            mat4FromAngles(matrix, turn, rise, 0);
            COPY3(matrix[3], troop->matrix[3]);
            matrix[3][2] += up;
            COPY3(place, matrix[3]);

            /* A blocked shot can make the attacker step aside. */
            hitActor = 0;
            traceDistance = 0;
            if (kind != TROOP_KIND_WAMPA) {
                traceDistance = lineTrace(goal, place, area, &hitActor, &hitArea, 0, 1);
                if (hitActor != 0) {
                    /* guess: the trace reported an actor. The decision below
                     * still uses both distance and the identity of the hit. */
                }
            }
            if (traceDistance <= 0.0 || hitActor == troop->target || troop == gWatchedTrooper) {
                ADD_SCALED3(matrix[3], matrix[3], side, troop->matrix[0]);
                ADD_SCALED3(matrix[3], matrix[3], ahead, troop->matrix[1]);
                if (kind == TROOP_KIND_TROOPER || kind == TROOP_KIND_WHITE_DROID
                    || kind == TROOP_KIND_GOLD_DROID) {
                    pitch = (RANDOM_SIGNED() * 0.2 + 1.0) * 0.5;
                    PLAY(SOUND_BLASTER, 4, pitch, 25000);
                    if (kind == TROOP_KIND_TROOPER) {
                        message.noise.kind = MESSAGE_NOISE;
                        message.noise.position = troop->matrix[3];
                        message.noise.rangeSquared = 8100;
                        actorSendAll(KIND_TROOPER, &message);
                    }
                }

                /* The level and difficulty affect how hard a shot hits. */
                if (gJediDifficulty) {
                    strength = BY_STEP(1.0f, (1.0f - 1.0f) / 2);
                } else if (gLevel < LEVEL_GALL) {
                    strength = BY_STEP(1.0f, (1.0f - 1.0f) / 2);
                } else if (gLevel < LEVEL_SEWERS) {
                    strength = BY_STEP(1.5f, (1.2f - 1.5f) / 2);
                } else {
                    strength = BY_STEP(2, (1.5f - 2.0f) / 2);
                }
                switch (kind) {
                case TROOP_KIND_WHITE_DROID:
                case TROOP_KIND_GOLD_DROID:
                    strength = BY_STEP(1.0f, (1.0f - 1.0f) / 2);
                    break;
                }
                shotFire(matrix, offset, area, gTrooperShots[kind].time, gTrooperShots[kind].speed,
                         gTrooperShots[kind].length, gTrooperShots[kind].strength * strength, gTrooperShots[kind].flags,
                         (Actor *)troop);
            } else {
                trooperSetState(troop, TROOP_STATE_WALKS);
                troop->options &= ~TROOP_GOES_RIGHT;
                troop->options &= ~TROOP_GOES_LEFT;
                STEP_ASIDE(troop)
            }
        }
        troop->lastTime = time;
    } else {
        troop->lastTime = -1.0f;
    }
}

/* Movement and decisions */

/* The angles and the place before them are the same in all actors that move. */
#define POSITION(actor) (((Troop *)(actor))->pose.position)

/* The states in which a swimming or boss dianoga keeps moving. */
#define IS_LIVELY(troop) \
    ((troop)->state == TROOP_STATE_WALKS || (troop)->state == TROOP_STATE_SHOOTS \
     || (troop)->state == TROOP_STATE_FALLS || (troop)->state == TROOP_STATE_DEAD \
     || (troop)->state == TROOP_STATE_AIMS)

/* The point that bends the cable from the place to its end. Uses line for the way out of the middle. */
#define BEND_CABLE(control, end, place) \
    (control)[0] = (place)[0] + (end)[0]; \
    (control)[1] = (place)[1] + (end)[1]; \
    (control)[2] = (place)[2] + (end)[2]; \
    (control)[0] *= 0.5; \
    (control)[1] *= 0.5; \
    (control)[2] *= 0.5; \
    SUBTRACT3(line, end, gDianogaRoomCenter); \
    (control)[0] += (double)line[0]; \
    (control)[1] += (double)line[1]; \
    (control)[2] = ((end)[2] < (place)[2] ? (place)[2] : (end)[2]) + 50.0

/* Decides what a trooper does next.
 * guess: hitDistance, notices, isTame and isShown as variables, the order of the locals, and the zeros
 * spelled 0.f and 0, which IDO keeps apart from 0.0f. */
void trooperUpdate(Troop *troop)
{
    float rangeSquared;
    float dt;
    float facing;
    int isShown;
    Vec3 place;
    Vec3 from;
    Vec3 to;
    Vec3 direction;
    Vec3 goal;
    float hitDistance;
    int wasAlerted;
    int closes;
    int isAlerted;
    int kind;
    int i;
    int otherKind;
    int notices;
    TroopMessage message;
    Actor *hit;
    Area *hitArea;
    int isTame;
    kind = troop->options & TROOP_KIND;
    closes = (troop->options & TROOP_CLOSES) != 0;

    /* After the eye dies, each tentacle waits its turn to fall. */
    if ((troop->options & TROOP_LEADER) || (troop->options & TROOP_MEMBER)) {
        if (!(troop->options & TROOP_STARTED)) {
            return;
        }
        for (i = 0; i < GROUP_SIZE; i++) {
            if (troop->id == gDianogaIds[i]) {
                if (gDianogaDeathTimers[i] > 0.f) {
                    gDianogaDeathTimers[i] -= gFrameSeconds;
                    if (gDianogaDeathTimers[i] < 0.f) {
                        gDianogaDeathTimers[i] = 0.f;
                        if (troop->options & TROOP_MEMBER) {
                            troop->options |= TROOP_LEADERLESS;
                            troop->health = 0;
                            trooperSetState(troop, TROOP_STATE_FALLS);
                        }
                    }
                }
            }
        }
    }
    if (troop->state == TROOP_STATE_AWAY) {
        MAKE_UNTOUCHABLE(troop);
    } else if (IS_ACTIVE(troop)) {
        goal[0] = 0.0f;
        goal[1] = 0.0f;
        goal[2] = 0.0f;

        /* A sidestepping enemy heads across the line to its target. */
        if (troop->target != 0) {
            COPY3(goal, troop->target->matrix[3]);
            troop->options &= ~TROOP_SIDESTEPS;
            if ((troop->options & TROOP_GOES_RIGHT) || (troop->options & TROOP_GOES_LEFT)) {
                direction[0] = goal[0] - troop->matrix[3][0];
                direction[1] = goal[1] - troop->matrix[3][1];
                direction[2] = goal[2] - troop->matrix[3][2];
                vec3Normalize(direction);
                if (troop->options & TROOP_GOES_RIGHT) {
                    goal[0] = direction[1];
                    goal[1] = -direction[0];
                } else {
                    goal[0] = -direction[1];
                    goal[1] = direction[0];
                }
                goal[2] = 0.0f;
                vec3AddScaled(goal, troop->matrix[3], 30.0f, goal);
                troop->options |= TROOP_SIDESTEPS;
            }
        }
        if (kind == TROOP_KIND_DIANOGA) {
            troop->options &= ~TROOP_GOES_RIGHT;
            troop->options &= ~TROOP_GOES_LEFT;
        }

        /* Recent hits sway a wampa's choice between Dash and other enemies. */
        if (kind == TROOP_KIND_WAMPA) {
            float distanceSquared;
            float best;
            Troop *other;

            other = (Troop *)gHumans;
            distanceSquared = vec3DistanceSquared(troop->matrix[3], other->matrix[3]);
            if (gPreviousTime - gWampaHitByPlayerTime < 15.0) {
                distanceSquared *= 0.1;
            }
            troop->target = (Actor *)other;
            best = distanceSquared;
            for (i = 0; i < gTrooperList.count; i++) {
                other = TROOP(i);
                if (troop != other) {
                    otherKind = other->options & TROOP_KIND;
                    if (IS_ACTIVE(other) && other != 0 && other->radius > 0) {
                        distanceSquared = vec3DistanceSquared(troop->matrix[3], other->matrix[3]);
                        if (otherKind == TROOP_KIND_WAMPA) {
                            if (gPreviousTime - gWampaHitByPlayerTime < 15.0
                                || gPreviousTime - gWampaHitByTrooperTime < 15.0) {
                                distanceSquared *= 200.0;
                            } else {
                                distanceSquared *= 1.5;
                            }
                        } else if (gPreviousTime - gWampaHitByTrooperTime < 15.0) {
                            distanceSquared *= 0.1;
                        }
                        if ((otherKind != TROOP_KIND_WAMPA || !secretIsUnlocked(SECRET_WAMPAS))
                            && distanceSquared < best) {
                            best = distanceSquared;
                            troop->target = (Actor *)other;
                        }
                    }
                }
            }
        }

        /* The player can steer the enemy under the cheat camera and make it attack. */
        if (troop == gWatchedTrooper) {
            if (troop->state == TROOP_STATE_FALLS || troop->state == TROOP_STATE_DEAD) {
                gWatchedTrooper = 0;
            } else {
                if (gWatchedShootTime >= 0.0) {
                    gWatchedShootTime -= gFrameSeconds;
                }
                if (HELD(forward) || HELD(left) || HELD(right)) {
                    if (troop->state != TROOP_STATE_WALKS) {
                        trooperSetState(troop, TROOP_STATE_WALKS);
                    }
                } else if (HELD(back)) {
                    if (troop->state != TROOP_STATE_SHOOTS) {
                        trooperSetState(troop, TROOP_STATE_SHOOTS);
                        gWatchedShootTime = RANDOM_RANGE(1.0, 2.0);
                    }
                } else if (troop->state != TROOP_STATE_WAITS) {
                    trooperSetState(troop, TROOP_STATE_WAITS);
                }
            }
        }
        dt = gFrameSeconds;
        switch (troop->state) {
        case TROOP_STATE_FROZEN:
            troop->time -= dt;
            if (troop->time <= 0.0f) {
                trooperSetState(troop, TROOP_STATE_AIMS);
            }
            break;
        case TROOP_STATE_WAITS:
            /* A waiting enemy wakes when it spots Dash or was alerted; a trooper also raises the alarm for others. */
            troop->time -= dt;
            if (troop->time <= 0.0f && troop != gWatchedTrooper) {
                wasAlerted = (troop->options & TROOP_ALERTED) != 0;
                troop->options &= ~TROOP_ALERTED;
                troop->target = actorGet(KIND_HUMAN, 0);
                isAlerted = 0;
                if (wasAlerted) {
                    isAlerted = 1;
                }
                notices = trooperNoticesTarget(troop);
                if (notices) {
                    isAlerted = 1;
                }
                if (isAlerted) {
                    if (kind == TROOP_KIND_TROOPER) {
                        message.noise.kind = MESSAGE_NOISE;
                        message.noise.position = troop->matrix[3];
                        message.noise.rangeSquared = 8100;
                        actorSendAll(KIND_TROOPER, &message);
                        COPY3(from, troop->matrix[3]);
                        COPY3(to, troop->target->matrix[3]);
                        from[2] += 4.0;
                        to[2] += 4.0;
                        gRaysHitBacks = 1;
                        hitDistance = lineTrace(from, to, troop->area, &hit, &hitArea, 0, 0);
                        gRaysHitBacks = 0;
                        if (hitDistance <= 0.0) {
                            soundPlayAt(randomNumber() % 6U + SOUND_TROOPER_ALERT, 4, RANDOM_PITCH(0.9, 1.1), 32000,
                                        troop->matrix[3], 0);
                        }
                    }
                    if (closes) {
                        trooperSetState(troop, TROOP_STATE_WALKS);
                    } else {
                        trooperSetState(troop, TROOP_STATE_AIMS);
                    }
                } else {
                    trooperSetState(troop, TROOP_STATE_WAITS);
                }
            }
            break;
        case TROOP_STATE_AIMS:
            facing = trooperFaceGoal(troop, 1, goal);
            COPY3(place, troop->target->matrix[3]);
            rangeSquared = vec2DistanceSquared(place, troop->matrix[3]);
            troop->time -= dt;
            if (troop->time <= 0.0f && viewReaches(rangeSquared, 0.8f) && facing > 0.98f) {
                trooperSetState(troop, TROOP_STATE_SHOOTS);
            }
            break;
        case TROOP_STATE_WALKS:
            /* A walking enemy turns toward its goal and looks for a chance to fire. */
            troop->options &= ~TROOP_FACES;
            facing = trooperFaceGoal(troop, 1, goal);
            if (facing > 0.9) {
                troop->options |= TROOP_FACES;
            }
            COPY3(place, goal);
            rangeSquared = vec2DistanceSquared(place, troop->matrix[3]);
            troop->time -= dt;
            if (troop->time <= 0.0f) {
                if (rangeSquared < troop->stayRangeSquared && viewReaches(rangeSquared, 0.8f)) {
                    if (facing > 0.98f) {
                        trooperSetState(troop, TROOP_STATE_SHOOTS);
                    }
                } else {
                    if (rangeSquared < troop->fireRangeSquared && viewReaches(rangeSquared, 0.8f)) {
                        if (facing > 0.98f) {
                            trooperSetState(troop, TROOP_STATE_SHOOTS);
                        }
                    }
                    if ((rangeSquared > troop->sight || !closes) && facing > 0.98f) {
                        trooperSetState(troop, TROOP_STATE_AIMS);
                    }
                }
            }
            break;
        case TROOP_STATE_SHOOTS:
            trooperFaceGoal(troop, 1, goal);
            isTame = secretIsUnlocked(SECRET_WAMPAS);
            if (isTame && kind == TROOP_KIND_WAMPA && troop->target->kind == KIND_HUMAN) {
                trooperSetState(troop, TROOP_STATE_WAITS);
            } else {
                /* The player-controlled enemy aims ahead while others aim at the target. */
                COPY3(place, troop->target->matrix[3]);
                place[2] += (troop->target->bottom + troop->target->top) * 0.5f;
                actionStartIndexed(TROOP_ACTION_SHOOT, ACTION_AGAIN, &troop->action, &troop->motion,
                                   gTrooperActionTables[kind]);
                if (troop == gWatchedTrooper) {
                    vec3AddScaled(place, troop->matrix[3], 10.0f, troop->matrix[1]);
                    place[2] += 3.5;
                }
                trooperShoot(troop, place, kind);
                if (troop != gWatchedTrooper) {
                    rangeSquared = vec2DistanceSquared(place, troop->matrix[3]);
                    troop->time -= dt;
                    if (troop->time <= 0.0f) {
                        /* guess: the flag. The tests are in the original, but nothing depends on them. */
                        isShown = 1;
                        if (troop->area == 0) {
                            isShown = 0;
                        }
                        if (!(troop->home != 0 && IS_ACTIVE(troop))) {
                            isShown = 0;
                        }
                        if (isShown) {
                        }
                        if (rangeSquared > troop->stayRangeSquared) {
                            trooperSetState(troop, TROOP_STATE_WALKS);
                        } else {
                            troop->time = RANDOM() * 0.5f + 0.1f;
                        }
                    }
                }
            }
            break;
        case TROOP_STATE_HIT:
            troop->time -= dt;
            if (troop->time <= 0.0f) {
                if (troop->health > 0.0f) {
                    trooperSetState(troop, TROOP_STATE_AIMS);
                    troop->target = actorGet(KIND_HUMAN, 0);
                } else {
                    trooperSetState(troop, TROOP_STATE_FALLS);
                }
            }
            break;
        case TROOP_STATE_FALLS:
            troop->time -= dt;
            if (troop->time <= 0.0f) {
                trooperSetState(troop, TROOP_STATE_DEAD);
            }
            break;
        case TROOP_STATE_DEAD:
            troop->motion.state = MOTION_STOP;
            break;
        case TROOP_STATE_AWAY:
            troop->motion.state = MOTION_STOP;
            break;
        default:
            trooperSetState(troop, TROOP_STATE_WAITS);
            break;
        }
    }
}

/* An empty routine that nothing calls. guess: the parameters. The original stores two. */
void func_800B39DC(Troop *troop, int unused)
{
}

/* Is another trooper that aims, walks or shoots in the way? The original has no return statement: the result
 * is what stays in the register of isBlocked. */
int trooperIsBlocked(const Troop *troop)
{
    int i;
    Troop *other;
    float limit;
    float distanceSquared;
    int isBlocked;
    Vec3 offset;

    limit = troop->radius;
    limit *= limit;
    limit *= 5.0;
    isBlocked = 0;
    for (i = 0; i < gTrooperList.count && !isBlocked; i++) {
        other = TROOP(i);
        if (other != troop) {
            if (other->state == TROOP_STATE_AIMS || other->state == TROOP_STATE_WALKS
                || other->state == TROOP_STATE_SHOOTS) {
                offset[0] = other->matrix[3][0] - troop->matrix[3][0];
                offset[1] = other->matrix[3][1] - troop->matrix[3][1];
                offset[2] = other->matrix[3][2] - troop->matrix[3][2];
                distanceSquared = offset[0] * offset[0] + offset[1] * offset[1];
                if (distanceSquared < limit
                    && offset[0] * troop->matrix[1][0] + offset[1] * troop->matrix[1][1] > 0.0f) {
                    isBlocked = 1;
                }
            }
        }
    }
}

/* Moves a trooper and turns it.
 * guess: the order of the locals. These hold a value that is used, but the code is the same without them:
 * impact, chance, pitch, targetDistance, swing, touchRadius, isTouched, isBlocked, isTame, canFall,
 * isNear, placeDistance, moveSquared.
 * guess: the constants spelled 4.f, 0.f, 180.0 and 0, which IDO keeps apart from 4.0f, 180.0f and 0.0f. */
void trooperUpdateLate(Troop *troop)
{
    Pose old;
    Vec3 forward;
    Vec3 change;
    Vec3 point;
    Vec3 ground;
    float height;
    float angle;
    float phase;
    float drop;
    float fade;
    float impact;
    Vec3 line;
    Vec3 control;
    float lift;
    float reach;
    float swap;
    float chance;
    float pitch;
    float above;
    float targetDistanceSquared;
    float distanceSquared;
    float swing;
    Vec3 step;
    Vec3 moved;
    Vec3 offset;
    Vec3 direction;
    int j;
    int i;
    TroopMessage message;
    Mat4 bodyMatrix;
    Mat4 turned;
    int closes;
    float touchRadius;
    float testRadius;
    float hitDistance;
    int isTouched;
    int isBlocked;
    float limit;
    float radius;
    Actor *hit;
    Vec3 push;
    Vec3 before;
    int isTame;
    float highest;
    float lowest;
    float sine;
    float cosine;
    int kind;
    int flags;
    int isPressed;
    int onPlatform;
    int canFall;
    float speed;
    int isNear;
    float length;
    Area *oldArea;
    Node *node;
    Mat4 m;
    Vec3 place;
    float placeDistanceSquared;
    short *members;

    COPY3(before, troop->matrix[3]);
    closes = (troop->options & TROOP_CLOSES) != 0;

    /* Before the fight, the eye and tentacles wait above the center of the room. */
    if ((troop->options & TROOP_LEADER || troop->options & TROOP_MEMBER) && !(troop->options & TROOP_STARTED)) {
        COPY3(line, gDianogaRoomCenter);
        line[2] += 30.0;
        COPY3(troop->pose.position, line);
        COPY3(troop->matrix[3], line);
        j = troop->id % GROUP_SIZE;
        BEND_CABLE(control, gDianogaAnchors[j], troop->pose.position);
        COPY3(line, gDianogaAnchors[j]);
        line[2] += 20.0;
        shotAddBeamCurve(troop->pose.position, line, control, 6, 1.0f);
        return;
    }
    if (troop->state == TROOP_STATE_AWAY) {
        MAKE_UNTOUCHABLE(troop);
    } else if (IS_ACTIVE(troop)) {
        offset[0] = 0.0f;
        offset[1] = 0.0f;
        offset[2] = 0.0f;
        kind = troop->options & TROOP_KIND;
        COPY_MATRIX(troop->place, troop->matrix);
        if (troop->state == TROOP_STATE_FROZEN) {
            troop->motion.state |= MOTION_HELD;
        } else {
            troop->motion.state &= ~MOTION_HELD;
        }

        /* A tame wampa stops walking when it gets close to Dash. */
        if (troop->state == TROOP_STATE_WALKS && !(troop->options & TROOP_STAYS)) {
            actionStartIndexed(TROOP_ACTION_WALK, 0, &troop->action, &troop->motion,
                               gTrooperActionTables[kind]);
            isTame = secretIsUnlocked(SECRET_WAMPAS);
            if (isTame && kind == TROOP_KIND_WAMPA && troop->target != 0 && troop->target->kind == KIND_HUMAN) {
                targetDistanceSquared = vec3DistanceSquared(troop->matrix[3], troop->target->matrix[3]);
                if (targetDistanceSquared < 36.0) {
                    trooperSetState(troop, TROOP_STATE_WAITS);
                }
            }
        }
        troop->options &= ~TROOP_STAYS;
        actionUpdateIndexed(&troop->action, &troop->motion, gTrooperActionTables[kind]);
        if (troop == gWatchedTrooper || closes
            || (troop->state != TROOP_STATE_WAITS && troop->state != TROOP_STATE_AIMS
                && troop->state != TROOP_STATE_SHOOTS)
            || (IS_ACTIVE(troop) && troop->state == TROOP_STATE_WAITS)) {
            motionUpdate(&troop->motion);
            kind = troop->options & TROOP_KIND;
            if (kind == TROOP_KIND_WAMPA && IS_SOLID(troop)) {
                node = troop->node;
                if (node != 0) {
                    node = nodeGetChild(node, 0);
                }
                if (node != 0) {
                    node = nodeGetChild(node, 0);
                }
                if (node != 0) {
                    node = nodeGetChild(node, 0);
                }
                if (node != 0) {
                    node = nodeGetChild(node, 0);
                }
                if (node != 0) {
                    nodeGetMatrix(node, m);
                    mat4ScaleFirst(m, 1.0f, 1.0f, 0.8f, m);
                    nodeSetMatrix(node, m);
                    node = nodeGetChild(node, 2);
                    if (node != 0) {
                        nodeGetMatrix(node, m);
                        mat4RotateFirst(m, 20.0f, 1.0f, 0.0f, 0.0f, m);
                        nodeSetMatrix(node, m);
                    }
                }
            }
        }

        /* The motion of the body in the animation carries the enemy across the floor. */
        if (troop->body != 0 && troop->motion.state != 0) {
            nodeGetMatrix(troop->body, bodyMatrix);
            offset[0] = bodyMatrix[3][0] * (1.0f / troop->motion.current->scale);
            offset[1] = bodyMatrix[3][1] * (1.0f / troop->motion.current->scale);
            offset[2] = bodyMatrix[3][2] * (1.0f / troop->motion.current->scale);
            SUBTRACT3(step, troop->bodyOffset, offset);
            COPY3(troop->bodyOffset, offset);
            SET3(moved, 0.0f, 0.0f, 0.0f);
            ADD_SCALED3(moved, moved, step[0], troop->matrix[0]);
            ADD_SCALED3(moved, moved, step[1], troop->matrix[1]);
            bodyMatrix[3][0] = 0.0f;
            bodyMatrix[3][1] = 0.0f;
            nodeSetMatrix(troop->body, bodyMatrix);
        } else {
            moved[0] = 0.0f;
            moved[1] = 0.0f;
            moved[2] = 0.0f;
        }
        COPY3(old.position, troop->pose.position);
        COPY3(old.angles, troop->pose.angles);
        if (troop->state == TROOP_STATE_WALKS) {
            speed = 5.0f;
        } else {
            speed = 0.0f;
        }
        if (kind == TROOP_KIND_WAMPA) {
            troop->top = 8.0f;
            speed *= 0.7;
        }
        if (kind == TROOP_KIND_DIANOGA) {
            speed *= 1.6;
        }

        /* A dying enemy can tumble over a ledge that would stop a walking one. */
        if (kind != TROOP_KIND_DIANOGA && kind != TROOP_KIND_LARGE_DIANOGA) {
            if (troop->state == TROOP_STATE_FALLS) {
                if (troop->fallSpeed > -1.0f && (canFall = trooperWayIsClosed(troop, 1))) {
                    speed = 10.0f;
                    if (!(troop->options & TROOP_SCREAMS))
                        switch (kind) {
                        case TROOP_KIND_WAMPA:
                        case TROOP_KIND_WHITE_DROID:
                        case TROOP_KIND_GOLD_DROID:
                            break;
                        default:
                        troop->options |= TROOP_SCREAMS;
                        chance = RANDOM();
                        if (chance < 0.5) {
                            pitch = RANDOM_PITCH(0.95, 1.05);
                            soundPlayAt(SOUND_SCREAM, 4, pitch, 32000, troop->matrix[3], 0);
                        }
                        }
                }
            } else if (speed > 0.0f && trooperWayIsClosed(troop, 0)) {
                if (kind == TROOP_KIND_WAMPA) {
                    speed = 0;
                    trooperSetState(troop, TROOP_STATE_WALKS);
                    troop->options |= TROOP_STAYS;
                    if (troop->options & TROOP_FACES) {
                        troop->options &= ~TROOP_GOES_RIGHT;
                        troop->options &= ~TROOP_GOES_LEFT;
                        chance = RANDOM();
                        if (chance < 0.5) {
                            chance = RANDOM();
                            if (chance < 0.5) {
                                troop->options |= TROOP_GOES_RIGHT;
                            } else {
                                troop->options |= TROOP_GOES_LEFT;
                            }
                        }
                    }
                } else {
                    speed = 0;
                    trooperSetState(troop, TROOP_STATE_AIMS);
                }
            }
        }

        /* An enemy stops if another stands in its way. */
        isBlocked = trooperIsBlocked(troop);
        if (isBlocked) {
            speed = 0.0f;
            moved[0] = 0.0f;
            moved[1] = 0.0f;
            moved[2] = 0.0f;
            troop->options |= TROOP_STAYS;
        }
        if (troop->target != 0 && troop != gWatchedTrooper) {
            COPY3(place, troop->target->matrix[3]);
            placeDistanceSquared = vec2DistanceSquared(place, troop->matrix[3]);
            isNear = viewReaches(placeDistanceSquared, 0.8f);
            if (!isNear) {
                return;
            }
        }
        mat4GetRowVec3(troop->matrix, 1, forward);
        vec3AddScaled(troop->pose.position, old.position, speed * gFrameSeconds, forward);
        ADD3(troop->pose.position, troop->pose.position, moved);
        COPY3(point, troop->pose.position);
        if (kind == TROOP_KIND_WAMPA) {
            if (offset[2] > 3.2f) {
                point[2] += offset[2] - 1.0f;
            } else {
                point[2] += 2.0f;
            }
            radius = 2.8f;
        } else if (kind == TROOP_KIND_WHITE_DROID) {
            point[2] += 2.5f;
            radius = 3.4f;
        } else {
            point[2] += 2.0f;
            radius = 2.8f;
        }
        if (troop->state == TROOP_STATE_DEAD) {
            radius = 0.0f;
        } else if (troop->state == TROOP_STATE_FALLS) {
            if (troop->time < 2.0f) {
                radius *= troop->time;
            } else {
                fade = 3.0f - troop->time;
                radius *= fade + 1.0f;
            }
        }
        if (IS_SOLID(troop) && kind != TROOP_KIND_WAMPA) {
            troop->radius = radius;
        }
        onPlatform = 1;
        oldArea = troop->area;
        troop->area = areaPutOnFloor(troop->area, point, ground, &onPlatform, 0);

        /* Overlapping actors push the enemy back; a tentacle touching Dash also hurts him and retreats. */
        if (troop->state != TROOP_STATE_WAITS) {
            troop->pose.position[2] += offset[2];
            troop->kind = KIND_HIDDEN;
            hitDistance = actorOverlap((Actor *)troop, push, &hit, 0);
            if (hitDistance > 0.f) {
                if (troop->state == TROOP_STATE_WALKS) {
                    troop->time = 0;
                }
                if (speed > 0.f || hit->kind != KIND_HUMAN) {
                    vec3Scale(push, hitDistance, push);
                    vec3Add(troop->pose.position, troop->pose.position, push);
                }
                if (troop->options & TROOP_MEMBER && hit->kind == KIND_HUMAN) {
                    AmountMessage damage;

                    damage.kind = MESSAGE_SPIKE_DAMAGE;
                    damage.amount = 10.0f;
                    actorSend(hit, &damage);
                    troop->options |= TROOP_RETREATS;
                    troop->retreatTime = RANDOM_RANGE(5.0, 15.0);
                }
            }
            troop->kind = KIND_TROOPER;

            /* Walls, blocks and crates can push the enemy off course. */
            flags = PUSH_WITH_CHILDREN | PUSH_KEEP_HEIGHT;
            if (kind == TROOP_KIND_DIANOGA || kind == TROOP_KIND_LARGE_DIANOGA) {
                flags = PUSH_WITH_CHILDREN;
            }
            touchRadius = radius * 1.1f;
            testRadius = touchRadius;
            if (kind == TROOP_KIND_DIANOGA || kind == TROOP_KIND_LARGE_DIANOGA
                || troop->state != TROOP_STATE_WALKS) {
                testRadius = 0;
            }
            if (kind != TROOP_KIND_DIANOGA && kind != TROOP_KIND_LARGE_DIANOGA
                && troop->state == TROOP_STATE_FALLS) {
                gSpheresHitBacks = 0;
            }
            isTouched = areaPushOut(troop->area, troop->pose.position, radius, testRadius, flags, troop);
            gSpheresHitBacks = 1;
            if (isTouched && (troop->options & TROOP_LEADER || troop->options & TROOP_MEMBER)) {
                troop->options |= TROOP_RETREATS;
                troop->retreatTime = RANDOM_RANGE(5.0, 15.0);
            }
            if (speed != 0.0) {
                blockPushSphereAll(troop->area, troop->pose.position, troop->pose.position, touchRadius,
                                   &isPressed, (Actor *)troop);
                boxPushSphere(troop->area, troop->pose.position, radius, &isPressed);
            }
            troop->pose.position[2] -= offset[2];
        }
        if (point[2] > -200.0) {
            height = troop->pose.position[2] - point[2];
            if (!(troop->options & TROOP_LEADER) && !(troop->options & TROOP_MEMBER)) {
                if (oldArea == troop->area && troop->retreatTime > ground[2] && ground[2] > -850.0f
                    && troop->retreatTime > -850.0f) {
                    drop = troop->retreatTime - ground[2];
                    troop->pose.position[2] -= drop;
                    height -= drop;
                }
                troop->retreatTime = ground[2];
            }
            if (height > 0.02f) {
                if (kind == TROOP_KIND_DIANOGA || kind == TROOP_KIND_LARGE_DIANOGA) {
                    troop->top = 3.0f;
                    troop->bottom = -3.0f;
                    if (troop->options & TROOP_LEADER || troop->options & TROOP_MEMBER) {
                        for (i = 0; i < GROUP_SIZE && troop->id != gDianogaIds[i]; i++) {
                        }
                        troop->fallSpeed = 0.0f;
                        if (troop->target != 0) {
                            if (troop->options & TROOP_RETREATS) {
                                troop->retreatTime -= gFrameSeconds;
                                if (troop->retreatTime > 15.0 || troop->retreatTime < 0.0) {
                                    troop->retreatTime = RANDOM_RANGE(5.0, 15.0);
                                    troop->options &= ~TROOP_RETREATS;
                                }
                            }

                            /* The eye swims at different depths as it loses health. */
                            if (troop->options & TROOP_LEADER) {
                                troop->hitRadius = 8.0f;
                                troop->radius = 8.0f;
                                if (troop->health > BY_DIFFICULTY(400.0, 450.0, 500.0) * 0.8) {
                                    highest = 126.0f;
                                } else if (troop->health > BY_DIFFICULTY(400.0, 450.0, 500.0) * 0.6) {
                                    highest = 60.0f;
                                } else if (troop->health > BY_DIFFICULTY(400.0, 450.0, 500.0) * 0.4) {
                                    highest = 100.0f;
                                } else if (troop->health > BY_DIFFICULTY(400.0, 450.0, 500.0) * 0.2) {
                                    highest = 60.0f;
                                } else {
                                    highest = 100.0f;
                                }
                                lowest = highest - 10.0f;
                            } else if (troop->options & TROOP_MEMBER) {
                                highest = 122.0f;
                                lowest = -2000.0f;
                            }

                            /* Tentacles sway toward Dash or pull back; the eye stays across the center from him. */
                            direction[0] = POSITION(troop->target)[0] - troop->pose.position[0];
                            direction[1] = POSITION(troop->target)[1] - troop->pose.position[1];
                            direction[2] = POSITION(troop->target)[2] - troop->pose.position[2];
                            distanceSquared = direction[0] * direction[0] + direction[1] * direction[1]
                                              + direction[2] * direction[2];
                            vec3Normalize(direction);
                            if (troop->options & TROOP_LEADER && distanceSquared < 1600.0) {
                                troop->options |= TROOP_RETREATS;
                            }
                            if (troop->options & TROOP_RETREATS) {
                                if (i < GROUP_SIZE) {
                                    direction[0] = gDianogaAnchors[i][0] - troop->pose.position[0];
                                    direction[1] = gDianogaAnchors[i][1] - troop->pose.position[1];
                                    direction[2] = gDianogaAnchors[i][2] - troop->pose.position[2];
                                    vec3Normalize(direction);
                                    direction[2] = direction[2] < 0.0f ? -direction[2] : direction[2];
                                    vec3Scale(direction, 40.0 * gFrameSeconds, direction);
                                }
                            } else {
                                vec3Scale(direction, 20.0 * gFrameSeconds, direction);
                            }
                            phase = troop->id % GROUP_SIZE / 5.0 * 75.0;
                            swing = phase + gPreviousTime * 360.0 * 0.3;
                            sinCosDegrees(swing, &sine, &cosine);
                            direction[0] += 0.6 * sine;
                            swing = phase + gPreviousTime * 360.0 * 0.2;
                            sinCosDegrees(swing, &sine, &cosine);
                            direction[1] += 0.4 * sine;
                            swing = phase + gPreviousTime * 360.0 * 0.1;
                            sinCosDegrees(swing, &sine, &cosine);
                            direction[2] += 2.0 * sine;
                            if (IS_LIVELY(troop)) {
                                ADD3(troop->pose.position, troop->pose.position, direction);
                                if (troop->pose.position[2] > highest) {
                                    troop->pose.position[2] -= 5.0 + gFrameSeconds;
                                    if (troop->pose.position[2] < highest) {
                                        troop->pose.position[2] = highest;
                                    }
                                }
                                if (troop->pose.position[2] < lowest) {
                                    troop->pose.position[2] += 5.0 + gFrameSeconds;
                                    if (troop->pose.position[2] > lowest) {
                                        troop->pose.position[2] = lowest;
                                    }
                                }
                                if (troop->options & TROOP_LEADER) {
                                    vec3Subtract(line, gDianogaRoomCenter, POSITION(troop->target));
                                    line[2] = 0.0f;
                                    vec3Normalize(line);
                                    troop->pose.position[0] = gDianogaRoomCenter[0];
                                    troop->pose.position[1] = gDianogaRoomCenter[1];
                                    vec3AddScaled(troop->pose.position, troop->pose.position, 20.0f, line);
                                }
                            }

                            /* The current pulls Dash down in a spiral until the dianoga can eat him. */
                            if (troop->options & TROOP_LEADER) {
                                Human *human = (Human *)troop->target;

                                if (human->flags & HUMAN_UNDER_WATER) {
                                    message.kind = MESSAGE_SWIRL;
                                    actorSend((Actor *)human, &message);
                                    COPY3(line, gDianogaRoomCenter);
                                    line[0] -= human->pose.position[0];
                                    line[1] -= human->pose.position[1];
                                    line[2] = 0.0f;
                                    if (line[0] * line[0] + line[1] * line[1] + line[2] * line[2] > 9.0) {
                                        vec3Normalize(line);
                                        vec3AddScaled(human->pose.position, human->pose.position,
                                                      6.0 * gFrameSeconds, line);
                                        vec3AddScaled(human->matrix[3], human->matrix[3],
                                                      6.0 * gFrameSeconds, line);
                                        swap = line[0];
                                        line[0] = -line[1];
                                        line[1] = swap;
                                        line[2] = 0.0f;
                                        vec3AddScaled(human->pose.position, human->pose.position,
                                                      ((DIFFICULTY - 1) * 4.f + 2.0f) * gFrameSeconds, line);
                                        vec3AddScaled(human->matrix[3], human->matrix[3],
                                                      ((DIFFICULTY - 1) * 4.f + 2.0f) * gFrameSeconds, line);
                                    } else if (human->pose.position[2] < gDianogaRoomCenter[2] + 2.0f) {
                                        pitch = RANDOM_PITCH(0.4, 0.6);
                                        soundPlay(SOUND_DIANOGA, 4, pitch, 32700, 0);
                                        message.damage.kind = MESSAGE_EATEN;
                                        message.damage.amount = 100000.0f;
                                        actorSend((Actor *)human, &message);
                                    }
                                    human->pose.position[2] -= gFrameSeconds * 0.5;
                                    human->matrix[3][2] -= gFrameSeconds * 0.5;
                                }
                            }
                        }
                    } else {
                        /* A lone dianoga swims up or down to follow its target. */
                        troop->fallSpeed = 0.0f;
                        if (troop->target != 0) {
                            reach = 3.0f;
                            lift = 0.0f;
                            lift = POSITION(troop->target)[2] + 4.0 + lift - troop->pose.position[2];
                            if (lift < -reach) {
                                lift = -reach;
                            }
                            if (lift > reach) {
                                lift = reach;
                            }
                            if (!IS_SOLID(troop)) {
                                lift = -5.0f;
                            }
                            if (IS_LIVELY(troop)) {
                                troop->pose.position[2] += lift * gFrameSeconds;
                                if (troop->pose.position[2] > -16.0f) {
                                    troop->pose.position[2] = -16.0f;
                                }
                            }
                        }
                        if (troop->pose.position[2] < point[2]) {
                            troop->pose.position[2] = point[2];
                        }
                    }
                } else {
                    /* Enemies on foot fall until they reach the floor. */
                    troop->fallSpeed += gFrameSeconds * 30.0;
                    troop->pose.position[2] -= gFrameSeconds * troop->fallSpeed;
                    if (troop->pose.position[2] < point[2]) {
                        /* Original bug: fallSpeed is positive, so impact is negative and never > 37. */
                        impact = -troop->fallSpeed;
                        if (impact > 37.0f) {
                            if (impact > 60.0f) {
                                troop->health = 0.0f;
                            } else {
                                troop->health += 4.0f * (troop->fallSpeed - 37.0f);
                            }
                            if (troop->health > 0.0f) {
                                trooperSetState(troop, TROOP_STATE_HIT);
                            } else {
                                trooperSetState(troop, TROOP_STATE_FALLS);
                            }
                        }
                        troop->pose.position[2] = point[2];
                        troop->fallSpeed = 0.0f;
                    }
                }
            } else if (height < 0.02f) {
                troop->fallSpeed = 0.0f;
                troop->pose.position[2] += gFrameSeconds * 40.0;
                if (troop->pose.position[2] > point[2]) {
                    troop->pose.position[2] = point[2];
                }
            }
        }

        /* Each enemy turns smoothly toward its target, or follows left and right under the cheat camera. */
        angle = troop->turn - old.angles[0];
        for (; angle < -180.0; angle += 360.0) {
        }
        for (; angle > 180.0; angle -= 360.0) {
        }
        if (troop->state != TROOP_STATE_SHOOTS || kind != TROOP_KIND_TROOPER) {
            if (angle > 40.0) {
                angle = 40.0f;
            }
            if (angle < -40.0) {
                angle = -40.0f;
            }
        }
        troop->pose.angles[0] = old.angles[0] + angle;
        troop->pose.angles[1] = 0.0f;
        troop->pose.angles[2] = 0.0f;
        if (troop == gWatchedTrooper) {
            if (HELD(right)) {
                angle = -40.0f;
            } else if (HELD(left)) {
                angle = 40.0f;
            } else {
                angle = 0.0f;
            }
            troop->pose.angles[0] = old.angles[0] + angle;
        }
        for (j = 0; j < 3; j++) {
            change[j] = troop->pose.angles[j] - old.angles[j];
            if (change[j] > 180.0f) {
                change[j] -= 360.0f;
            }
            if (change[j] < -180.0f) {
                change[j] += 360.0f;
            }
            if (j == 2) {
                change[j] *= 4.00f;
            } else {
                change[j] *= 4.00f;
            }
            troop->pose.angles[j] = old.angles[j] + change[j] * gFrameSeconds;
        }

        /* The eye and tentacles can only reach so far from the center of the room. */
        if ((troop->options & TROOP_LEADER || troop->options & TROOP_MEMBER) && troop->options & TROOP_STARTED) {
            members = gDianogaIds;
            for (j = 0; j < GROUP_SIZE && troop->id != members[j]; j++) {
            }
            if (j < GROUP_SIZE) {
                line[0] = troop->pose.position[0] - gDianogaRoomCenter[0];
                line[1] = troop->pose.position[1] - gDianogaRoomCenter[1];
                line[2] = troop->pose.position[2] - gDianogaRoomCenter[2];
                above = line[2];
                line[2] = 0.0f;
                length = vec3Length(line);
                vec3Normalize(line);
                if (troop->options & TROOP_LEADER) {
                    limit = 25.0f;
                }
                if (troop->options & TROOP_MEMBER) {
                    limit = 35.0f;
                    limit += 0.2 * above;
                    if (above > 81.0f) {
                        limit += 5.0f * (above - 81.0f);
                    }
                    if (limit > 60.0) {
                        limit = 60.0f;
                    }
                }
                if (length > limit) {
                    troop->pose.position[0] = gDianogaRoomCenter[0] + line[0] * limit;
                    troop->pose.position[1] = gDianogaRoomCenter[1] + line[1] * limit;
                    troop->pose.position[2] = gDianogaRoomCenter[2] + line[2] * limit;
                    troop->options |= TROOP_RETREATS;
                    troop->retreatTime = RANDOM_RANGE(5.0, 15.0);
                }
                troop->pose.position[2] = gDianogaRoomCenter[2] + above;
                BEND_CABLE(control, gDianogaAnchors[j], troop->pose.position);
                shotAddBeamCurve(troop->pose.position, gDianogaAnchors[j], control, 6, 1.0f);
            }
        }

        /* The gold droid skips the half turn that lines up the other bodies. */
        mat4FromPose(troop->matrix, &troop->pose);
        if (troop->body != 0) {
            if (kind == TROOP_KIND_GOLD_DROID) {
                mat4FromAngles(bodyMatrix, 0.0f, 0.0f, 0.0f);
            } else {
                mat4FromAngles(bodyMatrix, 180.0, 0.0f, 0.0f);
            }
            bodyMatrix[3][2] += troop->motion.heightOffset;
            bodyMatrix[3][2] -= 5.5;
            mat4FromAngles(turned, troop->pose.angles[0], troop->pose.angles[1], troop->pose.angles[2]);
            mat4PostMultiply(bodyMatrix, turned);
            bodyMatrix[3][2] += 5.5;
            bodyMatrix[3][0] += troop->pose.position[0];
            bodyMatrix[3][1] += troop->pose.position[1];
            bodyMatrix[3][2] += troop->pose.position[2];
            COPY_MATRIX(troop->place, bodyMatrix);
        } else {
            COPY_MATRIX(troop->place, troop->matrix);
        }
        propPutAt(troop->home, troop->matrix[3], troop->area);

        /* An enemy making little headway may try a step to one side. */
        if (kind != TROOP_KIND_DIANOGA && troop->state == TROOP_STATE_WALKS && troop->options & TROOP_FACES) {
            float way;
            float moveSquared;

            way = speed * gFrameSeconds * 0.5;
            way *= way;
            moveSquared = vec3DistanceSquared(before, troop->matrix[3]);
            if (moveSquared < way) {
                troop->options |= TROOP_STAYS;
                troop->options &= ~TROOP_GOES_RIGHT;
                troop->options &= ~TROOP_GOES_LEFT;
                chance = RANDOM();
                if (chance < 0.5) {
                    chance = RANDOM();
                    if (chance < 0.5) {
                        troop->options |= TROOP_GOES_RIGHT;
                    } else {
                        troop->options |= TROOP_GOES_LEFT;
                    }
                }
            }
        }
    }
}

/* Draws a trooper. guess: node and isHidden as variables, they fit the original stack. */
void trooperDraw(Troop *troop)
{
    Node *node;
    int isHidden;
    int kind = troop->options & TROOP_KIND;
    Vec3 point;

    if (troop->state != TROOP_STATE_AWAY) {
        node = troop->node;
        if (node != 0) {
            nodeSetMatrix(node, troop->place);
            if (IS_ACTIVE(troop)) {
                COPY3(point, troop->place[3]);
                point[2] += 4.0;
                isHidden = nodeCullSphere(point, troop->radius, troop->node);
                if (!isHidden) {
                    if (kind == TROOP_KIND_DIANOGA) {
                        nodeSelectDetail(troop->place[3], troop->node, gDianogaDetailDistances);
                    } else if (kind == TROOP_KIND_LARGE_DIANOGA) {
                        nodeSelectDetail(troop->place[3], troop->node, gLargeDianogaDetailDistances);
                    } else {
                        nodeSelectDetail(troop->place[3], troop->node, gTrooperDetailDistances);
                    }
                }
            }
        }
    }
}

/* The health at the start */
#define LEADER_HEALTH BY_DIFFICULTY(400.0, 450.0, 500.0)
#define MEMBER_HEALTH BY_DIFFICULTY(10.0, 20.0, 100.0)

#define IS_SPECIAL(troop) (((troop)->options & TROOP_LEADER) || ((troop)->options & TROOP_MEMBER))

/* Handles hits, noise, dianoga boss state, freeze, and cheat-camera messages for a trooper. */
void trooperReceive(Troop *troop, TroopMessage *message, ShotMessage *shot)
{
    int kind = troop->options & TROOP_KIND;
    TroopMessage answer;
    Actor *sender;
    int senderKind;
    /* guess: reuse one word for the sender's flags in 'shot' and its address in 'Swr?'. */
    union {
        Actor *actor;
        int options;
    } senderInfo;
    Actor *hit;
    Area *hitArea;
    Vec3 point;
    int isDead;

    switch (message->kind) {
    case MESSAGE_SHOT:
        /* Cover between the impact and the enemy can shield it from damage. */
        isDead = 0;
        if (IS_SPECIAL(troop) && !(troop->options & TROOP_STARTED)) {
            break;
        }
        if (troop->state == TROOP_STATE_FALLS || troop->state == TROOP_STATE_DEAD || troop->state == TROOP_STATE_AWAY) {
            break;
        }
        COPY3(point, troop->matrix[3]);
        point[2] += 3.0f;
        if (lineTrace(point, message->shot.hit.position, troop->area, &hit, &hitArea, 0.0f, 0) >= 0.0f) {
            break;
        }
        if (troop->options & TROOP_LEADER) {
            if (shot->strength > 30.0) {
                troop->health -= 30.0;
            } else {
                troop->health -= shot->strength;
            }
        } else {
            troop->health -= shot->strength;
        }

        /* A wounded trooper alerts others nearby. */
        troop->target = actorGet(KIND_HUMAN, 0);
        if (kind == TROOP_KIND_TROOPER) {
            answer.noise.kind = MESSAGE_NOISE;
            answer.noise.position = troop->matrix[3];
            answer.noise.rangeSquared = 40000;
            actorSendAll(KIND_TROOPER, &answer);
        }
        sender = message->shot.hit.sender;
        senderKind = sender->kind;
        if (senderKind == KIND_TROOPER) {
            senderInfo.options = ((Troop *)sender)->options;
            if ((senderInfo.options & TROOP_KIND) != TROOP_KIND_WAMPA) {
                soundPlayAt(SOUND_HIT, 4, 0.25f, 30000, troop->matrix[3], 0);
            }
        } else {
            soundPlayAt(SOUND_HIT, 4, 0.25f, 30000, troop->matrix[3], 0);
        }
        if (troop->health > 0.0f) {
            if (kind != TROOP_KIND_WAMPA) {
                trooperSetState(troop, TROOP_STATE_HIT);
            }
        } else {
            trooperSetState(troop, TROOP_STATE_FALLS);
            isDead = 1;
        }

        /* Wampas remember whether Dash or another enemy hit them. */
        if (kind == TROOP_KIND_WAMPA) {
            sender = message->shot.hit.sender;
            senderKind = sender->kind;
            if (senderKind == KIND_HUMAN) {
                gWampaHitByPlayerTime = gPreviousTime;
            } else if (senderKind == KIND_TROOPER) {
                senderInfo.options = ((Troop *)sender)->options;
                if ((senderInfo.options & TROOP_KIND) != TROOP_KIND_WAMPA) {
                    gWampaHitByTrooperTime = gPreviousTime;
                }
            }
        }

        /* Hits on the dianoga boss update its health bar, and hitting a tentacle makes the whole boss draw back. */
        if (troop->options & TROOP_LEADER) {
            answer.health.kind = MESSAGE_BOSS_HEALTH;
            answer.health.name = BOSS_DIANOGA_EYE;
            if (isDead) {
                answer.health.part = 0.0f;
            } else {
                answer.health.part = troop->health / LEADER_HEALTH;
            }
            actorSend(message->shot.hit.sender, &answer);
            if (troop->health > 0.0f) {
                trooperSetState(troop, TROOP_STATE_WALKS);
            }
        }
        if (troop->options & TROOP_MEMBER) {
            answer.health.kind = MESSAGE_BOSS_HEALTH;
            answer.health.name = BOSS_TENTACLE;
            if (isDead) {
                answer.health.part = 0.0f;
            } else {
                answer.health.part = troop->health / MEMBER_HEALTH;
            }
            actorSend(message->shot.hit.sender, &answer);
            troop->options |= TROOP_RETREATS;
            troop->retreatTime = RANDOM_RANGE(5.0, 15.0);
            answer.kind = MESSAGE_RETREAT_BRIEFLY;
            actorSendAll(KIND_TROOPER, &answer);
            if (troop->health > 0.0f) {
                trooperSetState(troop, TROOP_STATE_WALKS);
            }
        }
        break;
    case MESSAGE_NOISE:
        if (troop->state == TROOP_STATE_WAITS && !(troop->options & TROOP_ALERTED) && IS_ACTIVE(troop)) {
            if (kind == TROOP_KIND_WHITE_DROID || kind == TROOP_KIND_GOLD_DROID) {
                if (vec3DistanceSquared(troop->matrix[3], message->noise.position) < 90000.0) {
                    troop->options |= TROOP_ALERTED;
                }
            }
            if (vec3DistanceSquared(troop->matrix[3], message->noise.position) < message->noise.rangeSquared) {
                troop->options |= TROOP_ALERTED;
            }
        }
        break;
    case MESSAGE_START:
        if (IS_SPECIAL(troop)) {
            /* Each part of the dianoga starts the fight with its own health and death timer. */
            if (!(troop->options & TROOP_STARTED)) {
                musicSelect("Boss");
                if (troop->options & TROOP_MEMBER) {
                    troop->health = MEMBER_HEALTH;
                }
                if (troop->options & TROOP_LEADER) {
                    troop->health = LEADER_HEALTH;
                }
                gDianogaIds[gDianogaCount] = troop->id;
                gDianogaDeathTimers[gDianogaCount] = -1.0f;
                gDianogaCount++;
                troop->options |= TROOP_STARTED;
            }
            troop->options |= TROOP_ALERTED;
        }
        break;
    case MESSAGE_DIE:
        if (troop->area != 0 && !(troop->area->flags & AREA_KEPT_HIDDEN)) {
            troop->options |= TROOP_SILENT;
            troop->health = 0.0f;
            trooperSetState(troop, TROOP_STATE_FALLS);
        }
        break;
    case MESSAGE_RETREAT_BRIEFLY:
        if (IS_SPECIAL(troop)) {
            troop->options |= TROOP_RETREATS;
            troop->retreatTime = RANDOM_RANGE(5.0, 15.0);
        }
        break;
    case MESSAGE_RETREAT:
        if (IS_SPECIAL(troop)) {
            troop->options |= TROOP_RETREATS;
            troop->retreatTime = 15.0f;
        }
        break;
    case MESSAGE_EYE_DIED:
        if (troop->options & TROOP_MEMBER) {
            troop->options |= TROOP_LEADERLESS;
        }
        break;
    case MESSAGE_SET_CLOSES:
        if (message->toggle.value) {
            troop->options |= TROOP_CLOSES;
        } else {
            troop->options &= ~TROOP_CLOSES;
        }
        break;
    case MESSAGE_FIND_WAMPA:
        /* The cheat camera picks the first suitable enemy it finds. */
        if (kind == TROOP_KIND_WAMPA && gWatchedTrooper == 0
            && troop->state != TROOP_STATE_FALLS && troop->state != TROOP_STATE_DEAD) {
            gWatchedTrooper = troop;
        }
        break;
    case MESSAGE_FIND_TROOPER:
        if (kind != TROOP_KIND_WAMPA && !(troop->options & TROOP_LEADER) && !(troop->options & TROOP_MEMBER)
            && gWatchedTrooper == 0 && troop->state != TROOP_STATE_FALLS && troop->state != TROOP_STATE_DEAD) {
            gWatchedTrooper = troop;
        }
        break;
    case MESSAGE_ASK_SEWER:
        if (kind == TROOP_KIND_DIANOGA) {
            answer.kind = MESSAGE_SEWER;
            senderInfo.actor = message->shot.hit.sender;
            actorSend(senderInfo.actor, &answer);
        }
        break;
    case MESSAGE_KNOCK:
        break;
    case MESSAGE_FREEZE:
        if (kind != TROOP_KIND_WAMPA && kind != TROOP_KIND_WHITE_DROID && kind != TROOP_KIND_GOLD_DROID
            && troop->state != TROOP_STATE_FALLS && troop->state != TROOP_STATE_DEAD
            && troop->state != TROOP_STATE_HIT && troop->state != TROOP_STATE_AWAY) {
            trooperSetState(troop, TROOP_STATE_FROZEN);
        }
        break;
    }
}

/* Sets TROOP_CLOSES for as many troopers as count says, the nearest to a place, and clears it for the others. */
void trooperMarkNearest(int count, const Vec3 position)
{
    float distances[50];
    int i;
    int j;
    int nearest;
    Troop *troop;
    Troop *troops;

    if (gTrooperList.count > 0) {
        troops = (Troop *)actorGet(KIND_TROOPER, 0);
        for (i = 0; i < gTrooperList.count; i++) {
            troop = &troops[i];
            if (troop->state == TROOP_STATE_DEAD || troop->state == TROOP_STATE_AWAY) {
                distances[i] = 100000000.0f;
            } else {
                distances[i] = vec3DistanceSquared(position, troop->matrix[3]);
            }
            troop->options &= ~TROOP_CLOSES;
        }
        for (i = 0; i < count; i++) {
            nearest = 0;
            for (j = 1; j < gTrooperList.count; j++) {
                if (distances[j] < distances[nearest]) {
                    nearest = j;
                }
            }
            troop = &troops[nearest];
            troop->options |= TROOP_CLOSES;
            distances[nearest] = 1000000000.0f;
        }
    }
}
