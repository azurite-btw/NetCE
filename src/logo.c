#include "logo.h"
#include "config.h"
#include <graphx.h>

/* Compact 5x7 pixel lettering. Each cell is rendered as a crisp 4x4 block. */
static const uint8_t wordmark[5][7] = {
    /* N */
    {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11},
    /* lowercase e */
    {0x00, 0x0E, 0x11, 0x1F, 0x10, 0x11, 0x0E},
    /* lowercase t */
    {0x04, 0x04, 0x1F, 0x04, 0x04, 0x05, 0x02},
    /* C */
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E},
    /* E */
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}
};

static void draw_glyph(int x, int y, const uint8_t rows[7], uint8_t color) {
    gfx_SetColor(color);
    for (int row = 0; row < 7; row++) {
        for (int col = 0; col < 5; col++) {
            if (rows[row] & (1u << (4 - col))) {
                /* A subtle one-pixel shadow gives the blocks definition. */
                gfx_SetColor(COL_BG_PRIMARY);
                gfx_FillRectangle(x + col * 4 + 1, y + row * 4 + 1, 4, 4);
                gfx_SetColor(color);
                gfx_FillRectangle(x + col * 4, y + row * 4, 4, 4);
            }
        }
    }
}

void logo_draw_icon16(int x, int y) {
    /* Simple browser-globe mark, legible at calculator icon scale. */
    gfx_SetColor(COL_ACCENT);
    gfx_Circle(x + 8, y + 8, 7);
    gfx_VertLine(x + 8, y + 2, 13);
    gfx_HorizLine(x + 2, y + 8, 13);
    gfx_Line(x + 4, y + 3, x + 6, y + 13);
    gfx_Line(x + 12, y + 3, x + 10, y + 13);
}

void logo_draw_wordmark(int cx, int cy) {
    const int scale = 4;
    const int advance = 23;
    const int total_w = advance * 4 + 20;
    const int total_h = 28;
    int x = cx - total_w / 2;
    int y = cy - total_h / 2;

    for (int i = 0; i < 5; i++) {
        uint8_t color = (i < 3) ? COL_TEXT_PRIMARY : COL_ACCENT;
        draw_glyph(x + i * advance, y, wordmark[i], color);
    }
    (void)scale;
}
