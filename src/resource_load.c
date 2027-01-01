#include "actor_update.h"
#include "boot.h"
#include "camera.h"
#include "control_layout.h"
#include "frame_time.h"
#include "level.h"
#include "level_rings.h"
#include "main_init.h"
#include "menu.h"
#include "missile.h"
#include "options.h"
#include "overlay.h"
#include "render.h"
#include "render_nodes.h"
#include "resource.h"
#include "screen.h"
#include "speeder.h"
#include "stream.h"
#include "terrain.h"
#include "tie_flight.h"
#include "trooper.h"
#include "view_setup.h"
#include "os/device.h"
#include "os/processor.h"
#include "os/video.h"

/*
 * Loading from the cartridge: a stream with two decoders, textures, pictures and paths, and the whole level.
 *
 * guess: the file after the initial threads holds the main I/O queues, matrix banks, level loading and the stream
 * reader. The switch table begins immediately after the projection constant.
 */

#define CARTRIDGE_QUEUE_SIZE 50
#define RETRACE_MESSAGE ((OSMesg)3)
#define EVENT_MESSAGE ((OSMesg)1)
#define MAX_STREAM_BYTES 4000000
#define DIRECTORY_BYTES 24000
#define TEXTURE_BUFFER_BYTES 256000
#define LEVEL_SPRITES 80
#define TEXTURE_END (-2)

#define ALIGN_ADDRESS(p, mask) ((unsigned char *)(((unsigned int)(p) + (mask)) & ~(mask)))
#define WINDOW LZ_WINDOW

/* guess: the state at the beginning of a level, as it is stored in the level file */
typedef struct LevelFile {
    Camera *cameras;                        /* 0x000 */
    int initialCamera;                      /* 0x004 */
    int unk8;                               /* 0x008, copied to D_800D4040; unread in PAL */
    int unkC;                               /* 0x00C, copied to D_800D4044; unread in PAL */
    Area *areas;
    int groundNode;
    PathPoint *path;
    int terrainCount;
    Terrain *terrains;
    Point entryPosition[OVERLAY_COUNT];       /* 0x024 */
    Color entryColor[OVERLAY_COUNT];          /* 0x164 */
    ActorList **actorLists;
    short shotNext[LEVEL_GROUP_COUNT];
    short shotFirst[LEVEL_GROUP_COUNT];
    short shotEnd[LEVEL_GROUP_COUNT];
    short particleFirst[LEVEL_GROUP_COUNT];
    short particleNext[LEVEL_GROUP_COUNT];
    short particleLast[LEVEL_GROUP_COUNT];
    LevelState state;                       /* 0x2F0 */
    float near;                             /* 0xFEC */
    float far;                              /* 0xFF0 */
    float fieldOfView;                      /* 0xFF4 */
} LevelFile;

int gJediDifficulty = 0;
int gHideDisplay = 0;
int gShowFreeViewIcon = 1;      /* Enables the HUD icon for VIEW_FREE in human.c. */
int gStereo = 1;
float gEffectVolume = 1.0f;
float gMusicVolume = 1.0f;
short gControlLayout = CONTROL_STANDARD;
unsigned char gNoTextures = 0;
unsigned char gNoLighting = 0;  /* nonzero disables scene lighting */
unsigned char gNoFog = 0;       /* nonzero disables distance fog */
unsigned char gDebugNodeIsEdited = 0;   /* when 1, controller input transforms the debug node; stays zero in PAL */
/* guess: an unused flag after the last byte option. Two shorts or an
 * integer with value zero give the same four-byte step. */
unsigned char D_800D5B5C = 0;
short gHoldMainThread = 0;
short gInitialCamera = CAMERA_NEAR;     /* the camera with which the level begins */
/* guess: another startup halfword before the stream state. */
short D_800D5B68 = 0;
short D_800D5B6C = 1;
short gForcedDifficulty = 0;            /* when nonzero, overrides the active save slot difficulty; stays zero in PAL */
unsigned char gMainLoopState = MAIN_LOOP_RUNS; /* main thread loop state (MAIN_LOOP_*) */
short gRequestedLevel = -1;         /* directory index of the pending level change, or -1 when none */
/* guess: a state value between the last load flag and the packed flag. */
short D_800D5B7C = 0;
/* Mirrors the boot compression flag. A raw build sets up a single directory entry. */
int gCartridgePacked = 1;
/* Cleared by TO_NEXT_LEVEL to swap in the last framebuffer instead of requesting two blank frames. */
short gBlankOnLevelLoad = 1;
short gForcedLevel = -1;            /* when not -1, overrides gLevel after loading; stays -1 in PAL */
/* frameSelectBuffers chooses the active bank at the start of each frame. */
Dynamic *gRenderBank = gRenderBanks;

/* Both frame banks are flushed together in renderSubmitList. */
Dynamic gRenderBanks[2];
OSMesgQueue gCartridgeQueue;    /* message queue signaled when a synchronous cartridge transfer finishes */
OSMesgQueue gRetraceQueue;      /* message queue receiving vertical retrace events */
OSMesgQueue gSerialQueue;       /* message queue for serial interface events (controllers and save memory) */
/* guess: room for two further queues. There is no identified caller. */
unsigned char D_8013E378[48];
OSMesgQueue gResetQueue;        /* message queue receiving console reset button events */
OSMesg gCartridgeMessages[CARTRIDGE_QUEUE_SIZE]; /* backing message slots for the cartridge transfer queue */
OSMesg gRetraceMessages[1];     /* backing message slot for the retrace queue */
OSMesg gResetMessages[1];       /* backing message slot for the reset queue */
OSMesg gSerialMessages[16];     /* backing message slots for the serial interface queue */
/* guess: five more message words would fit before the level state. */
unsigned char D_8013E4D0[20];

