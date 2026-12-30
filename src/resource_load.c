#include "render.h"
#include "os/processor.h"
#include "main_init.h"
#include "input.h"
#include "screen.h"
#include "stream.h"
#include "camera.h"
#include "view_setup.h"
#include "overlay.h"
#include "node_state.h"
#include "level_rings.h"
#include "actor.h"
#include "area.h"
#include "path.h"
#include "terrain.h"
#include "resource.h"
#include "glyph.h"
#include "savegame.h"
#include "sound_driver.h"
#include "os/video.h"
#include "troop.h"
#include "control_layout.h"

/* guess: the file after the initial threads holds the main I/O queues,
 * matrix banks, level loading and the stream reader. The switch table
 * begins immediately after the projection constant. */

#define EVENT_SI 5
#define EVENT_RESET 14
#define MAX_STREAM_BYTES 4000000
#define DIRECTORY_BYTES 24000
#define DISPLAY_BUFFER_BYTES 256000
#define LEVEL_SPRITES 80
#define DISPLAY_END (-2)

#define ALIGN_ADDRESS(p, mask) ((unsigned char *)(((unsigned int)(p) + (mask)) & ~(mask)))
#define WINDOW 4096

#define ENTRY_COUNT 80

/* guess: the state at the beginning of a level, as it is stored in the level file */
typedef struct LevelState {
    Camera *cameras;                        /* 0x000 */
    int unk4;
    int unk8;
    int unkC;
    Area *areas;
    int unk14;
    PathPoint *path;
    int terrainCount;
    Terrain *terrains;
    Point entryPosition[ENTRY_COUNT];       /* 0x024 */
    Color entryColor[ENTRY_COUNT];          /* 0x164 */
    ActorList **actorLists;
    short shotNext[LEVEL_GROUP_COUNT];
    short shotFirst[LEVEL_GROUP_COUNT];
    short shotEnd[LEVEL_GROUP_COUNT];
    short particleFirst[LEVEL_GROUP_COUNT];
    short particleNext[LEVEL_GROUP_COUNT];
    short particleLast[LEVEL_GROUP_COUNT];
    NodeState nodes;                        /* 0x2F0 */
    float near;                             /* 0xFEC */
    float far;                              /* 0xFF0 */
    float fieldOfView;                      /* 0xFF4 */
} LevelState;

extern int D_800D4040;
extern int D_800D4044;
extern int D_800E90C4;
extern short D_800D1390;
extern int D_800DDE20;
extern float D_800DE134;
extern int D_800E2CBC;
extern int D_800E7F98;

/* guess: program option, audio, control and debug-render flags from the main .data block */
int D_800D5B30 = 0;
int D_800D5B34 = 0;
int D_800D5B38 = 1;
int D_800D5B3C = 1;
float D_800D5B40 = 1.0f;
float D_800D5B44 = 1.0f;
short D_800D5B48 = 0;
unsigned char D_800D5B4C = 0;
unsigned char D_800D5B50 = 0;
unsigned char D_800D5B54 = 0;
unsigned char D_800D5B58 = 0;
/* guess: an unused flag after the last byte option. Two shorts or an
 * integer with value zero give the same four-byte step. */
unsigned char D_800D5B5C = 0;
short D_800D5B60 = 0;    /* startup hold */
short D_800D5B64 = 6;    /* guess: initial display or camera index */
/* guess: another startup halfword before the stream state. */
short D_800D5B68 = 0;
short D_800D5B6C = 1;
short D_800D5B70 = 0;
unsigned char D_800D5B74 = 0;
short D_800D5B78 = -1;
/* guess: a state value between the last load flag and the packed flag. */
short D_800D5B7C = 0;
int D_800D5B80 = 1;
short D_800D5B84 = 1;
short D_800D5B88 = -1;
/* guess: active frame dynamic bank, initialized to the first bank */
Dynamic *D_800D5B8C = D_80116FA0;

