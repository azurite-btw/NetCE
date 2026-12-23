#ifndef CONFIG_H
#define CONFIG_H

#define SCREEN_WIDTH   320
#define SCREEN_HEIGHT  240

/* Header: tab number, address bar and menu button, each BAR_H high. */
#define HEADER_HEIGHT  24
#define BAR_Y          4
#define BAR_H          16
#define BADGE_X        4
#define OMNI_X         24
#define OMNI_W         272
#define MENU_X         300

/* Bottom bar: five buttons above the F1 to F5 keys. */
#define NAVBAR_HEIGHT  20
#define NAVBAR_Y       (SCREEN_HEIGHT - NAVBAR_HEIGHT)
#define NAV_SLOT_W     (SCREEN_WIDTH / 5)

#define VIEWPORT_Y     HEADER_HEIGHT
#define VIEWPORT_H     (NAVBAR_Y - VIEWPORT_Y)
#define WORDMARK_Y     (VIEWPORT_Y + VIEWPORT_H / 2 - 24) /* Centers it together with the line of text below it. */

/* Page content, on a 4 px grid. Lists are LIST_TOP below the viewport top. */
#define CONTENT_X      8
#define CONTENT_W      (SCREEN_WIDTH - 2 * CONTENT_X)
#define ROW_H          24
#define ROW_PITCH      28
#define LIST_TOP       24

/* Menu and theme selector */
#define DROPDOWN_W     156
#define DROPDOWN_X     (SCREEN_WIDTH - 4 - DROPDOWN_W)
#define DROPDOWN_Y     (HEADER_HEIGHT + 4)
#define DROPDOWN_ROW   16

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
    COL_SCROLLBAR,      /* COL_ICON_MUTED, but the accent color while scrolling */
    COL_COUNT,          /* The colors below are computed in themes_apply(). */
    COL_FADE_FAR = COL_COUNT, /* Text fading into COL_BG_SECONDARY */
    COL_FADE_NEAR,
    COL_SWATCHES = 16   /* Page, text and accent color of each theme, for the selector */
};

/* An app runs from the archive, where code is slower. These functions and tables are copied to RAM. */
#ifdef NETCE_APP
#define HOT __attribute__((section(".data.hot")))
#define HOT_TABLE __attribute__((section(".data.table")))
#else
#define HOT
#define HOT_TABLE
#endif

/* Stores a large variable in the program itself, not in the 50 KB that lwIP-CE's heap shares with all
 * other variables. TLS runs out of memory without this. An app has no such place, so there the largest
 * variable uses user_memory_take() instead. */
#ifdef NETCE_APP
#include <stddef.h>
#define IN_PROGRAM
void *user_memory_take(size_t size); /* Until the app closes. NULL if there is not enough. */
#else
#define IN_PROGRAM __attribute__((section(".data")))
#endif

#endif
