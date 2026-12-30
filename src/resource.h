#ifndef SOTE_RESOURCE_H
#define SOTE_RESOURCE_H

#include "sprite.h"

#define TEXTURE_COUNT 4000

/* guess: one bit for each word of the data behind it that is a pointer */
typedef struct PointerMap {
    int size;                   /* of the data, in bytes */
    int bits[1];
} PointerMap;

/* guess: the level arrays after pointer relocation in func_80019DE4. */
typedef struct {
    int unk0;
    short count;
    short unk6;
    union {
        int index;
        int *list;
    } data;
    int start;
} DisplayRef;

typedef struct DisplayFile {
    int list;
    int start;
    int end;
} DisplayFile;

typedef struct Level {
    int unk0;
    int start;
    int end;
    unsigned char unk0C[8];
    int array1;                 /* +0x14, stored addresses after relocation */
    int array2;
    int array3;
    int array4;
    int array5;
    int array6;
    int array7;
    DisplayRef *displays;       /* +0x30, pointer kind 8 */
    int *sprites;               /* +0x34 */
    char **names;               /* +0x38 */
    PointerMap *state;          /* +0x3C */
    struct DrawNode **array;    /* +0x40 */
    void *vertices;             /* +0x44 */
} Level;

extern int D_8013E50C;
int *func_80019DE4(Level *level, int *next, int *textures);
void func_8001A0B0(void);
int func_8001A0CC(int offsets, int *entry, int next);
/* guess: the last two arguments are passed at 0x8001A6E8 and 0x8001A6F0 but never read. */
int func_8001A20C(DisplayFile *file, int **list, int *start, int next, int count, int flag);

#endif