/* Both frame banks are flushed together in func_800BC260. */
Dynamic D_80116FA0[2];
OSMesgQueue D_8013E330;
OSMesgQueue D_8013E348;
OSMesgQueue D_8013E360;
/* guess: room for two further queues. There is no identified caller. */
unsigned char D_8013E378[48];
OSMesgQueue D_8013E3A8;
OSMesg D_8013E3C0[50];
OSMesg D_8013E488[1];
OSMesg D_8013E48C[1];
OSMesg D_8013E490[16];
/* guess: five more message words would fit before the level state. */
unsigned char D_8013E4D0[20];

short D_8013E4E4;
short D_8013E4E6;
unsigned char D_8013E4E8;
unsigned char D_8013E4E9;
char *D_8013E4EC;
int D_8013E4F0;
int D_8013E4F4;
int D_8013E4F8;
struct DrawNode *D_8013E4FC;
void *D_8013E500;
Sprite **D_8013E504;
char **D_8013E508;
int D_8013E50C;
short D_8013E510;
void *D_8013E514;

/* func_800BB288 stores the 16 upper halfwords before the 16 lower ones. */
typedef short NodeMatrix[32];

NodeMatrix D_8013E518[2][1024];
/* guess: the half-bank ends at the depth storage. Only indices 0 to 116
 * occur in PAL level records. A separate reserve fits equally well. */
NodeMatrix D_8015E518[512];

/* The directory and then the 320 by 240 depth image use the first
 * 64-byte aligned address. PAL skips 40 bytes. guess: reserve 64 bytes
 * for alignment, leaving 24 before the stream reader. */
#define DEPTH_PIXELS (320 * 240)
unsigned char D_80166518[64 + DEPTH_PIXELS * sizeof(unsigned short)];

/* Shared state for the stream and its decoder. */
int D_8018BD58;
int D_8018BD5C;
unsigned char *D_8018BD60;
unsigned char *D_8018BD64;
int D_8018BD68;
int D_8018BD6C;
unsigned int D_8018BD70;
unsigned int D_8018BD74;
unsigned int D_8018BD78;

short *func_80019680(int index)
{
    return D_8013E518[D_8013E4E9][index];
}

short *func_800196A4(int index)
{
    return D_8015E518[index];
}

int func_800BE5D0(OSIoMesg *request, int priority, int direction, unsigned int devAddr,
                  void *dramAddr, unsigned int size, OSMesgQueue *returnQueue);
int func_800C1C80(unsigned int address, unsigned int *data);

/* Reads from the cartridge by DMA and waits for the end. */
void func_800196B8(unsigned int devAddr, void *dramAddr, unsigned int size)
{
    OSIoMesg request;
    OSMesg message;

    func_800BE520(dramAddr, size);
    func_800BE5D0(&request, 0, 0, devAddr, dramAddr, size, &D_8013E330);
    func_800BE6E0(&D_8013E330, &message, 1);
}

/* Reads from the cartridge word by word. */
void func_8001972C(unsigned int devAddr, void *out, int size)
{
    unsigned int word;
    unsigned int *words = out;
    unsigned char *from;
    unsigned char *to;

    while (size >= 4) {
        func_800C1C80(devAddr, &word);
        *words++ = word;
        devAddr += 4;
        size -= 4;
    }
    if (size > 0) {
        func_800C1C80(devAddr, &word);
        to = (unsigned char *)words;
        from = (unsigned char *)&word;
        while (size > 0) {
            *to++ = *from++;
            size--;
        }
    }
}

/* guess: addresses set by the linker. The first two enclose the program, the others the only level of an unpacked cartridge. */
extern char D_80001E40[];
extern unsigned char D_80198010[];
extern char D_007BD4E0[];
extern char D_007E75D0[];

void func_800C1CC0(OSMesgQueue *queue, OSMesg message, int retraceCount);

