#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

/* Display Specifications (320 x 240) */
#define SCREEN_WIDTH   320
#define SCREEN_HEIGHT  240

/* Layout Constants (Compact ~75% mobile-scaled proportions) */
#define HEADER_HEIGHT  24
#define NAVBAR_HEIGHT  20
#define VIEWPORT_Y     HEADER_HEIGHT
#define VIEWPORT_H     (SCREEN_HEIGHT - HEADER_HEIGHT - NAVBAR_HEIGHT)

#define UI_PADDING_X   4
#define UI_PADDING_Y   4
#define ICON_BOX_SIZE  16

/* Page content, on a 4 px grid. Lists are LIST_TOP below the viewport top. */
#define CONTENT_X      8
#define CONTENT_W      (SCREEN_WIDTH - 2 * CONTENT_X)
#define ROW_H          24
#define ROW_PITCH      28
#define LIST_TOP       24

/* Menu and theme selector */
#define DROPDOWN_W     156

/* Consistent UI Corner Rounding Radius */
#define UI_CORNER_RADIUS 3

/* Palette indices */
enum {
    COL_BG_PRIMARY = 0, /* Page background */
    COL_BG_SECONDARY,   /* Cards, rows, fields */
    COL_BG_ELEVATED,    /* Selected item, messages */
    COL_TEXT_PRIMARY,
    COL_TEXT_SECONDARY,
    COL_BORDER,         /* Outlines of tab cards and floating layers; disabled buttons */
    COL_ACCENT,         /* Only for selected, focused or active things */
    COL_ICON_DEFAULT,
    COL_ICON_MUTED,
    COL_BG_CHROME,      /* Header and bottom bar */
    COL_COUNT,          /* The colors below are computed in themes_apply(). */
    COL_FADE_FAR = COL_COUNT, /* Text fading into COL_BG_SECONDARY */
    COL_FADE_NEAR,
    COL_SWATCHES = 16   /* Page, text and accent color of each theme, for the selector */
};

#endif /* CONFIG_H */