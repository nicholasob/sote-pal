#include "camera.h"
#include "frame_time.h"
#include "human.h"
#include "input.h"
#include "level.h"
#include "menu.h"
#include "overlay.h"
#include "render.h"
#include "screen.h"
#include "sequence.h"
#include "sprite_draw.h"
#include "libc/print.h"

/*
 * What lies flat over the picture: entries with a picture or a text, messages, bars and the fade.
 *
 * guess: one overlay unit. Both strings precede the numeric constants. The tile refers to the 16 by 1 RGBA16 image,
 * which remains external.
 */

extern unsigned short gOverlayWhitePixels[];

/* Both sprites use the same tile. */
Tile gOverlayWhiteTiles[1] = {
    { 16, 1, gOverlayWhitePixels }
};

/* Full-screen tinted/fade rectangle drawn over the scene. */
Sprite gOverlayCoverSprite = {
    0, 0, 16, 1, 1.0f, 1.0f, SPRITE_SWAPPED | SPRITE_BLEND,
    255, 255, 255, 255, 0, 1, 1, G_IM_FMT_RGBA, G_IM_SIZ_16b, gOverlayWhiteTiles
};

/* Black letterbox bars drawn at the top and bottom of cutscenes. */
Sprite gOverlayBarSprite = {
    0, 0, 16, 1, 1.0f, 1.0f, SPRITE_SWAPPED | SPRITE_BLEND,
    0, 0, 0, 255, 0, 1, 1, G_IM_FMT_RGBA, G_IM_SIZ_16b, gOverlayWhiteTiles
};

Point gOverlayPositions[OVERLAY_COUNT]; /* screen positions of overlay entries; OFF_SCREEN hides an entry */
Color gOverlayColors[OVERLAY_COUNT];    /* RGBA tint colors of overlay entries */
unsigned char gOverlayFlags[OVERLAY_COUNT]; /* ENTRY_FLIP_X, ENTRY_FLIP_Y, ENTRY_ADDS_AREA */

/* Queues a colored border rectangle to be drawn with glyph edges. */
void overlayAddBox(short left, short top, short right, short bottom,
                   short red, short green, short blue, short alpha)
{
    statusQueueBox(left, top, right, bottom, red, green, blue, alpha);
}

/* Sets the place of the portrait. The text of the message starts to the right of it. */
void overlaySetMessagePosition(int x, int y)
{
    gOverlayMessagePosition.x = x;
    gOverlayMessagePosition.y = y;
}

/* Hides any active message icon and text and resets the overlay message state. */
void overlayResetMessage(void)
{
    if (gOverlayMessageIcon >= 0) {
        overlaySetPosition(gOverlayMessageIcon, OFF_SCREEN, 0);
    }
    if (gOverlayMessageText >= 0) {
        overlaySetPosition(gOverlayMessageText, OFF_SCREEN, 0);
    }
    gOverlayMessageText = ENTRY_NONE;
    gOverlayMessageIcon = ENTRY_NONE;
    gOverlayMessageFlags = 0;
    gOverlayMessageTime = 0;
    gOverlayMessageDelay = 0.0f;
    overlaySetMessagePosition(45, 75);
}

/* Shows a timed message (and optional portrait icon), pausing on ~h hint strings. */
void overlayShowMessage(int icon, int entry, float seconds, int flags, const char *text)
{
    if (gDemoTime > 0.0) {
        return;
    }
    if (gOverlayMessageIcon >= 0) {
        overlaySetPosition(gOverlayMessageIcon, OFF_SCREEN, 0);
    }
    if (gOverlayMessageText >= 0) {
        overlaySetPosition(gOverlayMessageText, OFF_SCREEN, 0);
    }
    gOverlayMessageIcon = icon;
    gOverlayMessageText = entry;
    gOverlayMessageFlags = flags;
    gOverlayMessageTime = seconds;
    gOverlayMessageDelay = 1.0f;
    if (text != 0 && text[0] == '~' && text[1] == 'h') {
        gOverlayKind = OVERLAY_HINT;
        gOverlayTime = 1000000.0f;
    }
    if (text != 0) {
        overlaySetText(entry, text);
    } else {
        overlaySetText(entry, "");
    }
}

