#ifndef SOTE_OS_VI_MODES_H
#define SOTE_OS_VI_MODES_H

#include "video.h"

/* Hardware video interface (VI) registers. */
#define VI_REG(offset) (*(volatile unsigned int *)(0xA4400000 + (offset)))
#define VI_CONTROL_REG VI_REG(0x00)
#define VI_ORIGIN_REG VI_REG(0x04)
#define VI_WIDTH_REG VI_REG(0x08)
#define VI_INTERRUPT_REG VI_REG(0x0C)
#define VI_CURRENT_REG VI_REG(0x10)
#define VI_BURST_REG VI_REG(0x14)
#define VI_V_SYNC_REG VI_REG(0x18)
#define VI_H_SYNC_REG VI_REG(0x1C)
#define VI_LEAP_REG VI_REG(0x20)
#define VI_H_START_REG VI_REG(0x24)
#define VI_V_START_REG VI_REG(0x28)
#define VI_V_BURST_REG VI_REG(0x2C)
#define VI_X_SCALE_REG VI_REG(0x30)
#define VI_Y_SCALE_REG VI_REG(0x34)

/* guess: the first 14 types use NTSC timing. PAL repeats their layouts.
 * A field begins one row into the picture, or two rows for the second
 * field of a high resolution mode. The scales are in units of 1/1024. */
#define VI_INTERLACED(control) ((control) & 0x40)
#define VI_BYTES_PER_PIXEL(control) (((control) & 1) ? 4 : 2)
#define VI_TIMING(type, ntsc, pal) ((type) < VI_PAL_FIRST ? (ntsc) : (pal))

#define VI_MODE(type, control, width, xScale, origin0, yScale0, origin1, yScale1) {  \
    (type), (control), (width), VI_TIMING(type, 0x03E52239, 0x0404233A),            \
    VI_TIMING(type, 525, 625) - (VI_INTERLACED(control) ? 1 : 0),                   \
    VI_TIMING(type, 0x00000C15, 0x00150C69), VI_TIMING(type, 0x0C150C15, 0x0C6F0C6E), \
    VI_TIMING(type, 0x006C02EC, 0x00800300), (xScale), 0,                           \
    {                                                                               \
        { (origin0), (yScale0),                                                     \
          VI_INTERLACED(control) ? VI_TIMING(type, 0x002301FD, 0x005D0237)          \
                                 : VI_TIMING(type, 0x002501FF, 0x005F0239),         \
          VI_TIMING(type, 0x000E0204, 0x0009026B), 2 },                             \
        { (origin1), (yScale1), VI_TIMING(type, 0x002501FF, 0x005F0239),            \
          VI_TIMING(type, 0x000E0204, VI_INTERLACED(control) ? 0x000D0269 : 0x0009026B), 2 } \
    }                                                                               \
}

#define VI_LOW(type, control) \
    VI_MODE(type, control, 320, 0x200, \
            320 * VI_BYTES_PER_PIXEL(control), VI_INTERLACED(control) ? 0x01000400 : 0x400, \
            320 * VI_BYTES_PER_PIXEL(control), VI_INTERLACED(control) ? 0x03000400 : 0x400)

#define VI_HIGH(type, control, width, yScale) \
    VI_MODE(type, control, width, 0x400, \
            640 * VI_BYTES_PER_PIXEL(control), yScale, \
            1280 * VI_BYTES_PER_PIXEL(control), yScale)

#endif
