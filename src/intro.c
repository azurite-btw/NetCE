#include "intro.h"
#include "images.h"
#include "browser_ui.h"
#include "config.h"
#include "themes.h"
#include <graphx.h>
#include <keypadc.h>
#include <string.h>

/* All times are in screen refreshes. */
#define FADE_TIME (THEMES_FADE_STEPS * 2)
#define PAUSE 40

/* Own palette entries, so that these fade apart from the page. */
#define COL_NET (COL_SWATCHES + THEME_COUNT * 3)
#define COL_CE (COL_NET + 1)
#define COL_MESSAGE (COL_NET + 2)

static bool released; /* The key that started or closed the program does not skip. */

/* Returns false when a key skips the animation. */
static bool next_refresh(void) {
    if (!kb_AnyKey()) released = true;
    else if (released) return false;
    themes_wait_for_refresh();
    return true;
}

static bool pause(void) {
    for (int i = 0; i < PAUSE; i++)
        if (!next_refresh()) return false;
    return true;
}

static void set_title(uint8_t theme, int weight) {
    gfx_palette[COL_NET] = themes_blend(theme, COL_TEXT_PRIMARY, weight);
    gfx_palette[COL_CE] = themes_blend(theme, COL_ACCENT, weight);
}

static void hide_page(uint8_t theme) {
    for (int i = 0; i < COL_COUNT; i++) gfx_palette[i] = themes_blend(theme, COL_BG_PRIMARY, 0);
}

/* Copies rows of the complete page to the screen, or clears them if there is no source. */
static void put_rows(int y, const uint8_t *from, int count) {
    uint8_t *to = gfx_vbuffer[0] + y * SCREEN_WIDTH;
    if (count == 0) return;
    if (from) memcpy(to, from, (size_t)count * SCREEN_WIDTH);
    else memset(to, COL_BG_PRIMARY, (size_t)count * SCREEN_WIDTH);
}

/* Moves the colors of the pictures a quarter of the way to the page color, but only every fourth color each time.
 * themes_mix() would take several screen refreshes for all of them, so that closing took longer with more pictures. */
static void fade_pictures(uint16_t to, int time) {
    uint16_t *color = &gfx_palette[IMAGES_FIRST_COLOR], *const end = color + images_colors();
    const uint16_t halves = 15 << 10 | 15 << 5 | 15, quarters = 7 << 10 | 7 << 5 | 7; /* What stays of red, green and blue. */
    const uint16_t half = to >> 1 & halves, quarter = to >> 2 & quarters;
    for (color += time & 3; color < end; color += 4) {
        if (time > FADE_TIME - 4) *color = to;
        else if (time > FADE_TIME * 2 / 3) *color = (uint16_t)(*color - (*color >> 1 & halves) + half); /* Quarters would leave a tint. */
        else *color = (uint16_t)(*color - (*color >> 2 & quarters) + quarter);
    }
}

/* Fades the page in or out while the bars slide. The back buffer holds the complete page, and the
 * screen the same without the bars (opening) or with them (closing). */
static bool slide_page(uint8_t theme, bool opening) {
    const uint8_t *page = gfx_vbuffer[0];
    bool finished = true;
    gfx_SetDrawScreen();
    for (int time = 1; time <= FADE_TIME && finished; time++) {
        uint16_t colors[COL_COUNT];
        int hidden = opening ? FADE_TIME - time : time;
        for (int i = 0; i < COL_COUNT; i++)
            colors[i] = themes_blend(theme, (uint8_t)i, (FADE_TIME - hidden) / 2);
        /* The bars slow down on their way in and speed up on their way out. */
        int header_h = HEADER_HEIGHT - HEADER_HEIGHT * hidden * hidden / (FADE_TIME * FADE_TIME);
        int navbar_h = NAVBAR_HEIGHT - NAVBAR_HEIGHT * hidden * hidden / (FADE_TIME * FADE_TIME);

        finished = next_refresh();
        gfx_SetPalette(colors, sizeof(colors), 0);
        fade_pictures(colors[COL_BG_PRIMARY], time); /* There are none when opening. */
        put_rows(0, page + (HEADER_HEIGHT - header_h) * SCREEN_WIDTH, header_h);
        put_rows(header_h, NULL, HEADER_HEIGHT - header_h);
        put_rows(NAVBAR_Y, NULL, NAVBAR_HEIGHT - navbar_h);
        put_rows(SCREEN_HEIGHT - navbar_h, page + NAVBAR_Y * SCREEN_WIDTH, navbar_h);
    }
    gfx_SetDrawBuffer();
    return finished;
}

/* Home has the title in the same place, so there it stays while the rest fades. */
static void draw_page(BrowserState *state) {
    browser_redraw_page(state);
    browser_ui_draw(state);
    if (state->home_active) browser_ui_draw_wordmark(5, COL_NET, COL_CE);
}