short gTexturesPacked;          /* nonzero when the texture archive is compressed */
short gLevel;
unsigned char gFrameBufferIndex;
unsigned char gRenderBankIndex; /* index (0 or 1) of the active render bank and moving-node matrix bank */
char *gProgramAddress;          /* start address of the main program in memory, recorded at startup */
int gProgramSize;               /* RAM span up to the level buffer, including BSS */
int gProgramCartridgeStart;     /* cartridge start offset of the main program, recorded at startup */
int gProgramCartridgeSize;      /* cartridge byte size of the main program, recorded at startup */
struct DrawNode *gSceneRoot;    /* root draw node of the current level's scene tree */
void *gLevelVertices;           /* vertex array of the current level's collision meshes */
Sprite **gLevelSprites;         /* array of loaded sprite pointers for the current level */
char **gLevelTexts;             /* array of overlay text buffers for the current level */
int gLoadedTextureKind;         /* texture kind row extracted from the last loaded texture archive entry */
short gResourceCount;           /* what the scan at startup counts: 36, the 32 sizes and four words of the first name */
void *gFrameBuffer;

/* transformToFixed stores the 16 upper halfwords before the 16 lower ones. */
typedef short NodeMatrix[32];

NodeMatrix gMovingNodeMatrices[2][1024];    /* double-buffered fixed-point matrices for moving transform nodes */
/* guess: the half-bank ends at the depth storage. Only indices 0 to 116
 * occur in PAL level records. A separate reserve fits equally well. */
NodeMatrix gStaticNodeMatrices[512];

/* The directory and then the 320 by 240 depth image use the first
 * 64-byte aligned address. PAL skips 40 bytes. guess: reserve 64 bytes
 * for alignment, leaving 24 before the stream reader. */
#define DEPTH_PIXELS (320 * 240)
unsigned char gDepthBufferMemory[64 + DEPTH_PIXELS * sizeof(unsigned short)];

/* Shared state for the stream and its decoder. */
int gStreamPosition;
int gStreamMode;                /* compression mode of the active stream (0 for raw, nonzero for packed) */
unsigned char *gStreamBuffer;
unsigned char *gStreamBufferEnd;
int gStreamBufferSize;
int gStreamRefills;             /* refills since streamFill last started or rewound this stream */
unsigned int gStreamStart;
unsigned int gStreamSize;
unsigned int gStreamNextAddress;    /* cartridge address immediately following the bytes currently buffered */

/* Returns the fixed-point matrix slot for a moving transform node in the current frame bank. */
short *matrixGetMoving(int index)
{
    return gMovingNodeMatrices[gRenderBankIndex][index];
}

/* Returns the fixed-point matrix slot for a static transform node. */
short *matrixGetStatic(int index)
{
    return gStaticNodeMatrices[index];
}

/* Reads from the cartridge by DMA and waits for the end. */
void cartridgeRead(unsigned int devAddr, void *dramAddr, unsigned int size)
{
    OSIoMesg request;
    OSMesg message;

    cacheInvalidateData(dramAddr, size);
    cartStartDma(&request, REQUEST_PRIORITY_NORMAL, DMA_READ, devAddr, dramAddr, size,
                 &gCartridgeQueue);
    messageReceive(&gCartridgeQueue, &message, QUEUE_WAIT);
}

/* Reads from the cartridge word by word. */
void cartridgeReadWords(unsigned int devAddr, void *out, int size)
{
    unsigned int word;
    unsigned int *words = out;
    unsigned char *from;
    unsigned char *to;

    while (size >= 4) {
        cartReadWord(devAddr, &word);
        *words++ = word;
        devAddr += 4;
        size -= 4;
    }
    if (size > 0) {
        cartReadWord(devAddr, &word);
        to = (unsigned char *)words;
        from = (unsigned char *)&word;
        while (size > 0) {
            *to++ = *from++;
            size--;
        }
    }
}

/* guess: addresses set by the linker. The first two enclose the program,
 * the others the only level of an unpacked cartridge. */
extern char gMainProgramStart[];
extern unsigned char gLevelBuffer[];
extern char gUnpackedLevelStart[];
extern char gUnpackedLevelEnd[];

/* Creates the message queues of the main thread and notes where the program and the levels are. */
void resourceInit(void)
{
    short count;

    messageQueueInit(&gCartridgeQueue, gCartridgeMessages, CARTRIDGE_QUEUE_SIZE);
    messageReceive(&gCartridgeQueue, 0, QUEUE_NO_WAIT);
    messageQueueInit(&gRetraceQueue, gRetraceMessages, 1);
    videoSetEvent(&gRetraceQueue, RETRACE_MESSAGE, 1);
    messageQueueInit(&gResetQueue, gResetMessages, 1);
    eventSetMessage(EVENT_RESET, &gResetQueue, EVENT_MESSAGE);
    messageQueueInit(&gSerialQueue, gSerialMessages, 16);
    eventSetMessage(EVENT_SI, &gSerialQueue, EVENT_MESSAGE);
    controllerInitFirstPort(&gSerialQueue, &gRetraceQueue);
    screenApplySize();
    videoSetBlack(1);

    gProgramAddress = gMainProgramStart;
    gProgramSize = (int)gLevelBuffer - (int)gMainProgramStart;
    gProgramCartridgeStart = gBootHeader.start;
    gProgramCartridgeSize = gBootHeader.end - gBootHeader.start;
    if (gBootHeader.compressed == 0) {
        gBootHeader.directory.files.sizeAndType[0] = (int)gUnpackedLevelEnd - (int)gUnpackedLevelStart;
        gCartridgePacked = 0;
        gTexturesPacked = 0;
        gResourceCount = 1;
    } else {
        gCartridgePacked = 1;
        gTexturesPacked = 1;
        /* PAL has 32 nonzero sizes. This scan continues four words into the first name. */
        count = 0;
        while (gBootHeader.directory.words[count] != 0) {
            count++;
        }
        gResourceCount = count;
    }
}

