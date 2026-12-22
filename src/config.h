#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

/* Display Specifications (320 x 240) */
#define SCREEN_WIDTH   320
#define SCREEN_HEIGHT  240

/* Layout Constants (Compact ~75% mobile-scaled proportions) */
#define HEADER_HEIGHT  24
#define NAVBAR_HEIGHT  22
#define VIEWPORT_Y     HEADER_HEIGHT
#define VIEWPORT_H     (SCREEN_HEIGHT - HEADER_HEIGHT - NAVBAR_HEIGHT)

#define UI_PADDING_X   4
#define UI_PADDING_Y   3
#define ICON_BOX_SIZE  18

/* Consistent UI Corner Rounding Radius */
#define UI_CORNER_RADIUS 3

/* Custom Palette Indices (0-15 reserved for our UI themes) */
enum {
    COL_BG_PRIMARY = 0,
    COL_BG_SECONDARY,
    COL_BG_ELEVATED,
    COL_TEXT_PRIMARY,
    COL_TEXT_SECONDARY,
    COL_BORDER,
    COL_ACCENT,
    COL_ACCENT_TEXT,
    COL_ICON_DEFAULT,
    COL_ICON_MUTED,
    COL_BG_OVERVIEW
};

#endif /* CONFIG_H */