/* Shows the first letters of the title for a while, with or without a cursor after them. */
static bool show_letters(int letters, bool cursor, int time) {
    const int x = SCREEN_WIDTH / 2 - 56 + letters * 23;
    const int y = WORDMARK_Y - 4;
    if (!next_refresh()) return false;
    gfx_SetColor(COL_BG_PRIMARY);
    gfx_FillRectangle(x - 23, y, 4, 36); /* The cursor before the last letter. */
    browser_ui_draw_wordmark(letters, COL_NET, COL_CE);
    gfx_SetColor(cursor ? COL_CE : COL_BG_PRIMARY);
    gfx_FillRectangle(x, y, 4, 36);
    while (--time > 0)
        if (!next_refresh()) return false;
    return true;
}

/* Types the title like an address. */
static bool type_title(void) {
    static const uint8_t steps[][3] = { /* Letters, cursor, time */
        { 0, 1, 16 }, { 0, 0, 10 }, { 0, 1, 12 },
        { 1, 1, 8 }, { 2, 1, 6 }, { 3, 1, 9 }, { 4, 1, 6 }, /* Uneven, like real typing. */
        { 5, 1, 16 }, { 5, 0, 10 }, { 5, 1, 12 }, { 5, 0, 6 }
    };
    bool finished = true;
    gfx_SetDrawScreen();
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]) && finished; i++)
        finished = show_letters(steps[i][0], steps[i][1], steps[i][2]);
    gfx_SetDrawBuffer();
    return finished;
}

/* The complete title blinks twice, and comes back more slowly the second time. */
static bool blink_title(uint8_t theme) {
    static const int8_t steps[][2] = { { -6, 4 }, { 6, 4 }, { 0, 6 }, { -6, 4 }, { 3, 8 } }; /* Change, times */
    int weight = THEMES_FADE_STEPS;
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
        for (int n = 0; n < steps[i][1]; n++) {
            if (!next_refresh()) return false;
            weight += steps[i][0];
            set_title(theme, weight);
        }
    }
    return true;
}

static bool play_opening(BrowserState *state) {
    const uint8_t theme = state->theme;
    if (!type_title() || !blink_title(theme)) return false;
    if (!state->home_active) {
        for (int weight = THEMES_FADE_STEPS - 1; weight >= 0; weight--) {
            if (!next_refresh()) return false;
            set_title(theme, weight);
        }
    }

    /* Still invisible, because every color is the page color. */
    draw_page(state);
    gfx_SwapDraw();
    gfx_Wait();
    gfx_BlitScreen();
    return slide_page(theme, true);
}

void intro_play(BrowserState *state) {
    hide_page(state->theme);
    set_title(state->theme, THEMES_FADE_STEPS);
    gfx_FillScreen(COL_BG_PRIMARY);
    gfx_SwapDraw();
    gfx_Wait();
    released = false;
    if (play_opening(state)) return;

    /* Skipped: themes_fade() brings in the page. */
    draw_page(state);
    gfx_SwapDraw();
}

void outro_play(BrowserState *state, const char *message) {
    const uint8_t theme = state->theme;
    while (themes_fade(theme)) {} /* Quitting may have interrupted a fade. */
    released = false;

    state->focus = FOCUS_VIEWPORT;
    state->status_timer = 0;
    state->loading_w = 0;
    set_title(theme, THEMES_FADE_STEPS);
    draw_page(state);
    gfx_SwapDraw();
    gfx_Wait();
    gfx_BlitScreen();
    if (!slide_page(theme, false)) return;

    if (!state->home_active) set_title(theme, 0);
    gfx_palette[COL_MESSAGE] = themes_blend(theme, COL_TEXT_SECONDARY, 0);
    gfx_FillScreen(COL_BG_PRIMARY);
    browser_ui_draw_wordmark(5, COL_NET, COL_CE);
    browser_ui_draw_message(message, COL_MESSAGE);
    gfx_SwapDraw();
    for (int weight = 1; weight <= THEMES_FADE_STEPS; weight++) {
        if (!next_refresh()) return;
        if (!state->home_active) set_title(theme, weight);
        gfx_palette[COL_MESSAGE] = themes_blend(theme, COL_TEXT_SECONDARY, weight);
    }
    if (!pause()) return;

    /* The same picture in the theme's colors, which themes_fade() can turn black. */
    themes_apply(theme);
    gfx_FillScreen(COL_BG_PRIMARY);
    browser_ui_draw_wordmark(5, COL_TEXT_PRIMARY, COL_ACCENT);
    browser_ui_draw_message(message, COL_TEXT_SECONDARY);
    gfx_SwapDraw();
    while (themes_fade(THEME_BLACK))
        if (!next_refresh()) return;
}