/* Stops the game when the reset button was pressed. */
int mainStopOnReset(void)
{
    if (messageReceive(&gResetQueue, 0, QUEUE_NO_WAIT) != -1) {
        videoSetBlack(1);
        screenResetVideoTiming();
        while (1) {
        }
    }
    return 0;
}

/* Takes over the state of a level that was just loaded and prepares the projection. */
void levelApplyState(LevelFile *level)
{
    int i;
    float scale;
    FixedMat4 projection;

    gCameras = level->cameras;
    gInitialCamera = level->initialCamera;
    D_800D4040 = level->unk8;
    D_800D4044 = level->unkC;
    gAreas = level->areas;
    gGroundNode = level->groundNode;
    gPathPoints = level->path;
    gTerrainCount = level->terrainCount;
    gTerrains = level->terrains;
    gActorLists = level->actorLists;
    for (i = 0; i < OVERLAY_COUNT; i++) {
        gOverlayPositions[i].x = level->entryPosition[i].x;
        gOverlayPositions[i].y = level->entryPosition[i].y;
        gOverlayColors[i].red = level->entryColor[i].red;
        gOverlayColors[i].green = level->entryColor[i].green;
        gOverlayColors[i].blue = level->entryColor[i].blue;
        gOverlayColors[i].alpha = level->entryColor[i].alpha;
        gOverlayFlags[i] = 0;
    }
    for (i = 0; i < LEVEL_GROUP_COUNT; i++) {
        gShotRingCursors[i] = level->shotNext[i];
        gShotRingStarts[i] = level->shotFirst[i];
        gShotRingEnds[i] = level->shotEnd[i];
    }
    for (i = 0; i < LEVEL_GROUP_COUNT; i++) {
        gParticleRingNext[i] = level->particleNext[i];
        gParticleRingFirst[i] = level->particleFirst[i];
        gParticleRingLast[i] = level->particleLast[i];
    }
    gLevelState = level->state;

    gView.fieldOfView = level->fieldOfView;
    gView.aspect = 4.0f / 3.0f;
    scale = viewPixelAspect();
    gView.fieldOfView = scale * gView.fieldOfView;
    scale = viewPixelAspect();
    gView.aspect = gView.aspect / scale;
    gView.near = level->near;
    gView.far = level->far;
    fixedMat4SetPerspective(projection, &gView.wScale, gView.fieldOfView, gView.aspect,
                            gView.near, gView.far, 1.0f);
    mat4FromFixed(gView.projection, (short *)projection);
}

#define ALIGN16(x) (x) += 15; (x) &= ~15

/* High-byte tags on level words before relocation and sprite loading. */
#define POINTER_KIND       ((int)0xFF000000)
#define POINTER_INDEX      0x00FFFFFF
#define PTR_MOVING_NODE    0x01000000
#define PTR_TRANSFORM_NODE 0x02000000
#define PTR_GROUP_NODE     0x03000000
#define PTR_CHOICE_NODE    0x04000000
#define PTR_MESH_NODE      0x05000000
#define PTR_MESH           0x06000000
#define PTR_SURFACE        0x07000000
#define PTR_TEXTURE        0x08000000
#define PTR_CURVE          0x09000000
#define PTR_SPRITE         0xAA000000U

/* Header of the animation curve archive: four copies of the curve count. */
typedef struct CurveHeader {
    int count;
    int copies[3];
} CurveHeader;

/* guess: the addresses for which the three files were linked, set by the linker */
extern char gTexturesLinkBase[];
extern char gSpritesLinkBase[];
extern char gCurvesLinkBase[];

/* Loads an animation float curve at *next, unless it is already loaded in curves. */
int resourceLoadCurve(int index, int *curves, int *next, int count)
{
    int address;
    int offset;
    int size;
    int offsetAt;
    unsigned int source;
    int sizeAt;

    if (index >= count) {
        return 0;
    }
    if (curves[index] != 0) {
        return curves[index];
    }
    offsetAt = index * 4 + 0x10;
    cartridgeReadWords((int)(gBootHeader.curves + offsetAt), &offset, 4);
    sizeAt = (count + index) * 4 + 0x14;
    cartridgeReadWords((int)(gBootHeader.curves + sizeAt), &size, 4);
    size *= 4;
    source = (int)(gBootHeader.curves + offset) - (int)gCurvesLinkBase;
    cartridgeReadWords(source, (void *)*next, size);
    address = *next;
    *next += size;
    curves[index] = address;
    return address;
}

