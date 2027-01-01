#ifndef SOTE_BOOT_H
#define SOTE_BOOT_H

#define RESOURCE_COUNT 32
#define RESOURCE_NAME_SIZE 64

/* The low 24 bits give the cartridge byte count. The high byte selects raw or packed input.
 * The level index selects the decoder for packed levels. The startup scan also reads into the name table. */
typedef struct {
    unsigned int sizeAndType[RESOURCE_COUNT];
    unsigned char name[RESOURCE_COUNT][RESOURCE_NAME_SIZE];
} ResourceDirectory;

/* The header is at ROM 0x1E70, loaded at 0x80001270. loadMain reads the compression flag
 * and the main program bounds. The level loader uses the directory that follows the archive ranges.
 * guess: the meanings of the unread ROM range ends. */
typedef struct {
    char magic[4];
    unsigned short flags;         /* guess: meaning of the field at +4 */
    unsigned short compressed;
    int start;
    int end;
    unsigned int bankStart;       /* +0x10, sound bank header (.ctl) */
    unsigned int bankEnd;         /* +0x14 */
    unsigned char *table;         /* +0x18, sound sample table (.tbl) */
    unsigned char *tableEnd;
    unsigned char *sprites;       /* +0x20, sprite archive */
    unsigned char *spritesEnd;
    unsigned char *curves;        /* +0x28, animation float curve archive */
    unsigned char *curvesEnd;
    unsigned char *textures;      /* +0x30, texture display-list archive */
    unsigned char *texturesEnd;
    unsigned int unk38[2];        /* +0x38, unused in PAL */
    unsigned int address[RESOURCE_COUNT];  /* +0x40 */
    union {
        ResourceDirectory files;          /* sizes at +0xC0, names at +0x140 */
        unsigned int words[sizeof(ResourceDirectory) / sizeof(unsigned int)];
    } directory;
} BootHeader;

extern BootHeader gBootHeader;

#define LZ_WINDOW 4096

void bootHook(void);
unsigned char *decodeLzss(unsigned char *src, unsigned char *out);
unsigned char *decodeHuffmanLzss(unsigned char *src, unsigned char *dest);

#endif
