#ifndef SOTE_RESOURCE_H
#define SOTE_RESOURCE_H

#define CURVE_CACHE_COUNT 4000

/* Each bit covers one data word, most significant bit first. Set bits mark words to relocate. */
typedef struct PointerMap {
    int size;                   /* of the data, in bytes */
    int bits[1];
} PointerMap;

/* 16-byte level texture record: matches Texture in render_nodes.h (+0x00..+0x0B)
 * plus the loaded buffer start at +0x0C. Before levelLoadAssets runs, data.index
 * holds the archive file index (terminated by TEXTURE_END). */
typedef struct {
    short width;                /* 0x00, in tile-size units */
    short height;               /* 0x02 */
    short kind;                 /* 0x04, row in gMaterialLists */
    short unk6;                 /* 0x06 */
    union {
        int index;              /* archive file index before loading, or TEXTURE_END */
        int *list;              /* loaded Gfx display list pointer */
    } data;                     /* 0x08 */
    int start;                  /* 0x0C, base address of loaded texture buffer */
} LevelTexture;

/* Directory entry in the texture archive: linked display-list, start, and end addresses. */
typedef struct TextureFile {
    int list;
    int start;
    int end;
} TextureFile;

/* Unpacked level header at gLevelBuffer (magic 'LStb'). */
typedef struct Level {
    int magic;                  /* +0x00, 'LStb' */
    int start;                  /* +0x04 */
    int end;                    /* +0x08 */
    unsigned char unk0C[8];     /* +0x0C, guess: unpacked ROM bounds. Their span matches end - start. */
    int movingNodes;            /* +0x14, base used by levelRelocate to resolve moving-node indices */
    int transformNodes;         /* +0x18 */
    int groupNodes;             /* +0x1C */
    int choiceNodes;            /* +0x20 */
    int meshNodes;              /* +0x24 */
    int meshes;                 /* +0x28 */
    int surfaces;               /* +0x2C */
    LevelTexture *textures;     /* +0x30, pointer kind PTR_TEXTURE */
    int *sprites;               /* +0x34 */
    char **texts;               /* +0x38 */
    PointerMap *state;          /* +0x3C */
    struct DrawNode **sceneNodes; /* +0x40, levelInit takes the first entry as the scene root */
    void *vertices;             /* +0x44 */
} Level;

extern int gLoadedTextureKind;
extern void *gLevelVertices;    /* shared collision vertices returned by meshGetVertices */
extern struct DrawNode *gSceneRoot;
extern unsigned char gDebugNodeIsEdited;
int *levelRelocate(Level *level, int *next, int *curves);
void levelResetCounts(void);
int resourceLoadSprite(int offsets, int *entry, int next);
/* The last two arguments are passed at 0x8001A6E8 and 0x8001A6F0 but never read. */
int resourceLoadTexture(TextureFile *file, int **list, int *start, int next, int count, int flag);

#endif