/* Turns the stored pointers in the state of a level into addresses. */
int *levelRelocate(Level *level, int *next, int *curves)
{
    PointerMap *map;
    int *slot;
    int *data;
    int *word;
    int index;
    int kind;
    unsigned int mask;
    int i;
    int *bits;
    int size;
    CurveHeader header;

    slot = curves;
    /* guess: on one line in the original, the order of the instructions depends on it */
    for (i = 0; i < CURVE_CACHE_COUNT; i++) { slot[i] = 0; }
    cartridgeReadWords((int)gBootHeader.curves, &header, sizeof(header));
    map = level->state;
    if (map == 0) {
        return 0;
    }
    bits = map->bits;
    /* Each map bit covers four data bytes. Round the map itself up to whole words. */
    size = map->size;
    data = &map->bits[(((size + 31) >> 5) + 3) / 4];
    word = data;
    for (i = 0; i < (size >> 2); i++) {
        mask = 1U << (31 - (i & 31));
        if (bits[i >> 5] & mask) {
            index = *word & POINTER_INDEX;
            kind = *word & POINTER_KIND;
            switch (kind) {
            case PTR_MOVING_NODE:
                *word = level->movingNodes + index * 0x48;
                break;
            case PTR_TRANSFORM_NODE:
                *word = level->transformNodes + index * 0x48;
                break;
            case PTR_GROUP_NODE:
                *word = level->groupNodes + index * 0x14;
                break;
            case PTR_CHOICE_NODE:
                *word = level->choiceNodes + index * 0x18;
                break;
            case PTR_MESH_NODE:
                *word = level->meshNodes + index * 0x18;
                break;
            case PTR_MESH:
                *word = level->meshes + index * 0x2C;
                break;
            case PTR_SURFACE:
                *word = level->surfaces + index * 0xC;
                break;
            case PTR_TEXTURE:
                *word = (int)level->textures + index * sizeof(LevelTexture);
                break;
            case PTR_CURVE:
                *word = resourceLoadCurve(index, curves, next, header.count);
                break;
            default:
                if (*word != 0) {
                    *word += (int)data;
                }
                break;
            }
        }
        word++;
    }
    ALIGN16(*next);
    return data;
}

/* Resets active missile count, free fighter count and current area pointer. */
void levelResetCounts(void)
{
    gActiveMissiles = 0;
    gTieFighterFreeCount = 0;
    gCurrentArea = 0;
}

/* Loads a picture: first its header, behind it the palette, tiles and pixels. Returns the next free address. */
int resourceLoadSprite(int offsets, int *entry, int next)
{
    int i;
    int size;
    int base;
    int offsetAt;
    int headerBytes;
    unsigned int headerSource;
    unsigned int pixelSource;
    int free;
    int offset;
    Sprite *sprite;
    void *dest;

    offsetAt = (*entry & POINTER_INDEX) * 4 + offsets;
    cartridgeReadWords(offsetAt, &offset, 4);
    sprite = (Sprite *)next;
    headerBytes = sizeof(Sprite);
    free = next + headerBytes;
    ALIGN16(free);
    next = free;
    headerSource = (int)gBootHeader.sprites + offset - (int)gSpritesLinkBase;
    cartridgeReadWords(headerSource, sprite, headerBytes);
    *entry = (int)sprite;
    if (sprite->palette != 0) {
        pixelSource = (int)gBootHeader.sprites + (int)sprite->palette - (int)gSpritesLinkBase;
        size = offset - (int)sprite->palette;
        dest = (void *)free;
        cartridgeReadWords(pixelSource, dest, size);
        base = (int)sprite->palette;
        sprite->palette = (void *)free;
        sprite->tiles = (Tile *)((int)sprite->tiles - base + free);
        for (i = 0; i < sprite->tileCount; i++) {
            sprite->tiles[i].image = (void *)((int)sprite->tiles[i].image - base + free);
        }
        free += size;
        ALIGN16(free);
    }
    return free;
}

/* G_MOVEWORD command word setting RSP segment 4 (offset 4 * 4). */
#define CMD_SET_SEGMENT_4 ((G_MOVEWORD << 24) | (4 * 4 << 8) | G_MW_SEGMENT)

/* Loads a texture display list from the archive and patches its first command to set RSP segment 4. */
int resourceLoadTexture(TextureFile *file, int **list, int *start, int next, int count, int flag)
{
    int offset;
    int size;
    int address;
    unsigned int source;
    int *command;

    gLoadedTextureKind = MATERIAL_SHADED;
    size = file->end - file->start;
    offset = file->start - (int)gTexturesLinkBase;
    command = (int *)(file->list - file->start + next);
    if (gTexturesPacked) {
        streamRead(offset, size, (unsigned char *)next, 0);
    } else {
        source = (int)(gBootHeader.textures + offset);
        cartridgeReadWords(source, (void *)next, size);
    }
    address = command[0];
    gLoadedTextureKind = command[1];
    address = next - address;
    command[1] = address;
    command[0] = CMD_SET_SEGMENT_4;
    *list = command;
    *start = next;
    return next + size;
}