/*
 * Counts the pages of a text ("~b" begins a new one) and lets the first one wait for a button.
 * The pages are only counted: textDraw knows no "~b", still draws the whole text and shows the b.
 * With onlyMultiPage a text of one page is left alone. One of several begins at page 1, and 1 is returned.
 */
int overlayStartPages(const unsigned char *text, int onlyMultiPage)
{
    const unsigned char *p;

    gOverlayPageCount = 1;
    for (p = text; *p != 0; p++) {
        if (*p == '~' && p[1] == 'b') {
            gOverlayPageCount++;
        }
    }
    if (onlyMultiPage != 0) {
        if (gOverlayPageCount >= 2) {
            gOverlayPage = 1;
            gOverlayKind = OVERLAY_PAGES;
            gOverlayTime = 12.0f;
            return 1;
        }
        return 0;
    }
    gOverlayPage = 0;
    gOverlayKind = OVERLAY_PAGES;
    gOverlayTime = 12.0f;
    return 0;
}

/* Updates overlay timers, page or hint input, and the active message display. */
void overlayUpdate(int static1, int static2)
{
    float iconRed;
    float iconGreen;
    int x;
    int y;
    int iconBaseR;
    int iconBaseG;
    int iconBaseB;
    int iconBaseA;
    int icon;
    int textBaseR;
    int textBaseG;
    int textBaseB;
    int textBaseA;
    int alpha;
    float iconBlue;
    float iconAlpha;
    float iconColorScale;
    float iconAlphaScale;
    float textColorScale;
    float textAlphaScale;
    float scanlineAlpha;
    unsigned char staticRed;
    unsigned char staticGreen;
    unsigned char staticBlue;

    /* Remember which overlay handled the input before a hint or page closes. */
    gSequenceOverlayKind = gOverlayKind;
    if (gNoController != 0 && gOverlayTime > 5.0) {
        gOverlayTime = 5.0f;
    }
    if (gOverlayKind != OVERLAY_NONE) {
        gOverlayTime -= gFrameSeconds;
    }
    if (gOverlayKind == OVERLAY_HINT) {
        if (KEY(PAD_START) != 0 || gOverlayTime <= 0.0) {
            gOverlayKind = OVERLAY_HINT_ENDS;
        }
    } else if (gOverlayKind == OVERLAY_HINT_ENDS) {
        if (KEY(PAD_START) == 0) {
            gOverlayKind = OVERLAY_NONE;
            gOverlayMessageTime = 0.0f;
            gOverlayMessageDelay = 0;
            gHumanDeathTime = 0.0f;
            gHumanIdleTime = 0.0f;
            gHumanLookAroundTime = 0.0f;
        }
    } else if (gOverlayKind == OVERLAY_PAGES) {
        /* A fresh button press or an expired timer advances one page. The last page releases the game. */
        if (KEY(PAD_A) != 0 || KEY(PAD_B) != 0 || KEY(PAD_START) != 0) {
            if (gOverlayPageButtonHeld == 0) {
                gOverlayPageButtonHeld = 1;
                gOverlayTime = 0;
            }
        } else {
            gOverlayPageButtonHeld = 0;
        }
        if (gOverlayTime <= 0.0) {
            gOverlayPage++;
            if (gOverlayPage >= gOverlayPageCount) {
                gOverlayPage = 0;
                gOverlayKind = OVERLAY_NONE;
            } else {
                gOverlayTime = 12.0f;
            }
        }
    }

    if (gOverlayMessageDelay > 0.0) {
        gOverlayMessageDelay -= gFrameSeconds;
    }

    /* Pause message time during a blocking overlay, but keep the portrait and text flickering independently. */
    if (gOverlayMessageTime > 0.0) {
        if (gOverlayKind == OVERLAY_NONE) {
            gOverlayMessageTime -= gFrameSeconds;
        }
        if (gOverlayMessageFlags & OVERLAY_ICON_FLICKERS) {
            iconColorScale = (randomNumber() / 2147483648.0f) * 0.6 + 0.4;
            iconAlphaScale = (randomNumber() / 2147483648.0f) * 0.25 + 0.6;
        } else {
            iconAlphaScale = 1.0f;
            iconColorScale = 1.0f;
        }
        if (gOverlayMessageFlags & OVERLAY_TEXT_FLICKERS) {
            textColorScale = (randomNumber() / 2147483648.0f) * 0.4 + 0.6;
            textAlphaScale = (randomNumber() / 2147483648.0f) * 0.25 + 0.6;
        } else {
            textColorScale = 1.0f;
            textAlphaScale = 1.0f;
        }
        if (gOverlayMessageFlags & OVERLAY_GREEN) {
            iconBaseR = 0; iconBaseG = 255; iconBaseB = 0; iconBaseA = 255;
            textBaseR = 128; textBaseG = 255; textBaseB = 128; textBaseA = 255;
        } else {
            iconBaseR = 255; iconBaseG = 255; iconBaseB = 255; iconBaseA = 255;
            textBaseR = 255; textBaseG = 255; textBaseB = 255; textBaseA = 255;
        }

        /* Place the portrait and jitter the two static images around its origin. */
        x = gOverlayMessagePosition.x;
        y = gOverlayMessagePosition.y;
        icon = gOverlayMessageIcon;
        if (icon >= 0) {
            overlaySetPosition(icon, x, y);
            iconRed = iconBaseR * iconColorScale;
            iconGreen = iconBaseG * iconColorScale;
            iconBlue = iconBaseB * iconColorScale;
            iconAlpha = iconBaseA * iconAlphaScale;
            overlaySetColor(gOverlayMessageIcon, iconRed, iconGreen, iconBlue, iconAlpha);
        }
        if (gOverlayMessageFlags & OVERLAY_STATIC) {
            staticRed = iconBaseR * iconColorScale;
            staticBlue = iconBaseB * iconColorScale;
            staticGreen = iconBaseG * iconColorScale;
            overlaySetPosition(static1, (randomNumber() & 1) + x, (randomNumber() & 1) + y);
            alpha = 64;
            if (randomNumber() / 2147483648.0f < 0.05) {
                alpha = 255;
            }
            overlaySetColor(static1, staticRed, staticGreen, staticBlue, alpha * iconAlphaScale);
            overlaySetPosition(static2, (randomNumber() & 1) + x, (randomNumber() & 0x1F) + y);
            scanlineAlpha = 128.0f * iconAlphaScale;
            overlaySetColor(static2, staticRed, staticGreen, staticBlue, scanlineAlpha);
        }
        /* Leave space for the portrait only when one is present. */
        if (gOverlayMessageIcon < 0) {
            x += 20;
        } else {
            x += 50;
        }
        overlaySetPosition(gOverlayMessageText, x, y);
        overlaySetColor(gOverlayMessageText, textBaseR * textColorScale, textBaseG * textColorScale,
                        textBaseB * textColorScale, textBaseA * textAlphaScale);
    } else {
        if (gOverlayMessageIcon >= 0) {
            overlaySetPosition(gOverlayMessageIcon, OFF_SCREEN, 0);
        }
        gOverlayMessageIcon = ENTRY_NONE;
        overlaySetPosition(gOverlayMessageText, OFF_SCREEN, 0);
        overlaySetPosition(static1, OFF_SCREEN, 0);
        overlaySetPosition(static2, OFF_SCREEN, 0);
    }
}

