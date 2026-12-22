#include "themes.h"
#include "config.h"
#include <graphx.h>

static uint16_t dark_palette[16];

void themes_init(void) {
    /* Backgrounds */
    dark_palette[COL_BG_PRIMARY]      = gfx_RGBTo1555(30, 30, 46);   // Main background / Navigation bar
    dark_palette[COL_BG_SECONDARY]    = gfx_RGBTo1555(37, 37, 54);   // Search bar / Cards / Menu surfaces
    dark_palette[COL_BG_ELEVATED]     = gfx_RGBTo1555(69, 71, 90);   // Hovered / Focused elements
    dark_palette[COL_BG_OVERVIEW]     = gfx_RGBTo1555(37, 37, 54);   // Tab overview / Homepage background

    /* Typography */
    dark_palette[COL_TEXT_PRIMARY]    = gfx_RGBTo1555(205, 214, 244); // Main text / Titles
    dark_palette[COL_TEXT_SECONDARY]  = gfx_RGBTo1555(166, 173, 200); // Subtitles / Hints / Descriptions

    /* Borders */
    dark_palette[COL_BORDER]          = gfx_RGBTo1555(88, 91, 112);  // Card outlines / Separators

    /* Accent */
    dark_palette[COL_ACCENT]          = gfx_RGBTo1555(203, 166, 247); // Focus indicators / Accent elements
    dark_palette[COL_ACCENT_TEXT]     = gfx_RGBTo1555(30, 30, 46);   // Text on accent backgrounds

    /* Icons */
    dark_palette[COL_ICON_DEFAULT]    = gfx_RGBTo1555(205, 214, 244); // Standard icons
    dark_palette[COL_ICON_MUTED]      = gfx_RGBTo1555(166, 173, 200); // Secondary / Inactive icons

    gfx_SetPalette(dark_palette, sizeof(dark_palette), 0);
}
