#include "intro.h"
#include "browser_ui.h"
#include "config.h"
#include "themes.h"
#include <graphx.h>
#include <keypadc.h>

/* The letters fade in one by one while a line grows below them. After a pause the line drops to
 * the bottom bar. On Home the letters stay, because the page has them in the same place. */
#define LETTER_DELAY 5 /* All times are in screen refreshes. */
#define GROW_TIME 32
#define DROP_START 52
#define LINE_W 112
#define LINE_Y (VIEWPORT_Y + VIEWPORT_H / 2 + 22)
#define LINE_END_Y (NAVBAR_Y - 2)

/* Own palette entries, so that these fade apart from the page. */
#define COL_LETTERS (COL_SWATCHES + THEME_COUNT * 3)
#define COL_LINE (COL_LETTERS + 5)

static void draw_line(int y, int w, uint8_t color) {
    gfx_SetColor(color);
    gfx_FillRectangle((SCREEN_WIDTH - w) / 2, y, w, 2);
}

static void set_letter(uint8_t theme, int i, int weight) {
    if (weight < 0) weight = 0;
    if (weight > THEMES_FADE_STEPS) weight = THEMES_FADE_STEPS;
    gfx_palette[COL_LETTERS + i] = themes_blend(theme, i < 3 ? COL_TEXT_PRIMARY : COL_ACCENT, weight);
}

void intro_play(BrowserState *state) {
    static const uint8_t colors[5] = { COL_LETTERS, COL_LETTERS + 1, COL_LETTERS + 2, COL_LETTERS + 3, COL_LETTERS + 4 };
    const uint8_t theme = state->theme;

    /* Everything starts in the page color. */
    for (int i = 0; i < COL_COUNT; i++) gfx_palette[i] = themes_blend(theme, COL_BG_PRIMARY, 0);
    for (int i = 0; i < 5; i++) set_letter(theme, i, 0);
    gfx_palette[COL_LINE] = themes_blend(theme, COL_ACCENT, THEMES_FADE_STEPS);
    gfx_FillScreen(COL_BG_PRIMARY);
    browser_ui_draw_wordmark(colors);
    gfx_SwapDraw();
    gfx_Wait();
    gfx_SetDrawScreen();

    bool released = false; /* The key that started the program does not skip. */
    int y = LINE_Y;
    int w = 0;
    for (int time = 1; y < LINE_END_Y; time++) {
        if (!kb_AnyKey()) released = true;
        else if (released) break;
        themes_wait_for_refresh();
        if (time <= GROW_TIME) {
            w = LINE_W * time / GROW_TIME;
            gfx_SetColor(COL_LINE);
            gfx_FillRectangle((SCREEN_WIDTH - LINE_W) / 2, y, w, 2);
            for (int i = 0; i < 5; i++) set_letter(theme, i, (time - i * LETTER_DELAY) * 2);
        } else if (time >= DROP_START) {
            draw_line(y, w, COL_BG_PRIMARY);
            y += (LINE_END_Y - y) / 4 + 1;
            int left = LINE_END_Y - y;
            w = SCREEN_WIDTH - (SCREEN_WIDTH - LINE_W) * left / (LINE_END_Y - LINE_Y);
            draw_line(y, w, COL_LINE);
            if (!state->home_active)
                for (int i = 0; i < 5; i++) set_letter(theme, i, THEMES_FADE_STEPS * left / (LINE_END_Y - LINE_Y));
        }
    }

    gfx_SetDrawBuffer();
    browser_ui_draw(state);
    if (state->home_active) {
        browser_ui_draw_wordmark(colors);
        for (int i = 0; i < 5; i++) set_letter(theme, i, THEMES_FADE_STEPS);
    }
    gfx_SwapDraw();
}