#define OVERLAY_BLEND (BLEND_WITH_MEMORY | BLEND_WITH_MEMORY_SECOND | FORCE_BL | CVG_DST_SAVE | IM_RD)

/* Draws the entries that belong to this pass. The black cover and the page prompt come in both passes. */
void overlayDraw(Gfx **gfx, int pass)
{
    int i;
    int xPos;
    int yPos;
    float scaleX;
    float scaleY;
    Sprite *sprite;
    short x;
    float fade;
    char buf[256];

    spriteModeBegin(gfx);
    textSetDefaultFont(FONT_TEXT);
    scaleX = gScreenModes[gScreenMode].width / 320.0;
    scaleY = gScreenModes[gScreenMode].height / 240.0;
    spriteSetClip(0, gScreenModes[gScreenMode].width - 1, 0, gScreenModes[gScreenMode].height - 1);

    if (gScreenModes[gScreenMode].dither != 0 && gOrbitCameraOn == 0) {
        SET_OTHER_MODE(*gfx, COLOR_DITHER, DITHER_NOISE);
    } else {
        SET_OTHER_MODE(*gfx, COLOR_DITHER, DITHER_NONE);
    }

    /* Draw sprites assigned to this pass (background before the 3D scene, foreground after). */
    for (i = 0; i < OVERLAY_COUNT; i++) {
        if (gOverlayPositions[i].x != OFF_SCREEN &&
            (pass != OVERLAY_PASS_FOREGROUND || gLevelTexts == 0 || gLevelTexts[i] == 0) &&
            gLevelSprites[i] != 0) {
            sprite = gLevelSprites[i];
            if ((pass != OVERLAY_PASS_FOREGROUND && (sprite->flags & SPRITE_BACKGROUND)) ||
                (pass == OVERLAY_PASS_FOREGROUND && (sprite->flags & SPRITE_FOREGROUND))) {
                if (gOverlayColors[i].red != 255 || gOverlayColors[i].green != 255 ||
                    gOverlayColors[i].blue != 255 || gOverlayColors[i].alpha != 255) {
                    sprite->flags &= ~SPRITE_COPY;
                }
                if (gOverlayColors[i].alpha != 255) {
                    sprite->flags |= SPRITE_BLEND;
                }
                if (gOverlayFlags[i] & ENTRY_FLIP_X) {
                    sprite->flags |= SPRITE_FLIP_X;
                } else {
                    sprite->flags &= ~SPRITE_FLIP_X;
                }
                if (gOverlayFlags[i] & ENTRY_FLIP_Y) {
                    sprite->flags |= SPRITE_FLIP_Y;
                } else {
                    sprite->flags &= ~SPRITE_FLIP_Y;
                }
                sprite->flags |= SPRITE_ALPHA_TEST;
                spriteSetColor(sprite, gOverlayColors[i].red, gOverlayColors[i].green,
                               gOverlayColors[i].blue, gOverlayColors[i].alpha);
                xPos = gOverlayPositions[i].x * scaleX;
                yPos = gOverlayPositions[i].y * scaleY;
                spriteSetPosition(sprite, xPos, yPos);
                spriteDraw(sprite, gfx);
                if (gOverlayFlags[i] & ENTRY_ADDS_AREA) {
                    renderAddScreenArea(sprite->x, sprite->y, sprite->x + sprite->width,
                                        sprite->y + sprite->height);
                }
            }
        }
    }

    /* Draw top and bottom black letterbox bars during cutscenes. */
    if (gOverlayShowBars != 0 && pass == OVERLAY_PASS_FOREGROUND) {
        SET_RENDER_MODE(*gfx, OVERLAY_BLEND);
        gOverlayBarSprite.flags |= SPRITE_RESET;
        spriteSetPosition(&gOverlayBarSprite, 0, 0);
        spriteSetScale(&gOverlayBarSprite, scaleX * 20.0, scaleY * 16.0);
        spriteDraw(&gOverlayBarSprite, gfx);
        spriteSetPosition(&gOverlayBarSprite, 0, 155);
        spriteSetScale(&gOverlayBarSprite, scaleX * 20.0, scaleY * 85.0);
        spriteDraw(&gOverlayBarSprite, gfx);
    }

    /* Draw active overlay text entries and cutscene subtitles. */
    for (i = 0; i < OVERLAY_COUNT; i++) {
        if (gOverlayPositions[i].x == OFF_SCREEN) {
            continue;
        }
        if (pass != OVERLAY_PASS_FOREGROUND) {
            continue;
        }
        if (gLevelTexts == 0 || gLevelTexts[i] == 0) {
            continue;
        }
        textSetColor(gOverlayColors[i].red, gOverlayColors[i].green, gOverlayColors[i].blue,
                     gOverlayColors[i].alpha);
        textSetPosition(gOverlayPositions[i].x, gOverlayPositions[i].y);
        textDraw(gfx, gLevelTexts[i]);
    }

    if (pass == OVERLAY_PASS_FOREGROUND && gSequenceSubtitle != 0) {
        textSetColor(180, 180, 255, 255);
        textSetPosition(160, 40);
        textDraw(gfx, gSequenceSubtitle);
    }

    /* Draw the full-screen fade cover or forced black passes and scale music volume to match.
     * levelLeave and levelFadeIn in actor_list.c advance the level fade timed by fadeStart. */
    gMusicFadeVolume = 1.0f;
    if (gOverlayBlackPasses > 0 ||
        (pass == OVERLAY_PASS_FOREGROUND && gOverlayCoverColor[0].x != OFF_SCREEN && gOverlayCoverColor[1].y > 0)) {
        if (gOverlayBlackPasses > 0) {
            gOverlayCoverColor[0].x = gOverlayCoverColor[0].y = gOverlayCoverColor[1].x = 0;
            gOverlayCoverColor[1].y = 255;
        }
        if (gFadeMusic != 0 && gFadeRed == gOverlayCoverColor[0].x &&
            gFadeGreen == gOverlayCoverColor[0].y && gFadeBlue == gOverlayCoverColor[1].x) {
            gMusicFadeVolume = (255 - gOverlayCoverColor[1].y) / 255.0;
        }
        if (gOverlayCoverColor[0].x == 0 && gOverlayCoverColor[0].y == 0 && gOverlayCoverColor[1].x == 0 &&
            gOverlayCoverColor[1].y > 230 && gPauseOptionsActive == 0 && gBonusScreenTime <= 0.0f &&
            gGameState != GAME_LEFT) {
            gScreenBlackFrames = 2;
        }
        spriteSetColor(&gOverlayCoverSprite, gOverlayCoverColor[0].x, gOverlayCoverColor[0].y,
                       gOverlayCoverColor[1].x, gOverlayCoverColor[1].y);
        spriteSetScale(&gOverlayCoverSprite, scaleX * 20.0, scaleY * 240.0);
        SET_RENDER_MODE(*gfx, OVERLAY_BLEND);
        gOverlayCoverSprite.flags |= SPRITE_RESET;
        spriteDraw(&gOverlayCoverSprite, gfx);
        if (gOverlayBlackPasses > 0) {
            gOverlayBlackPasses--;
            if (gOverlayBlackPasses <= 0) {
                gOverlayCoverColor[0].x = OFF_SCREEN;
            }
        }
    }

    /* Draw a green play triangle in the bottom-right corner while waiting to advance a page. */
    if (gOverlayKind == OVERLAY_PAGES && gNoController == 0) {
        fade = gOverlayTime / 5.0;
        if (fade > 1.0) {
            fade = 1.0f;
        }
        if (fade < 0.0) {
            fade = 0.0f;
        }
        formatText(buf, ".");
        textSetColor(0, (int)((randomNumber() / 2147483648.0f) * 55.0f + 200.0f), 0,
                     (int)(255.0f * fade));
        for (i = 0; i < 8; i++) {
            textSetPosition(274, i + 210);
            textDraw(gfx, buf);
            x = i + 274;
            textSetPosition(x, i / 2 + 210);
            textDraw(gfx, buf);
            textSetPosition(x, (14 - i) / 2 + 210);
            textDraw(gfx, buf);
        }
    }

    spriteModeEnd(gfx);
    (*gfx)--;
    SET_OTHER_MODE(*gfx, TEXTURE_PERSPECTIVE, 1);
}