/* Loads a level's tagged sprites and referenced textures from the cartridge archive. */
void levelLoadAssets(Level *level, int next)
{
    int i;
    int address;
    const unsigned int alignMask = 64 - 1;
    unsigned char *depthBase = gDepthBufferMemory;
    unsigned char *alignedNext;
    unsigned char *depthBuffer;

    /* guess: a single request supplies both directory stream calls. */
    struct DirectoryRead {
        unsigned int source;
        int bytes;
        int capacity;
        int offset;
        int whole;
    } request;
    /* The archive begins with four copies of the file count. */
    struct DirectoryHeader {
        int counts[4];
    } *header;

    /* guess: bytes per pixel. PAL reads this uninitialized word at
     * caller sp - 0x34, where the previous load put the second word
     * of the curve header. The multiply result goes unread. */
    int pixelBytes;
    int bufferBytes = gMostPixels * pixelBytes;

    int *directory;
    const int headerWords = sizeof(*header) / sizeof(int);
    const int fileWords = sizeof(TextureFile) / sizeof(int);
    int count;
    unsigned char *tableBase;
    /* guess: the three sets of destinations are managed together. */
    struct TexturePatches {
        int ***lists;
        int **starts;
        short **kinds;
    } patches;
    int index;
    int slotWord;

    int archiveType;
    const int listCapacity = TEXTURE_BUFFER_BYTES;
    unsigned char *archiveBuffer;
    TextureFile *file;
    int **destList;
    int fileWord;
    int highest;

    int spriteOffsets;
    const unsigned int typeMask = 0xFF000000;
    const unsigned int spriteTag = PTR_SPRITE;
    int j;
    int sprite;
    int searchStart;

    alignedNext = ALIGN_ADDRESS(next, alignMask);
    gDepthImage = alignedNext;
    address = next; /* guess: PAL aligns $a1 itself at 0x8001A30C and copies it at 0x8001A360. */
    gDepthImage = (unsigned char *)gDepthImage + bufferBytes;
    depthBuffer = ALIGN_ADDRESS(depthBase, alignMask);
    gDepthImage = depthBuffer;
    spriteOffsets = (int)gBootHeader.sprites;

    /* Each tagged sprite is loaded once, then its aliases are replaced. */
    for (i = 0; i < LEVEL_SPRITES; i++) {
        if ((sprite = level->sprites[i]) && (level->sprites[i] & typeMask) == spriteTag) {
            address = resourceLoadSprite(spriteOffsets, &level->sprites[i], address);
            searchStart = i + 1;
            for (j = searchStart; j < LEVEL_SPRITES; j++) {
                if (level->sprites[j] == sprite) {
                    level->sprites[j] = level->sprites[i];
                }
            }
        }
    }

    /* Decode only the directory into the depth buffer. */
    request.bytes = DIRECTORY_BYTES;
    request.capacity = MAX_STREAM_BYTES;
    request.offset = 0;
    request.whole = 0;
    directory = (int *)gDepthImage;
    request.source = (unsigned int)gBootHeader.textures;
    streamOpen(request.source, request.bytes, gTexturesPacked,
               (unsigned char *)directory, request.capacity);
    streamRead(request.offset, request.bytes, (unsigned char *)directory, request.whole);
    header = (struct DirectoryHeader *)directory;
    count = header->counts[0];
    directory += headerWords;

    /* Three parallel tables point to the fields to patch for each file. */
    tableBase = (unsigned char *)directory + request.bytes;
    patches.lists = (int ***)tableBase;
    patches.starts = (int **)(patches.lists + count);
    patches.kinds = (short **)(patches.starts + count);
    for (i = 0; i < count; i++) { patches.lists[i] = 0; }

    highest = -1;
    /* PAL checks the directory word for this slot, then queues by file index. */
    for (i = 0; level->textures[i].data.index != TEXTURE_END; i++) {
        index = level->textures[i].data.index;
        slotWord = i * fileWords;
        if (index < 0 || index >= count || !directory[slotWord]) {
            level->textures[i].data.list = 0;
            level->textures[i].start = 0;
            level->textures[i].kind = MATERIAL_SHADED;
        } else {
            if (index > highest) {
                highest = index;
            }
            patches.lists[index] = &level->textures[i].data.list;
            patches.starts[index] = &level->textures[i].start;
            patches.kinds[index] = &level->textures[i].kind;
        }
    }
    level->textures[i].data.list = 0;

    /* Reopen the complete archive for the individual reads. */
    archiveType = gTexturesPacked;
    if (archiveType) {
        archiveBuffer = (unsigned char *)address;
        streamOpen((unsigned int)gBootHeader.textures,
                   gBootHeader.texturesEnd - gBootHeader.textures,
                   archiveType, archiveBuffer, listCapacity);
    }
    counterRead();
    for (i = 0; i <= highest; i++) {
        destList = patches.lists[i];
        if (destList) {
            fileWord = i * fileWords;
            file = (TextureFile *)&directory[fileWord];
            address = resourceLoadTexture(file, destList, patches.starts[i], address, count, 1);
            *patches.kinds[i] = gLoadedTextureKind;
        }
    }
}

/* Relocates a loaded level, loads its assets, installs actors and initializes level settings. */
void levelInit(Level *level, int next)
{
    int setting;
    /* guess: one load record holds the pointers saved at 0x24(sp) and 0x28(sp). */
    struct LevelLoad {
        unsigned char *end;
        LevelFile *file;
    } storage;
    struct LevelLoad *load = &storage;
    LevelFile *file;
    int *curves;
    int *data;

    load->end = gFrameBuffers[PICTURE_COUNT - 1];
    soundSetRange(50.0f, 300.0f);
    curves = (int *)((unsigned int)(load->end - CURVE_CACHE_COUNT * sizeof(int)) & ~15);
    data = levelRelocate(level, &next, curves);
    gLevelVertices = level->vertices;
    gSceneRoot = *level->sceneNodes;
    gLevelSprites = (Sprite **)level->sprites;
    gLevelTexts = level->texts;
    load->file = (LevelFile *)data;
    levelLoadAssets(level, next);
    /* PAL reloads the pointer before clearing the camera flag at 0x8001A808. */
    file = load->file;
    gOrbitCameraOn = 0;
    levelApplyState(file);
    actorInstallLists();
    levelResetCounts();
    groundResetGrid();
    backgroundSetColor(0, 0, 0);
    fogSet(-1, -1, 0, 0, 0);
    gLevelState.options |= LEVEL_WALLS;
    overlayResetMessage();
    gWatchedTrooper = 0;
    optionsApply();
    gScreenModes[gScreenMode].dither = 1;

    setting = SLOT.difficulty;
    if (setting > HARD) {
        setting = HARD;
        gJediDifficulty = 1;
    } else {
        gJediDifficulty = 0;
    }
    gLevelState.difficulty = setting;
    if (gDemoTime > 0.0f || gLevelState.difficulty <= 0 || gLevelState.difficulty > HARD) {
        gJediDifficulty = 0;
        gLevelState.difficulty = MEDIUM;
    }
    propApplyDifficulty();
    gResetFrameTime = 1;
}

