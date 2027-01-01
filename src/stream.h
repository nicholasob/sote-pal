#ifndef SOTE_STREAM_H
#define SOTE_STREAM_H

/* Raw streams load directly. Mode 1 uses LZSS for incremental reads. Whole packed files select by level. */
#define STREAM_RAW 0
#define STREAM_LZSS 1

extern short gBlankOnLevelLoad; /* request two extra blank frames instead of swapping in the last buffer */

/* Stream state shared by the reader and incremental decoder. */
extern int gStreamPosition;
extern int gStreamMode;
extern unsigned char *gStreamBuffer;
extern unsigned char *gStreamBufferEnd;
extern int gStreamBufferSize;
extern int gStreamRefills;
extern unsigned int gStreamStart;
extern unsigned int gStreamSize;
extern unsigned int gStreamNextAddress;

unsigned char *levelGetName(int index);
void streamFill(void);
unsigned char *streamRefill(unsigned char *cursor);
void streamOpen(unsigned int start, int size, int type, unsigned char *dest, int capacity);
unsigned char *decodeLzssBits(unsigned char *src, unsigned char *out);
unsigned char *decodeLzssDirect(unsigned char *src, unsigned char *out);
void streamRead(int offset, int size, unsigned char *out, int whole);

#endif