/* Creates the message queues of the main thread and notes where the program and the levels are. */
void func_800197D8(void)
{
    short count;

    func_800BE940(&D_8013E330, D_8013E3C0, 50);
    func_800BE6E0(&D_8013E330, 0, 0);
    func_800BE940(&D_8013E348, D_8013E488, 1);
    func_800C1CC0(&D_8013E348, (OSMesg)3, 1);
    func_800BE940(&D_8013E3A8, D_8013E48C, 1);
    func_800C0950(EVENT_RESET, &D_8013E3A8, (OSMesg)1);
    func_800BE940(&D_8013E360, D_8013E490, 16);
    func_800C0950(EVENT_SI, &D_8013E360, (OSMesg)1);
    func_8001C0A4(&D_8013E360, &D_8013E348);
    func_8001C2F0();
    func_800C19B0(1);

    D_8013E4EC = D_80001E40;
    D_8013E4F0 = (int)D_80198010 - (int)D_80001E40;
    D_8013E4F4 = D_80001270.start;
    D_8013E4F8 = D_80001270.end - D_80001270.start;
    if (D_80001270.compressed == 0) {
        D_80001270.directory.files.sizeAndType[0] = (int)D_007E75D0 - (int)D_007BD4E0;
        D_800D5B80 = 0;
        D_8013E4E4 = 0;
        D_8013E510 = 1;
    } else {
        D_800D5B80 = 1;
        D_8013E4E4 = 1;
        /* PAL has 32 nonzero sizes. This scan continues four words into the first name. */
        count = 0;
        while (D_80001270.directory.words[count] != 0) {
            count++;
        }
        D_8013E510 = count;
    }
}

/* Stops the game when the reset button was pressed. */
int func_80019998(void)
{
    if (func_800BE6E0(&D_8013E3A8, 0, 0) != -1) {
        func_800C19B0(1);
        func_8001C2C8();
        while (1) {
        }
    }
    return 0;
}

/* Takes over the state of a level that was just loaded and prepares the projection. */
void func_800199E4(LevelState *level)
{
    int i;
    float scale;
    FixedMat4 projection;

    D_800D1380 = level->cameras;
    D_800D5B64 = level->unk4;
    D_800D4040 = level->unk8;
    D_800D4044 = level->unkC;
    D_800D5AB0 = level->areas;
    D_800E90C4 = level->unk14;
    D_800D5C20 = level->path;
    D_800DDCE4 = level->terrainCount;
    D_800DDCE0 = level->terrains;
    D_80113E00 = level->actorLists;
    for (i = 0; i < ENTRY_COUNT; i++) {
        D_801126D0[i].x = level->entryPosition[i].x;
        D_801126D0[i].y = level->entryPosition[i].y;
        D_80112810[i].red = level->entryColor[i].red;
        D_80112810[i].green = level->entryColor[i].green;
        D_80112810[i].blue = level->entryColor[i].blue;
        D_80112810[i].alpha = level->entryColor[i].alpha;
        D_80112950[i] = 0;
    }
    for (i = 0; i < LEVEL_GROUP_COUNT; i++) {
        D_800DE0E0[i] = level->shotNext[i];
        D_800DE0EC[i] = level->shotFirst[i];
        D_800DE0F8[i] = level->shotEnd[i];
    }
    for (i = 0; i < LEVEL_GROUP_COUNT; i++) {
        D_8018F350[i] = level->particleNext[i];
        D_8018F340[i] = level->particleFirst[i];
        D_8018F360[i] = level->particleLast[i];
    }
    D_80113100 = level->nodes;

    D_801944E0.fieldOfView = level->fieldOfView;
    D_801944E0.aspect = 4.0f / 3.0f;
    scale = func_800BAE60();
    D_801944E0.fieldOfView = scale * D_801944E0.fieldOfView;
    scale = func_800BAE60();
    D_801944E0.aspect = D_801944E0.aspect / scale;
    D_801944E0.near = level->near;
    D_801944E0.far = level->far;
    func_800C1F60(projection, &D_801944E0.wScale, D_801944E0.fieldOfView, D_801944E0.aspect,
                  D_801944E0.near, D_801944E0.far, 1.0f);
    func_800BB3F0(D_801944E0.projection, (short *)projection);
}

#define ALIGN16(x) (x) += 15; (x) &= ~15

/* The highest byte of a stored pointer says what it points to, the rest is an index. */
#define POINTER_KIND ((int)0xFF000000)
#define POINTER_INDEX 0x00FFFFFF

/* guess: the beginning of the texture file */
typedef struct TextureHeader {
    int count;
    int unk4[3];
} TextureHeader;