/* Unpauses the game, resets the Hoth stage index, hides screen covers and disables fog. */
void levelFinishLoad(void)
{
    gamePause(PAUSE_OFF);
    gSpeederStage = HOTH_STAGE_PROBES;
    overlaySetPosition(COVER_RED_GREEN, OFF_SCREEN, OFF_SCREEN);
    overlaySetPosition(COVER_BLUE_ALPHA, OFF_SCREEN, OFF_SCREEN);
    fogSet(-1, -1, 0, 0, 0);
}

/* Reads and decompresses a whole resource file from the cartridge into dest. */
void resourceRead(unsigned int address, unsigned char *dest, int size, int type)
{
    counterRead();
    /* The limit is for the packed bytes. Nothing checks whether dest has room for the unpacked ones. */
    streamOpen(address, size, type, dest, MAX_STREAM_BYTES);
    streamRead(0, -1, dest, 1);
}

/* Loads, unpacks and initializes the level file at the given directory index. */
void levelLoadFile(short index, short first)
{
    Level *loaded = (Level *)gLevelBuffer;
    int size;
    int type;
    unsigned int address;

    if (gBlankOnLevelLoad) {
        gScreenBlackFrames = 2;
    } else {
        gFrameBuffer = gFrameBuffers[PICTURE_COUNT - 1];
        videoSetNextBuffer(gFrameBuffer);
    }
    gBlankOnLevelLoad = 1;
    address = gBootHeader.address[index];
    type = gBootHeader.directory.files.sizeAndType[index] >> 24;
    type &= 0xFF;
    size = gBootHeader.directory.files.sizeAndType[index];
    size &= 0xFFFFFFU;
    cacheWriteBackData(loaded, gBootHeader.directory.files.sizeAndType[gLevel] & 0xFFFFFF);
    gLevel = index;
    resourceRead(address, (unsigned char *)loaded, size, type);
    levelInit(loaded, (loaded->end - loaded->start) + (int)loaded);
    levelFinishLoad();
}

/* Loads a level from the cartridge directory, resets actors, camera and music, and applies PAL video timing. */
void levelLoad(short level, short first)
{
    videoSetBlack(1);
    screenResetVideoTiming();
    soundMuteAll();

    if (!gBootHeader.address[level]) {
        if (first) {
            /* The PAL branch tests this flag but both paths skip the load. */
        }
    } else {
        levelLoadFile(level, first);
        actorInitAll();
        cameraReset();
        cameraSwitch(gInitialCamera);
        gLevel = level;
        gGameState = GAME_BEGIN;
        overlaySetPosition(BLACK_BARS, OFF_SCREEN, OFF_SCREEN);
        musicSelect(gBootHeader.directory.files.name[level]);
        frameTimeFix(-1.0);
        frameTimeStart();
    }

    if (gForcedLevel != -1) {
        gLevel = gForcedLevel;
    }
    switch (gLevel) {
    case LEVEL_TITLE:
    case LEVEL_INTRO:
    case LEVEL_SCENE_7:
    case LEVEL_SCENE_9:
    case LEVEL_SCENE_11:
    case LEVEL_SCENE_13:
    case LEVEL_SCENE_16:
    case LEVEL_SCENE_18:
    case LEVEL_SCENE_19:
    case LEVEL_SCENE_23:
    case LEVEL_SCENE_24:
    case LEVEL_SCENE_28:
    case LEVEL_CREDITS:
        textSetLineHeight(16);
        break;
    default:
        textSetLineHeight(12);
        break;
    }

    gVideoPalMode.fields[0].yScale = PAL_Y_SCALE;
    gVideoPalMode.fields[1].yScale = PAL_Y_SCALE;
    gVideoPalMode.fields[0].vStart = PAL_V_START;
    gVideoPalMode.fields[1].vStart = PAL_V_START;
}

/* Returns the directory name of the level at index, or 0 if no level is present. */
unsigned char *levelGetName(int index)
{
    if (!gBootHeader.address[index]) {
        return 0;
    }
    return gBootHeader.directory.files.name[index];
}

/* Every change of level goes through here: the main loop loads the new one in the next frame. With TO_NEXT_LEVEL there
 * are no extra black frames. */
void levelRequest(int index)
{
    if (index == TO_NEXT_LEVEL) {
        index = gLevel + 1;
        gBlankOnLevelLoad = 0;
    }
    if (index >= RESOURCE_COUNT) {
        index = LEVEL_MENU;
    }
    if (!gBootHeader.address[index]) {
        index = LEVEL_TITLE;
    }
    if (gBootHeader.address[index]) {
        screenRequestSize(320, 240);
        gMainLoopState = MAIN_LOOP_LOADS;
        gRequestedLevel = index;
    }
}

/* Loads the initial chunk of the active stream from cartridge into the stream buffer. */
void streamFill(void)
{
    unsigned int address = gStreamStart;
    unsigned int bytes = gStreamBufferSize;

    if (address + bytes > gStreamStart + gStreamSize) {
        bytes = gStreamStart + gStreamSize - address;
    }
    if ((int)bytes >= 0) {
        cartridgeRead(address, gStreamBuffer, bytes);
        gStreamRefills = 0;
        gStreamNextAddress = address + bytes;
    }
}