/* Draws one level sprite directly at 320x240 screen coordinates with the given tint. */
void overlayDrawSprite(Gfx **gfx, int index, int x, int y, int red, int green, int blue, int alpha)
{
    Sprite *sprite;
    float scaleX, scaleY;

    scaleX = gScreenModes[gScreenMode].width / 320.0;
    scaleY = gScreenModes[gScreenMode].height / 240.0;
    if (gLevelSprites[index] != 0) {
        sprite = gLevelSprites[index];
        if (red != 255 || green != 255 || blue != 255 || alpha != 255) {
            sprite->flags &= ~SPRITE_COPY;
        }
        if (alpha != 255) {
            sprite->flags |= SPRITE_BLEND;
        }
        if (gOverlayFlags[index] & ENTRY_FLIP_X) {
            sprite->flags |= SPRITE_FLIP_X;
        } else {
            sprite->flags &= ~SPRITE_FLIP_X;
        }
        if (gOverlayFlags[index] & ENTRY_FLIP_Y) {
            sprite->flags |= SPRITE_FLIP_Y;
        } else {
            sprite->flags &= ~SPRITE_FLIP_Y;
        }
        sprite->flags |= SPRITE_ALPHA_TEST;
        spriteSetColor(sprite, red, green, blue, alpha);
        spriteSetPosition(sprite, x * scaleX, y * scaleY);
        spriteDraw(sprite, gfx);
    }
}