/* guess: the addresses for which the three files were linked, set by the linker */
extern char D_80400000[];
extern char D_80700000[];
extern char D_80900000[];

extern struct Area *D_800D13B8;
extern int D_800E2B9C;
extern int D_800E319C;

/* Loads a texture at *next, unless it is already loaded. */
int func_80019CF0(int index, int *textures, int *next, int count)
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
    if (textures[index] != 0) {
        return textures[index];
    }
    offsetAt = index * 4 + 0x10;
    func_8001972C((int)(D_80001270.textures + offsetAt), &offset, 4);
    sizeAt = (count + index) * 4 + 0x14;
    func_8001972C((int)(D_80001270.textures + sizeAt), &size, 4);
    size *= 4;
    source = (int)(D_80001270.textures + offset) - (int)D_80900000;
    func_8001972C(source, (void *)*next, size);
    address = *next;
    *next += size;
    textures[index] = address;
    return address;
}

/* Turns the stored pointers in the state of a level into addresses. */
int *func_80019DE4(Level *level, int *next, int *textures)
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
    TextureHeader header;

    slot = textures;
    /* guess: on one line in the original, the order of the instructions depends on it */
    for (i = 0; i < TEXTURE_COUNT; i++) { slot[i] = 0; }
    func_8001972C((int)D_80001270.textures, &header, sizeof(header));
    map = level->state;
    if (map == 0) {
        return 0;
    }
    bits = map->bits;
    /* guess: the size has a name and the word count has none. PAL has ten words above the header. */
    size = map->size;
    data = &map->bits[(((size + 31) >> 5) + 3) / 4];
    word = data;
    for (i = 0; i < (size >> 2); i++) {
        mask = 1U << (31 - (i & 31));
        if (bits[i >> 5] & mask) {
            index = *word & POINTER_INDEX;
            kind = *word & POINTER_KIND;
            switch (kind) {
            case 0x01000000:
                *word = level->array1 + index * 0x48;
                break;
            case 0x02000000:
                *word = level->array2 + index * 0x48;
                break;
            case 0x03000000:
                *word = level->array3 + index * 0x14;
                break;
            case 0x04000000:
                *word = level->array4 + index * 0x18;
                break;
            case 0x05000000:
                *word = level->array5 + index * 0x18;
                break;
            case 0x06000000:
                *word = level->array6 + index * 0x2C;
                break;
            case 0x07000000:
                *word = level->array7 + index * 0xC;
                break;
            case 0x08000000:
                *word = (int)level->displays + index * sizeof(DisplayRef);
                break;
            case 0x09000000:
                *word = func_80019CF0(index, textures, next, header.count);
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

void func_8001A0B0(void)
{
    D_800E2B9C = 0;
    D_800E319C = 0;
    D_800D13B8 = 0;
}

/* Relocate the palette, tile table and image pointers into the buffer after the sprite. */
int func_8001A0CC(int offsets, int *entry, int next)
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
    func_8001972C(offsetAt, &offset, 4);
    sprite = (Sprite *)next;
    headerBytes = sizeof(Sprite);
    free = next + headerBytes;
    ALIGN16(free);
    next = free;
    headerSource = (int)D_80001270.sprites + offset - (int)D_80700000;
    func_8001972C(headerSource, sprite, headerBytes);
    *entry = (int)sprite;
    if (sprite->palette != 0) {
        pixelSource = (int)D_80001270.sprites + (int)sprite->palette - (int)D_80700000;
        size = offset - (int)sprite->palette;
        dest = (void *)free;
        func_8001972C(pixelSource, dest, size);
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

/* Loads a display list file and replaces its first command by one that sets segment 4 to the file. */
int func_8001A20C(DisplayFile *file, int **list, int *start, int next, int count, int flag)
{
    int offset;
    int size;
    int address;
    unsigned int source;
    int *command;

    D_8013E50C = 0;
    size = file->end - file->start;
    offset = file->start - (int)D_80400000;
    command = (int *)(file->list - file->start + next);
    if (D_8013E4E4) {
        func_8001B2E8(offset, size, (unsigned char *)next, 0);
    } else {
        source = (int)(D_80001270.archiveStart + offset);
        func_8001972C(source, (void *)next, size);
    }
    address = command[0];
    D_8013E50C = command[1];
    address = next - address;
    command[1] = address;
    command[0] = 0xBC001006;
    *list = command;
    *start = next;
    return next + size;
}

void func_8001A2F4(Level *level, int next)
{
    int i;
    int address;
    const unsigned int alignMask = 64 - 1;
    unsigned char *depthBase = D_80166518;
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
     * of the texture header. The multiply result goes unread. */
    int pixelBytes;
    int bufferBytes = D_800D5C08 * pixelBytes;

    int *directory;
    const int headerWords = sizeof(*header) / sizeof(int);
    const int fileWords = sizeof(DisplayFile) / sizeof(int);
    int count;
    unsigned char *tableBase;
    /* guess: the three sets of destinations are managed together. */
    struct DisplayPatches {
        int ***lists;
        int **starts;
        short **counts;
    } patches;
    int index;
    int slotWord;

    int archiveType;
    const int listCapacity = DISPLAY_BUFFER_BYTES;
    unsigned char *archiveBuffer;
    DisplayFile *file;
    int **destList;
    int fileWord;
    int highest;

    int spriteOffsets;
    const unsigned int typeMask = 0xFF000000;
    const unsigned int spriteTag = 0xAA000000;
    int j;
    int sprite;
    int searchStart;

    alignedNext = ALIGN_ADDRESS(next, alignMask);
    D_8018D000 = alignedNext;
    address = next; /* guess: PAL aligns $a1 itself at 0x8001A30C and copies it at 0x8001A360. */
    D_8018D000 = (unsigned char *)D_8018D000 + bufferBytes;
    depthBuffer = ALIGN_ADDRESS(depthBase, alignMask);
    D_8018D000 = depthBuffer;
    spriteOffsets = (int)D_80001270.sprites;

    /* Each tagged sprite is loaded once, then its aliases are replaced. */
    for (i = 0; i < LEVEL_SPRITES; i++) {
        if ((sprite = level->sprites[i]) && (level->sprites[i] & typeMask) == spriteTag) {
            address = func_8001A0CC(spriteOffsets, &level->sprites[i], address);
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
    directory = (int *)D_8018D000;
    request.source = (unsigned int)D_80001270.archiveStart;
    func_8001AE78(request.source, request.bytes, D_8013E4E4,
                  (unsigned char *)directory, request.capacity);
    func_8001B2E8(request.offset, request.bytes, (unsigned char *)directory, request.whole);
    header = (struct DirectoryHeader *)directory;
    count = header->counts[0];
    directory += headerWords;

    /* Three parallel tables point to the fields to patch for each file. */
    tableBase = (unsigned char *)directory + request.bytes;
    patches.lists = (int ***)tableBase;
    patches.starts = (int **)(patches.lists + count);
    patches.counts = (short **)(patches.starts + count);
    for (i = 0; i < count; i++) { patches.lists[i] = 0; }

    highest = -1;
    /* PAL checks the directory word for this slot, then queues by file index. */
    for (i = 0; level->displays[i].data.index != DISPLAY_END; i++) {
        index = level->displays[i].data.index;
        slotWord = i * fileWords;
        if (index < 0 || index >= count || !directory[slotWord]) {
            level->displays[i].data.list = 0;
            level->displays[i].start = 0;
            level->displays[i].count = 0;
        } else {
            if (index > highest) {
                highest = index;
            }
            patches.lists[index] = &level->displays[i].data.list;
            patches.starts[index] = &level->displays[i].start;
            patches.counts[index] = &level->displays[i].count;
        }
    }
    level->displays[i].data.list = 0;

    /* Reopen the complete archive for the individual reads. */
    archiveType = D_8013E4E4;
    if (archiveType) {
        archiveBuffer = (unsigned char *)address;
        func_8001AE78((unsigned int)D_80001270.archiveStart,
                      D_80001270.archiveEnd - D_80001270.archiveStart,
                      archiveType, archiveBuffer, listCapacity);
    }
    func_800BAD48();
    for (i = 0; i <= highest; i++) {
        destList = patches.lists[i];
        if (destList) {
            fileWord = i * fileWords;
            file = (DisplayFile *)&directory[fileWord];
            address = func_8001A20C(file, destList, patches.starts[i], address, count, 1);
            *patches.counts[i] = D_8013E50C;
        }
    }
}

extern void func_800077D0(void);
extern void func_800093DC(short index, short x, short y);
extern void func_800095D0(void);
extern void func_80009998(short index);
extern void func_80011DB4(void);
extern void func_80026090(void);
extern void func_800264D0(int pause);
extern void func_80035F74(void);
extern void func_8005B684(void);
extern void func_800B9858(void);
extern void func_800B98D0(double value);
extern void func_800BD998(void);

void func_8001A768(Level *level, int next)
{
    int setting;
    /* guess: one load record holds the pointers saved at 0x24(sp) and 0x28(sp). */
    struct LevelLoad {
        unsigned char *end;
        LevelState *state;
    } storage;
    struct LevelLoad *load = &storage;
    LevelState *state;
    int *textures;
    int *data;

    load->end = D_8018D008[PICTURE_COUNT - 1];
    func_800BBB48(50.0f, 300.0f);
    textures = (int *)((unsigned int)(load->end - TEXTURE_COUNT * sizeof(int)) & ~15);
    data = func_80019DE4(level, &next, textures);
    D_8013E500 = level->vertices;
    D_8013E4FC = *level->array;
    D_8013E504 = (Sprite **)level->sprites;
    D_8013E508 = level->names;
    load->state = (LevelState *)data;
    func_8001A2F4(level, next);
    /* PAL reloads the state before clearing the camera flag at 0x8001A808. */
    state = load->state;
    D_800D1390 = 0;
    func_800199E4(state);
    func_80011DB4();
    func_8001A0B0();
    func_800BD998();
    func_800BBD20(0, 0, 0);
    func_800BBBA8(-1, -1, 0, 0, 0);
    D_80113100.unkCF4 |= 1;
    func_800077D0();
    D_800E7374 = 0;
    func_80035F74();
    D_800D5BD4[D_800D5BD0].dither = 1;

    setting = D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk1;
    if (setting > 3) {
        setting = 3;
        D_800D5B30 = 1;
    } else {
        D_800D5B30 = 0;
    }
    D_80113100.difficulty = setting;
    if (D_800DE134 > 0.0f || D_80113100.difficulty <= 0 || D_80113100.difficulty > 3) {
        D_800D5B30 = 0;
        D_80113100.difficulty = 2;
    }
    func_8005B684();
    D_800E7F98 = 1;
}

void func_8001A94C(void)
{
    func_800264D0(0);
    D_800E2CBC = 0;
    func_800093DC(-101, -1000, -1000);
    func_800093DC(-102, -1000, -1000);
    func_800BBBA8(-1, -1, 0, 0, 0);
}

void func_8001A9AC(unsigned int address, unsigned char *dest, int size, int type)
{
    func_800BAD48();
    func_8001AE78(address, size, type, dest, MAX_STREAM_BYTES);
    func_8001B2E8(0, -1, dest, 1);
}

void func_8001AA0C(short index, short first)
{
    Level *loaded = (Level *)D_80198010;
    int size;
    int type;
    unsigned int address;

    if (D_800D5B84) {
        D_800DE124 = 2;
    } else {
        D_8013E514 = D_8018D008[PICTURE_COUNT - 1];
        func_800C1FC0(D_8013E514);
    }
    D_800D5B84 = 1;
    address = D_80001270.address[index];
    type = D_80001270.directory.files.sizeAndType[index] >> 24;
    type &= 0xFF;
    size = D_80001270.directory.files.sizeAndType[index];
    size &= 0xFFFFFFU;
    func_800C2010(loaded, D_80001270.directory.files.sizeAndType[D_8013E4E6] & 0xFFFFFF);
    D_8013E4E6 = index;
    func_8001A9AC(address, (unsigned char *)loaded, size, type);
    func_8001A768(loaded, (loaded->end - loaded->start) + (int)loaded);
    func_8001A94C();
}

void func_8001AB1C(short level, short first)
{
    func_800C19B0(1);
    func_8001C2C8();
    func_800065E8();

    if (!D_80001270.address[level]) {
        if (first) {
            /* The PAL branch tests this flag but both paths skip the load. */
        }
    } else {
        func_8001AA0C(level, first);
        func_80026090();
        func_800095D0();
        func_80009998(D_800D5B64);
        D_8013E4E6 = level;
        D_800DDE20 = 0;
        func_800093DC(-201, -1000, -1000);
        func_80006C30(D_80001270.directory.files.name[level]);
        func_800B98D0(-1.0);
        func_800B9858();
    }

    if (D_800D5B88 != -1) {
        D_8013E4E6 = D_800D5B88;
    }
    switch (D_8013E4E6) {
    case 0:
    case 1:
    case 7:
    case 9:
    case 11:
    case 13:
    case 16:
    case 18:
    case 19:
    case 23:
    case 24:
    case 28:
    case 31:
        func_8000D820(16);
        break;
    default:
        func_8000D820(12);
        break;
    }

    D_800E9170.fields[0].yScale = 0x35C;
    D_800E9170.fields[1].yScale = 0x35C;
    D_800E9170.fields[0].vStart = 0x2F0260;
    D_800E9170.fields[1].vStart = 0x2F0260;
}

unsigned char *func_8001AC7C(int index)
{
    if (!D_80001270.address[index]) {
        return 0;
    }
    return D_80001270.directory.files.name[index];
}

void func_8001ACB0(int index)
{
    if (index == -1) {
        index = D_8013E4E6 + 1;
        D_800D5B84 = 0;
    }
    if (index >= RESOURCE_COUNT) {
        index = 2;
    }
    if (!D_80001270.address[index]) {
        index = 0;
    }
    if (D_80001270.address[index]) {
        func_8001C244(320, 240);
        D_800D5B74 = 2;
        D_800D5B78 = index;
    }
}

void func_8001AD48(void)
{
    unsigned int address = streamStart;
    unsigned int bytes = bufferSize;

    if (address + bytes > streamStart + streamSize) {
        bytes = streamStart + streamSize - address;
    }
    if ((int)bytes >= 0) {
        func_800196B8(address, bufferStart, bytes);
        refillCount = 0;
        nextAddress = address + bytes;
    }
}

unsigned char *func_8001ADBC(unsigned char *cursor)
{
    unsigned int limit;
    unsigned int bytes;
    unsigned int address;
    unsigned int end;
    unsigned char *readEnd;
    unsigned char *aligned;

    /* Back up over the unread bytes, then round the device address down. */
    refillCount++;
    address = nextAddress - (bufferEnd - cursor);
    aligned = (unsigned char *)(address & ~15);
    bytes = bufferSize;
    limit = (unsigned int)aligned + bytes;
    end = streamStart + streamSize;
    if (limit > end) {
        bytes = end - (unsigned int)aligned;
    }
    readEnd = aligned + bytes;
    nextAddress = (unsigned int)readEnd;
    func_800BAD48();
    func_800196B8((unsigned int)aligned, bufferStart, bytes);
    return (address - (unsigned int)aligned) + bufferStart;
}

void func_8001AE78(unsigned int start, int size, int type, unsigned char *dest, int capacity)
{
    unsigned char *end = D_8018D008[PICTURE_COUNT - 1];

    streamPosition = 0;
    if (size < capacity) {
        capacity = size;
    }
    bufferSize = capacity;
    bufferStart = (unsigned char *)((unsigned int)(end - bufferSize) & ~15);
    bufferEnd = bufferStart + bufferSize;
    streamType = type;
    streamStart = start;
    streamSize = size;
    /* Raw transfers go directly to their destination. */
    if (!streamType) {
        bufferStart = dest;
        bufferSize = size;
        bufferEnd = bufferStart + bufferSize;
    }
    func_8001AD48();
}

/* Extract the high bits and slide in one byte per eight consumed bits. */
#define READ_BITS(value, width)                          \
    {                                                    \
        (value) = (bits << used) >> (32 - (width));      \
        used += (width);                                 \
        while (used >= 8) {                              \
            bits = *src++ | (bits << 8);                 \
            used -= 8;                                   \
        }                                                \
    }

/* The input is preceded by a writable history window. */
unsigned char *func_8001AF38(unsigned char *src, unsigned char *out)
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
unsigned char *func_8001B1B4(unsigned char *src, unsigned char *out)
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
#define RESUME_LITERAL 1
#define RESUME_COPY 2

/* Both the read and seek loops consume the same flag groups and copy pairs. */
#define NEXT_FLAG()                                   \
    {                                                 \
        if (cursor >= bufferEnd - MAX_COPY) {         \
            cursor = func_8001ADBC(cursor);           \
        }                                             \
        if (group.mask == 0) {                        \
            flags = *cursor++;                        \
            group.mask = 1;                           \
        }                                             \
    }

#define APPEND_BYTE()                                 \
    {                                                 \
        window[pos++] = value;                        \
        pos &= WINDOW - 1;                            \
    }

/* Seek by decoding the gap without emitting bytes. */
#define SEEK_TO(target)                                                     \
    do {                                                                    \
        while (streamPosition < (target)) {                                 \
            func_8001B2E8(streamPosition, (target) - streamPosition, 0, 0);  \
        }                                                                   \
    } while (0)

/* A read can end after writing a byte but before recording it in the window. */
void func_8001B2E8(int offset, int size, unsigned char *out, int whole)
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

    if (!streamType) {
        return;
    }
    if (whole) {
        if (!D_8013E4E6) {
            func_8001B1B4(bufferStart, out);
        } else {
            decodeMain(bufferStart, out);
        }
        return;
    }

    if (size < 0) {
        size = 0x0FFFFFFF;
    }
    if (!streamPosition || offset < streamPosition) {
        streamPosition = 0;
        cursor = bufferStart;
        if (refillCount) {
            func_8001AD48();
        }
        pos = 1;
        state.resume = 0;
        streamEnded = 0;
    }

    historyStart = offset - WINDOW - (MAX_COPY + 1);
    SEEK_TO(offset);

    if (state.resume == RESUME_LITERAL) {
        state.resume = 0;
        if (out) {
            goto putLiteral;
        } else {
            goto skipLiteral;
        }
    }
    if (state.resume == RESUME_COPY) {
        state.resume = 0;
        if (out) {
            goto putCopy;
        } else {
            goto skipCopy;
        }
    }

    /* Near the requested end a copy may need to stop mid-run. */
    if (streamType == 1) {
        if (out) {
            group.mask = 0;
            for (;;) {
                NEXT_FLAG();
                if (flags & group.mask) {
                    value = *cursor++;
                    *out++ = value;
                    streamPosition++;
                    if (streamPosition >= REQUEST_END) {
                        state.resume = RESUME_LITERAL;
                        return;
                    }
                    state.resume = 0;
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
                    if (streamPosition >= REQUEST_END - (MAX_COPY + 1)) {
                        for (copyIndex = 0; copyIndex <= length; copyIndex++) {
                            value = window[(copyOffset + copyIndex) & (WINDOW - 1)];
                            *out++ = value;
                            streamPosition++;
                            if (streamPosition >= REQUEST_END) {
                                state.resume = RESUME_COPY;
                                return;
                            }
                            state.resume = 0;
putCopy:
                            APPEND_BYTE();
                        }
                    } else {
                        streamPosition = streamPosition + length + 1;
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
                    streamPosition++;
                    if (streamPosition >= REQUEST_END) {
                        state.resume = RESUME_LITERAL;
                        return;
                    }
                    state.resume = 0;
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
                    if (streamPosition >= REQUEST_END - (MAX_COPY + 1)) {
                        for (copyIndex = 0; copyIndex <= length; copyIndex++) {
                            value = window[(copyOffset + copyIndex) & (WINDOW - 1)];
                            streamPosition++;
                            if (streamPosition >= REQUEST_END) {
                                state.resume = RESUME_COPY;
                                return;
                            }
                            state.resume = 0;
skipCopy:
                            APPEND_BYTE();
                        }
                    } else {
                        streamPosition = streamPosition + length + 1;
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