/* Fills the stream buffer again, from the place of cursor on. Returns where that is in the buffer now. */
unsigned char *streamRefill(unsigned char *cursor)
{
    unsigned int limit;
    unsigned int bytes;
    unsigned int address;
    unsigned int end;
    unsigned char *readEnd;
    unsigned char *aligned;

    /* Back up over the unread bytes, then round the device address down. */
    gStreamRefills++;
    address = gStreamNextAddress - (gStreamBufferEnd - cursor);
    aligned = (unsigned char *)(address & ~15);
    bytes = gStreamBufferSize;
    limit = (unsigned int)aligned + bytes;
    end = gStreamStart + gStreamSize;
    if (limit > end) {
        bytes = end - (unsigned int)aligned;
    }
    readEnd = aligned + bytes;
    gStreamNextAddress = (unsigned int)readEnd;
    counterRead();
    cartridgeRead((unsigned int)aligned, gStreamBuffer, bytes);
    return (address - (unsigned int)aligned) + gStreamBuffer;
}

/* Opens a cartridge stream for raw or compressed reading and loads its first chunk. */
void streamOpen(unsigned int start, int size, int type, unsigned char *dest, int capacity)
{
    unsigned char *end = gFrameBuffers[PICTURE_COUNT - 1];

    gStreamPosition = 0;
    if (size < capacity) {
        capacity = size;
    }
    gStreamBufferSize = capacity;
    gStreamBuffer = (unsigned char *)((unsigned int)(end - gStreamBufferSize) & ~15);
    gStreamBufferEnd = gStreamBuffer + gStreamBufferSize;
    gStreamMode = type;
    gStreamStart = start;
    gStreamSize = size;
    /* Raw transfers go directly to their destination. */
    if (!gStreamMode) {
        gStreamBuffer = dest;
        gStreamBufferSize = size;
        gStreamBufferEnd = gStreamBuffer + gStreamBufferSize;
    }
    streamFill();
}

/* Extract the high bits and slide in one byte per eight consumed bits. */
#define READ_BITS(value, width)                     \
    {                                               \
        (value) = (bits << used) >> (32 - (width)); \
        used += (width);                            \
        while (used >= 8) {                         \
            bits = *src++ | (bits << 8);            \
            used -= 8;                              \
        }                                           \
    }

/* The input is preceded by a writable history window. */
unsigned char *decodeLzssBits(unsigned char *src, unsigned char *out)
{
    unsigned char *window = src - WINDOW;
    unsigned int bits;
    unsigned int used;
    int pos;
    int value, offset, length, i;

    /* PAL reads an uninitialized word here. Four shifts replace every bit. */
    for (value = 0; value < 4; value++) {
        bits = *src++ | (bits << 8);
    }

    used = 0;
    pos = 1;
    for (;;) {
        READ_BITS(value, 1);
        if (value) {
            READ_BITS(value, 8);
            *out++ = value;
            window[pos++] = value;
            pos &= WINDOW - 1;
        } else {
            READ_BITS(offset, 12);
            if (!offset) {
                break;
            }
            READ_BITS(length, 4);
            length++;
            for (i = 0; i <= length; i++) {
                value = window[(offset + i) & (WINDOW - 1)];
                *out++ = value;
                window[pos++] = value;
                pos &= WINDOW - 1;
            }
        }
    }
    return out;
}

/* This version uses the output itself as the history window. */
unsigned char *decodeLzssDirect(unsigned char *src, unsigned char *out)
{
    int pos = 1;
    unsigned char *window = out - 1;
    unsigned char *copy;
    int length, offset;
    unsigned char flags, mask = 0;
    int i, bit;

    for (;;) {
        bit = mask;
        if (!mask) {
            flags = *src++;
            bit = 1;
        }
        if (flags & bit) {
            *out++ = *src++;
            pos++;
        } else {
            if (pos >= WINDOW) {
                pos -= WINDOW;
                window += WINDOW;
            }
            length = *src++;
            offset = *src++;
            offset += (length & 15) << 8;
            length >>= 4;
            length += 2;
            /* A larger offset still belongs to the preceding window. */
            if (offset > pos) {
                copy = window + offset - WINDOW;
            } else if (!offset) {
                break;
            } else {
                copy = window + offset;
            }
            for (i = 0; i < length; i++) {
                *out++ = *copy++;
            }
            pos += length;
        }
        mask = bit << 1;
    }
    return out;
}

#define REQUEST_END (*requestStart + size)
#define MAX_COPY 17
#define STREAM_UNBOUNDED 0x0FFFFFFF

/* Values of streamRead's state.resume (pending window append after hitting REQUEST_END). */
#define RESUME_NONE 0
#define RESUME_LITERAL 1
#define RESUME_COPY 2

/* Both the read and seek loops consume the same flag groups and copy pairs. */
#define NEXT_FLAG()                                     \
    {                                                   \
        if (cursor >= gStreamBufferEnd - MAX_COPY) {    \
            cursor = streamRefill(cursor);              \
        }                                               \
        if (group.mask == 0) {                          \
            flags = *cursor++;                          \
            group.mask = 1;                             \
        }                                               \
    }

#define APPEND_BYTE()           \
    {                           \
        window[pos++] = value;  \
        pos &= WINDOW - 1;      \
    }

/* Seek by decoding the gap without emitting bytes. */
#define SEEK_TO(target)                                                     \
    do {                                                                    \
        while (gStreamPosition < (target)) {                                \
            streamRead(gStreamPosition, (target) - gStreamPosition, 0, 0);  \
        }                                                                   \
    } while (0)