/* Keeps the screen black for this many passes of overlayDraw. Each frame has two. */
void overlayHoldBlack(int passes)
{
    gOverlayBlackPasses = passes;
}

/* Places an overlay entry on screen, or updates COVER_RED_GREEN, COVER_BLUE_ALPHA or BLACK_BARS. */
void overlaySetPosition(short index, short x, short y)
{
    if (index == COVER_RED_GREEN) {
        gOverlayCoverColor[0].x = x;
        gOverlayCoverColor[0].y = y;
    } else if (index == COVER_BLUE_ALPHA) {
        gOverlayCoverColor[1].x = x;
        gOverlayCoverColor[1].y = y;
    } else if (index == BLACK_BARS) {
        if (x == OFF_SCREEN) {
            gOverlayShowBars = 0;
        } else {
            gOverlayShowBars = 1;
        }
    } else {
        /* After reset the timer path can pass -1. Use the O32 address
         * calculation here. PAL then writes just before the array. */
        Point *point = (Point *)((unsigned int)gOverlayPositions + index * sizeof(Point));
        point->x = x;
        point->y = y;
    }
}

void overlaySetColor(short index, unsigned char red, unsigned char green, unsigned char blue,
                     unsigned char alpha)
{
    gOverlayColors[index].red = red;
    gOverlayColors[index].green = green;
    gOverlayColors[index].blue = blue;
    gOverlayColors[index].alpha = alpha;
}

void overlayAddFlags(short index, unsigned char flags)
{
    gOverlayFlags[index] |= flags;
}

void overlayClearFlags(short index, unsigned char flags)
{
    gOverlayFlags[index] &= ~flags;
}

/* Copies a text into the buffer of an entry. */
void overlaySetText(short index, const char *text)
{
    const char *from;
    char *to;

    if (gLevelTexts[index] != 0 && text != 0) {
        from = text;
        to = gLevelTexts[index];
        while (*from != 0) {
            *to++ = *from++;
        }
        *to = 0;
    }
}

/* Returns the text buffer of an overlay entry, or 0 for a negative index. */
char *overlayGetText(short index)
{
    if (index < 0) {
        return 0;
    }
    return gLevelTexts[index];
}
