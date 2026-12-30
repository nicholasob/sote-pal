#ifndef SOTE_BOOT_H
#define SOTE_BOOT_H

#define RESOURCE_COUNT 32
#define RESOURCE_NAME_SIZE 64

/* The high byte of a size selects the reader. The low 24 bits give
 * the byte count. The startup scan also reads into the name table. */
typedef struct {
    unsigned int sizeAndType[RESOURCE_COUNT];
    unsigned char name[RESOURCE_COUNT][RESOURCE_NAME_SIZE];
} ResourceDirectory;

/* The header is at ROM 0x1E70, loaded at 0x80001270. The program and sound
 * driver read its first fields. The main loader reads the file directory.
 * guess: field names and the meanings of the ends of the ROM ranges. */
typedef struct {
    char magic[4];
    unsigned short flags; /* guess: meaning of the field at +4 */
    unsigned short compressed;
    int start;
    int end;
    /* guess: ROM ranges used in func_80006618. The table address is passed to the bank loader. */
    unsigned int bankStart;       /* +0x10 */
    unsigned int bankEnd;         /* +0x14 */
    unsigned char *table;         /* +0x18 */
    unsigned char *tableEnd;
    unsigned char *sprites;       /* +0x20 */
    unsigned char *spritesEnd;
    unsigned char *textures;      /* +0x28 */
    unsigned char *texturesEnd;
    unsigned char *archiveStart;  /* +0x30, display lists */
    unsigned char *archiveEnd;
    unsigned int unk38[2];
    unsigned int address[RESOURCE_COUNT];  /* +0x40 */
    union {
        ResourceDirectory files;          /* sizes at +0xC0, names at +0x140 */
        unsigned int words[sizeof(ResourceDirectory) / sizeof(unsigned int)];
    } directory;
} BootHeader;

extern BootHeader D_80001270;

#define LZ_WINDOW 4096

void bootHook(void);
unsigned char *decodeLzss(unsigned char *src, unsigned char *out);
unsigned char *decodeMain(unsigned char *src, unsigned char *dest);

#endif