/* A read can end after writing a byte but before recording it in the window. */
void streamRead(int offset, int size, unsigned char *out, int whole)
{
    /* guess: the PAL layout leaves eight bytes between the indexed window
     * and pos. The words before resume and mask have no known use here. */
    static unsigned char *cursor;           /* 0x8018BD7C */
    static unsigned char window[WINDOW + 8];
    static int pos;                         /* 0x8018CD88 */
    static struct {
        unsigned char unk8C[4];
        unsigned char resume;
    } state;
    static int copyIndex;                   /* 0x8018CD94 */
    static int value;
    static int length;                      /* last index of a copy */
    static int copyOffset;
    static short streamEnded;
    static unsigned char flags;
    static struct {
        unsigned char unkA8[4];
        unsigned char mask;
    } group;
    static int historyStart;                /* guess: seek limit at 0x8018CDB0 */

    /* guess: the boundary checks use a reference to the requested start.
     * Each one reloads the argument, including in the middle of a copy. */
    const int *requestStart = &offset;

    if (!gStreamMode) {
        return;
    }
    /* Whole packed files select the decoder by level, even though all PAL directory tags are 1. */
    if (whole) {
        if (!gLevel) {
            decodeLzssDirect(gStreamBuffer, out);
        } else {
            decodeHuffmanLzss(gStreamBuffer, out);
        }
        return;
    }

    if (size < 0) {
        size = STREAM_UNBOUNDED;
    }
    /* To go back, begin again. Then go on to offset, and finish what the last call broke off. */
    if (!gStreamPosition || offset < gStreamPosition) {
        gStreamPosition = 0;
        cursor = gStreamBuffer;
        if (gStreamRefills) {
            streamFill();
        }
        pos = 1;
        state.resume = RESUME_NONE;
        streamEnded = 0;
    }

    historyStart = offset - WINDOW - (MAX_COPY + 1);
    SEEK_TO(offset);

    if (state.resume == RESUME_LITERAL) {
        state.resume = RESUME_NONE;
        if (out) {
            goto putLiteral;
        } else {
            goto skipLiteral;
        }
    }
    if (state.resume == RESUME_COPY) {
        state.resume = RESUME_NONE;
        if (out) {
            goto putCopy;
        } else {
            goto skipCopy;
        }
    }

    /* Near the requested end a copy may need to stop mid-run. */
    if (gStreamMode == STREAM_LZSS) {
        if (out) {
            group.mask = 0;
            for (;;) {
                NEXT_FLAG();
                if (flags & group.mask) {
                    value = *cursor++;
                    *out++ = value;
                    gStreamPosition++;
                    if (gStreamPosition >= REQUEST_END) {
                        state.resume = RESUME_LITERAL;
                        return;
                    }
                    state.resume = RESUME_NONE;
putLiteral:
                    APPEND_BYTE();
                } else {
                    length = *cursor++;
                    copyOffset = *cursor++;
                    copyOffset += (length & 15) << 8;
                    length >>= 4;
                    length++;
                    if (!copyOffset) {
                        streamEnded = 1;
                        return;
                    }
                    if (gStreamPosition >= REQUEST_END - (MAX_COPY + 1)) {
                        for (copyIndex = 0; copyIndex <= length; copyIndex++) {
                            value = window[(copyOffset + copyIndex) & (WINDOW - 1)];
                            *out++ = value;
                            gStreamPosition++;
                            if (gStreamPosition >= REQUEST_END) {
                                state.resume = RESUME_COPY;
                                return;
                            }
                            state.resume = RESUME_NONE;
putCopy:
                            APPEND_BYTE();
                        }
                    } else {
                        gStreamPosition = gStreamPosition + length + 1;
                        for (copyIndex = 0; copyIndex <= length; copyIndex++) {
                            value = window[(copyOffset + copyIndex) & (WINDOW - 1)];
                            *out++ = value;
                            APPEND_BYTE();
                        }
                    }
                }
                group.mask <<= 1;
            }
        } else {
            /* Seeking advances the same window without writing output. */
            group.mask = 0;
            for (;;) {
                NEXT_FLAG();
                if (flags & group.mask) {
                    value = *cursor++;
                    gStreamPosition++;
                    if (gStreamPosition >= REQUEST_END) {
                        state.resume = RESUME_LITERAL;
                        return;
                    }
                    state.resume = RESUME_NONE;
skipLiteral:
                    APPEND_BYTE();
                } else {
                    length = *cursor++;
                    copyOffset = *cursor++;
                    copyOffset += (length & 15) << 8;
                    length >>= 4;
                    length++;
                    if (!copyOffset) {
                        return;
                    }
                    if (gStreamPosition >= REQUEST_END - (MAX_COPY + 1)) {
                        for (copyIndex = 0; copyIndex <= length; copyIndex++) {
                            value = window[(copyOffset + copyIndex) & (WINDOW - 1)];
                            gStreamPosition++;
                            if (gStreamPosition >= REQUEST_END) {
                                state.resume = RESUME_COPY;
                                return;
                            }
                            state.resume = RESUME_NONE;
skipCopy:
                            APPEND_BYTE();
                        }
                    } else {
                        gStreamPosition = gStreamPosition + length + 1;
                        for (copyIndex = 0; copyIndex <= length; copyIndex++) {
                            value = window[(copyOffset + copyIndex) & (WINDOW - 1)];
                            APPEND_BYTE();
                        }
                    }
                }
                group.mask <<= 1;
            }
        }
    }
}
