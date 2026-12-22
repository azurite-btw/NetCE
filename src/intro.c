#include "intro.h"
#include "browser_ui.h"
#include "config.h"
#include "themes.h"
#include <graphx.h>
#include <keypadc.h>

#define PAUSE 20 /* In screen refreshes, like the fades. */

/* Own palette entries, so that the title fades apart from the page. */
#define COL_NET (COL_SWATCHES + THEME_COUNT * 3)
#define COL_CE (COL_NET + 1)

static void set_title(uint8_t theme, int weight) {
    gfx_palette[COL_NET] = themes_blend(theme, COL_TEXT_PRIMARY, weight);
    gfx_palette[COL_CE] = themes_blend(theme, COL_ACCENT, weight);
}

void intro_play(BrowserState *state) {
    const uint8_t theme = state->theme;

    /* Everything starts in the page color. */
    for (int i = 0; i < COL_COUNT; i++) gfx_palette[i] = themes_blend(theme, COL_BG_PRIMARY, 0);
    set_title(theme, 0);
    gfx_FillScreen(COL_BG_PRIMARY);
    browser_ui_draw_wordmark(COL_NET, COL_CE);
    gfx_SwapDraw();

    /* On Home the title stays, because the page has it in the same place. Otherwise it fades out. */
    const int fade_out = THEMES_FADE_STEPS + PAUSE;
    const int end = state->home_active ? fade_out : fade_out + THEMES_FADE_STEPS / 2;
    bool released = false; /* The key that started the program does not skip. */
    for (int time = 1; time <= end; time++) {
        if (!kb_AnyKey()) released = true;
        else if (released) break;
        themes_wait_for_refresh();
        if (time <= THEMES_FADE_STEPS) set_title(theme, time);
        else if (time > fade_out) set_title(theme, THEMES_FADE_STEPS - (time - fade_out) * 2);
    }

    browser_ui_draw(state);
    if (state->home_active) {
        browser_ui_draw_wordmark(COL_NET, COL_CE);
        set_title(theme, THEMES_FADE_STEPS);
    }
    gfx_SwapDraw();
}
