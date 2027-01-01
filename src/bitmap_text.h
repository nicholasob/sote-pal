#ifndef SOTE_BITMAP_TEXT_H
#define SOTE_BITMAP_TEXT_H

extern unsigned short *gBitmapTextCursor; /* where the next character goes */

void bitmapTextDraw(const unsigned char *text, int count, unsigned short color, unsigned short shadow);
void bitmapTextDrawGlyph(int character, unsigned short color, unsigned short shadow);
void bitmapTextFormatNumber(unsigned short value, unsigned char *text);

#endif
