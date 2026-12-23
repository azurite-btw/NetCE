#include "themes.h"
#include "config.h"
#include <graphx.h>
#include <sys/lcd.h>

/* Rounds to the display's 5-6-5 bits. gfx_RGBTo1555() rounds down and leaves out the lowest
 * green bit (bit 15), which visibly shifts pale and dark colors. */
#define SCALE(hex, shift, max) ((((hex) >> (shift) & 255) * (max) + 127) / 255)
#define RGB(hex) (uint16_t)(SCALE(hex, 16, 31) << 10 | SCALE(hex, 8, 63) >> 1 << 5 | \
                            (SCALE(hex, 8, 63) & 1) << 15 | SCALE(hex, 0, 31))
#define THEME(chrome, bg, surface, raised, text, dim, border, accent, muted) { \
    [COL_BG_CHROME] = RGB(chrome),    [COL_BG_PRIMARY] = RGB(bg), \
    [COL_BG_SECONDARY] = RGB(surface), [COL_BG_ELEVATED] = RGB(raised), \
    [COL_TEXT_PRIMARY] = RGB(text),   [COL_ICON_DEFAULT] = RGB(text), \
    [COL_TEXT_SECONDARY] = RGB(dim),  [COL_BORDER] = RGB(border), \
    [COL_ACCENT] = RGB(accent),       [COL_ICON_MUTED] = RGB(muted), \
    [COL_SCROLLBAR] = RGB(muted) }

/* The position of a theme is saved in the settings AppVar, so only add themes at the end. */
const char *const theme_names[THEME_COUNT] = {
    "Catppuccin Mocha", "Catppuccin Latte", "Everforest Dark", "Everforest Light",
    "Nord", "Gruvbox Dark", "Gruvbox Light", "Tokyo Night"
};

/* Official palettes, except where a color was changed to pass the contrast test. */
static const uint16_t palettes[THEME_COUNT + 1][COL_COUNT] = { /* The last one is THEME_BLACK. */
    /*    chrome    page      surface   raised    text      dim       border    accent    muted */
    THEME(0x11111b, 0x1e1e2e, 0x313244, 0x45475a, 0xcdd6f4, 0xa6adc8, 0x6c7086, 0xcba6f7, 0x7f849c),
    THEME(0xe6e9ef, 0xeff1f5, 0xdce0e8, 0xccd0da, 0x4c4f69, 0x5c5f77, 0x9ca0b0, 0x8434ea, 0x6c6f85),
    THEME(0x232a2e, 0x2d353b, 0x3d484d, 0x475258, 0xd3c6aa, 0xb0bab0, 0x7a8478, 0xa7c080, 0x8f9c93),
    THEME(0xefebd4, 0xfdf6e3, 0xe6e2cc, 0xd8d3ba, 0x48555c, 0x505f66, 0x939f91, 0x5c6a00, 0x687464),
    THEME(0x242933, 0x2e3440, 0x3b4252, 0x4c566a, 0xeceff4, 0xd8dee9, 0x7b88a1, 0x88c0d0, 0x81a1c1),
    THEME(0x1d2021, 0x282828, 0x3c3836, 0x504945, 0xebdbb2, 0xbdae93, 0x7c6f64, 0xfabd2f, 0x928374),
    THEME(0xf2e5bc, 0xfbf1c7, 0xebdbb2, 0xd5c4a1, 0x3c3836, 0x504945, 0xa89984, 0xaf3a03, 0x7c6f64),
    THEME(0x0f0f14, 0x1a1b26, 0x292e42, 0x3b4261, 0xc0caf5, 0xa9b1d6, 0x565f89, 0x7aa2f7, 0x737aa2)
};

uint16_t themes_mix(uint16_t a, uint16_t b, int weight) {
    uint16_t out = (weight * 2 >= THEMES_FADE_STEPS ? a : b) & 0x8000; /* The lowest green bit. */
    for (int shift = 0; shift <= 10; shift += 5)
        out |= (uint16_t)((((a >> shift & 31) * weight + (b >> shift & 31) * (THEMES_FADE_STEPS - weight)) / THEMES_FADE_STEPS) << shift);
    return out;
}

void themes_apply(uint8_t theme) {
    const uint16_t *colors = palettes[theme];
    gfx_SetPalette(palettes[theme], sizeof(palettes[theme]), 0);
    gfx_palette[COL_FADE_FAR]  = themes_mix(colors[COL_TEXT_PRIMARY], colors[COL_BG_SECONDARY], THEMES_FADE_STEPS / 3);
    gfx_palette[COL_FADE_NEAR] = themes_mix(colors[COL_TEXT_PRIMARY], colors[COL_BG_SECONDARY], THEMES_FADE_STEPS * 2 / 3);
    for (int i = 0; i < THEME_COUNT; i++) {
        gfx_palette[COL_SWATCHES + i * 3]     = palettes[i][COL_BG_PRIMARY];
        gfx_palette[COL_SWATCHES + i * 3 + 1] = palettes[i][COL_TEXT_PRIMARY];
        gfx_palette[COL_SWATCHES + i * 3 + 2] = palettes[i][COL_ACCENT];
    }
}

uint16_t themes_blend(uint8_t theme, uint8_t color, int weight) {
    return themes_mix(palettes[theme][color], palettes[theme][COL_BG_PRIMARY], weight);
}

void themes_light_scrollbar(uint8_t theme, int weight) {
    gfx_palette[COL_SCROLLBAR] = themes_mix(palettes[theme][COL_ACCENT], palettes[theme][COL_ICON_MUTED], weight);
}

void themes_wait_for_refresh(void) {
    const uint8_t vertical_compare = 1 << 3;
    lcd_IntAcknowledge = vertical_compare;
    /* Limited, so that a missed signal cannot freeze the program. */
    for (uint16_t i = 0; i < 20000 && !(lcd_IntStatus & vertical_compare); i++) {}
}

bool themes_fade(uint8_t theme) {
    static uint16_t from[COL_COUNT];
    static uint8_t target = THEME_BLACK;
    static uint8_t weight;
    if (theme != target) {
        for (int i = 0; i < COL_COUNT; i++) from[i] = gfx_palette[i];
        target = theme;
        weight = 0;
    }
    if (weight == THEMES_FADE_STEPS) return false;
    weight++;
    uint16_t next[COL_COUNT]; /* Prepared first, so that all colors change at once. */
    for (int i = 0; i < COL_COUNT; i++) next[i] = themes_mix(palettes[theme][i], from[i], weight);
    themes_wait_for_refresh();
    if (weight == THEMES_FADE_STEPS) themes_apply(theme);
    else gfx_SetPalette(next, sizeof(next), 0);
    return true;
}
