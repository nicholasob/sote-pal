#ifndef SOTE_CONTROL_LAYOUT_H
#define SOTE_CONTROL_LAYOUT_H

#define CONTROL_WORDS 48
#define CONTROL_LAYOUT_COUNT 8

/* Each row is 0x60 bytes. The menu in func_80021420 reads the first
 * three options separately, then searches the remaining words by bit.
 * guess: field names. The same direction can have different uses for
 * different actors. For example, forward fires the walker's gun. */
typedef union ControlLayout {
    struct {
        unsigned short look;            /* 0x00, the stick turns the head */
        unsigned short reversed;        /* 0x02, invert vertical motion */
        unsigned short bankMode;        /* 0x04 */
        unsigned short start;           /* 0x06 */
        unsigned short forward;         /* 0x08, pitch down in flight */
        unsigned short back;
        unsigned short left;
        unsigned short right;
        unsigned short camera[4];       /* 0x10 */

        unsigned short fire;            /* 0x18, on foot or on the train */
        unsigned short use;
        unsigned short aim;
        unsigned short sideways;
        unsigned short stepLeft;
        unsigned short stepRight;
        unsigned short run;
        unsigned short crouch;
        unsigned short jet;
        unsigned short jump;
        unsigned short weapon;
        unsigned short view;
        struct {
            unsigned short bothFlaps;   /* 0x30, brake */
            unsigned short rightFlap;
            unsigned short leftFlap;
            unsigned short boost;
            unsigned short cable;       /* 0x38, fires it once per press */
            unsigned short view;
            unsigned short fire;
        } speeder;
        struct {
            unsigned short brake;       /* 0x3E */
            unsigned short accelerate;
            unsigned short view;
            unsigned short left;
            unsigned short right;
        } bike;
        struct {
            unsigned short gun;         /* 0x48 */
            unsigned short missile;
            unsigned short view;        /* 0x4C, also used in ship_system.c */
        } turret;
        struct {
            unsigned short brake;       /* 0x4E */
            unsigned short boost;
            unsigned short view;
            unsigned short fire;
            unsigned short missile;
            unsigned short roll;
            unsigned short unk5A;
            unsigned short unk5C;
            unsigned short bank;
        } fighter;
    } keys;
    unsigned short words[CONTROL_WORDS];
} ControlLayout;

extern ControlLayout D_800E7C88[CONTROL_LAYOUT_COUNT];
extern short D_800D5B48;                /* control layout in use */

#define CONTROLS (D_800E7C88[D_800D5B48].keys)

#endif
