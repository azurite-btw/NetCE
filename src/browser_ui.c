#include "browser_ui.h"
#include "config.h"
#include "font.h"
#include "images.h"
#include "page.h"
#include "themes.h"
#include "url.h"
#include "web.h"
#include <graphx.h>
#include <stdlib.h>
#include <string.h>

static void fill(int x, int y, int w, int h, uint8_t color) {
    gfx_SetColor(color);
    gfx_FillRectangle(x, y, w, h);
}

/* A rectangle in the current color without its four corner pixels. */
static void fill_soft(int x, int y, int w, int h) {
    gfx_HorizLine(x + 1, y, w - 2);
    gfx_FillRectangle(x, y + 1, w, h - 2);
    gfx_HorizLine(x + 1, y + h - 1, w - 2);
}

/* Every card, row, button and floating layer. */
static void draw_card(int x, int y, int w, int h, uint8_t color, uint8_t border) {
    gfx_SetColor(border);
    gfx_HorizLine(x + 2, y, w - 4);
    fill_soft(x, y + 1, w, h - 2);
    gfx_HorizLine(x + 2, y + h - 1, w - 4);
    if (color == border) return;
    gfx_SetColor(color);
    fill_soft(x + 1, y + 1, w - 2, h - 2);
}

/* The one selection style: a raised fill plus an accent bar. */
static void draw_surface(int x, int y, int w, int h, bool selected) {
    uint8_t color = selected ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    draw_card(x, y, w, h, color, color);
    if (selected) fill(x + 2, y + 4, 2, h - 8, COL_ACCENT);
}

/* One animation step: a part of the way plus min_step, so it slows down but always arrives. */
static int ease(int value, int target, int divisor, int min_step) {
    int distance = target - value;
    if (distance > 0) {
        value += distance / divisor + min_step;
        return value > target ? target : value;
    }
    value += distance / divisor - min_step;
    return value < target ? target : value;
}

static int print(const char *text, int x, int y, uint8_t color) {
    return font_print(text, MAX_URL_LEN, x, y, color);
}

/* Without the blank column after the last character. */
static int text_width(const char *text) {
    return font_width(text, MAX_URL_LEN) - 1;
}

static void print_centered(const char *text, int x, int w, int y, uint8_t color) {
    print(text, x + (w - text_width(text)) / 2, y, color);
}

/* Ends the text with "..." if it is wider than max_w pixels. */
static void print_fit(const char *text, int x, int y, int max_w, uint8_t color) {
    int n = font_fit(text, max_w);
    if (text[n] == '\0') {
        print(text, x, y, color);
    } else {
        n = font_fit(text, max_w - font_width("...", 3));
        print("...", font_print(text, n, x, y, color), y, color);
    }
}

static void print_heading(const char *text, int y) {
    font_print_bold(text, MAX_TITLE_LEN, CONTENT_X, y, COL_TEXT_PRIMARY);
}

/* Some icons are narrower than 8 px; center them so they line up in lists. */
static void print_page_icon(const char *url, int x, int y, uint8_t color) {
    static const char *const glyphs[] = {
        [PAGE_UNKNOWN] = GLYPH_GLOBE, [PAGE_NEW_TAB] = GLYPH_PAGE, [PAGE_BOOKMARKS] = GLYPH_STAR_FILLED,
        [PAGE_HISTORY] = GLYPH_CLOCK, [PAGE_TIPLANET] = GLYPH_GLOBE, [PAGE_CEMETECH] = GLYPH_GLOBE,
        [PAGE_HELP] = GLYPH_HELP
    };
    const char *glyph = glyphs[browser_page_type(url)];
    print(glyph, x + (8 - font_width(glyph, 1)) / 2, y, color);
}

static void draw_scrollbar(int margin, int visible, int total, int position) {
    if (total <= visible) return;
    const int track_h = VIEWPORT_H - 2 * margin;
    int thumb_h = visible * track_h / total;
    if (thumb_h < 14) thumb_h = 14;
    fill(SCREEN_WIDTH - 5, VIEWPORT_Y + margin + position * (track_h - thumb_h) / (total - visible), 3, thumb_h,
         COL_SCROLLBAR);
}

/* --- Header --- */

/* A 3x6 arrow with its tip at tip_x, pointing left (dir 1) or right (dir -1). */
static void draw_scroll_arrow(int tip_x, int y, int dir) {
    gfx_SetColor(COL_ACCENT);
    for (int i = 0; i < 3; i++) gfx_VertLine(tip_x + i * dir, y + 7 - i, 2 + i * 2);
}

/* Scrolls only when the cursor gets within 3 characters of hidden text, so it moves freely
 * in between and the fade never dims the character being edited. */
static void update_edit_scroll(BrowserState *state, int max_w) {
    const char *text = state->edit_url;
    int first = state->edit_scroll;
    int cursor = state->cursor_pos;
    if (first > cursor - 3) first = cursor > 3 ? cursor - 3 : 0;
    while (font_width(text + first, cursor + 3 - first) > max_w) first++;
    /* After deleting, use the free space at the end. */
    while (first > 0 && font_width(text + first - 1, MAX_URL_LEN) <= max_w) first--;
    state->edit_scroll = (uint8_t)first;
}

/* The address bar, or a field of a web page. hint shows while it is empty. */
static void draw_edit_bar(BrowserState *state, int x, int y, int w, const char *hint) {
    const int text_x = x + 8;
    const int badge_x = x + w - 16;
    const int max_w = badge_x - 8 - text_x; /* Leaves room for the scroll arrow. */
    draw_card(x, y, w, BAR_H, COL_BG_SECONDARY, COL_ACCENT);

    /* Input mode badge, 2 px inside the address bar on three sides. */
    gfx_SetColor(COL_BG_ELEVATED);
    fill_soft(badge_x, y + 2, 14, BAR_H - 4);
    print(state->alpha_lock ? GLYPH_LETTERS : GLYPH_DIGITS, badge_x + 4, y + 4, COL_TEXT_PRIMARY);

    update_edit_scroll(state, max_w);
    const int first = state->edit_scroll;
    const char *text = state->edit_url + first;
    const int n = font_fit(text, max_w);

    if (state->edit_url[0] == '\0')
        print_fit(hint, text_x, y + 4, max_w, COL_TEXT_SECONDARY);

    /* Arrows point to hidden text, and the bar below shows which part is visible. */
    if (first > 0) draw_scroll_arrow(x + 3, y, 1);
    if (text[n]) draw_scroll_arrow(badge_x - 3, y, -1);
    if (first > 0 || text[n]) {
        int hidden_w = font_width(state->edit_url, first);
        int total_w = hidden_w + font_width(text, MAX_URL_LEN);
        gfx_SetColor(COL_ICON_MUTED);
        gfx_HorizLine(text_x + hidden_w * max_w / total_w, y + BAR_H - 3, font_width(text, n) * max_w / total_w);
    }

    /* The two characters next to hidden text fade out. */
    x = text_x;
    for (int i = 0; i < n; i++) {
        int edge = 2;
        if (first > 0 && i < edge) edge = i;
        if (text[n] && n - 1 - i < edge) edge = n - 1 - i;
        x = font_print(text + i, 1, x, y + 4,
                       edge == 0 ? COL_FADE_FAR : edge == 1 ? COL_FADE_NEAR : COL_TEXT_PRIMARY);
    }
    if (state->blink_time & CURSOR_BLINK) return;
    gfx_SetColor(COL_ACCENT);
    gfx_VertLine(text_x + font_width(text, state->cursor_pos - first) - 1, y + 3, BAR_H - 6);
}

static void draw_address(const BrowserState *state, int x, int w) {
    const char *url = state->tab->url;
    int end_x = x + w - 6;
    draw_card(x, BAR_Y, w, BAR_H, COL_BG_SECONDARY, COL_BG_SECONDARY);

    if (!state->home_active) {
        bool saved = browser_is_bookmarked(state, url);
        end_x -= 12;
        print(saved ? GLYPH_STAR_FILLED : GLYPH_STAR, end_x + 3, BAR_Y + 4, saved ? COL_ACCENT : COL_ICON_MUTED);
    }

    if (state->scroll_timer && state->max_scroll_y > 0) {
        char percent[6];
        strcpy(browser_append_number(percent, browser_scroll_percent(state)), "%");
        end_x -= text_width("100%") + 6;
        print(percent, end_x + 3 + text_width("100%") - text_width(percent), BAR_Y + 4, COL_TEXT_PRIMARY);
    }

    const char *name = url_host(url);
    if (state->home_active) name = "Home";
    else if (state->page_type == PAGE_HELP) name = "Help";
    else if (state->page_type >= PAGE_NEW_TAB && state->page_type <= PAGE_HISTORY) name = state->tab->title;
    x = print("NetCE://", x + 8, BAR_Y + 4, COL_TEXT_SECONDARY);
    print_fit(name, x, BAR_Y + 4, end_x - x, COL_TEXT_SECONDARY);
}

static bool message_moving;

static int message_full_w(const BrowserState *state) {
    int w = state->status_msg ? text_width(state->status_msg) + 16 : 0;
    return w > OMNI_W ? OMNI_W : w;
}

/* Leaves out the characters that do not fit. */
static void draw_message(const BrowserState *state, int x, int w) {
    draw_card(x, BAR_Y, w, BAR_H, COL_BG_ELEVATED, COL_BORDER);
    if (w == OMNI_W) { /* It may be longer. */
        print_fit(state->status_msg, x + 8, BAR_Y + 4, w - 16, COL_TEXT_PRIMARY);
        return;
    }
    int text_x = x + (w - text_width(state->status_msg)) / 2;
    for (const char *c = state->status_msg; *c; c++) {
        int char_w = font_width(c, 1);
        if (text_x >= x + 4 && text_x + char_w <= x + w - 4) font_print(c, 1, text_x, BAR_Y + 4, COL_TEXT_PRIMARY);
        text_x += char_w;
    }
}

static void draw_find_bar(BrowserState *state) {
    const int count_w = state->find_done ? 48 : 0;
    draw_edit_bar(state, OMNI_X, BAR_Y, OMNI_W - count_w, "Find on this page");
    if (!count_w) return;
    char count[16];
    char *end = browser_append_number(count, state->match.number);
    *end++ = '/';
    browser_append_number(end, state->match.count);
    print_centered(count, OMNI_X + OMNI_W - count_w, count_w, BAR_Y + 4, COL_TEXT_PRIMARY);
}

/* The address bar shrinks into the message, and grows back when it ends. */
static void draw_address_or_message(BrowserState *state) {
    static int bar_w = OMNI_W;
    static bool is_message;
    const int min_address_w = 100;
    bool show_message = state->status_timer > 0;
    int target_w = show_message ? message_full_w(state) : OMNI_W;
    const bool typing = state->focus == FOCUS_OMNIBAR || state->focus == FOCUS_FIND;
    if (typing || (state->page_changed && !show_message)) bar_w = target_w;
    else bar_w = ease(bar_w, target_w, 3, 4);
    message_moving = bar_w != target_w;
    /* Never show the address in less space than it needs. */
    if (show_message ? !message_moving || bar_w <= min_address_w : bar_w >= min_address_w) is_message = show_message;

    int x = OMNI_X + (OMNI_W - bar_w) / 2;
    if (is_message) draw_message(state, x, bar_w);
    else if (state->focus == FOCUS_OMNIBAR) draw_edit_bar(state, OMNI_X, BAR_Y, OMNI_W, "Search or type URL");
    else if (state->focus == FOCUS_FIND) draw_find_bar(state);
    else draw_address(state, x, bar_w);
}

/* The tab overview has no address bar, so there the message opens from its center. */
static void draw_tabs_message(const BrowserState *state) {
    static int w;
    int full_w = state->status_timer ? message_full_w(state) : 0;
    w = state->page_changed && !full_w ? 0 : ease(w, full_w, 2, 8);
    message_moving = w != full_w;
    if (w >= 24) draw_message(state, (SCREEN_WIDTH - w) / 2, w);
}

/* Sweeps along the bottom of the header, slowing down as it goes. */
static void draw_loading_line(BrowserState *state) {
    if (state->loading_w == 0) return;
    if (state->loading_w >= SCREEN_WIDTH || state->focus == FOCUS_TABS) {
        state->loading_w = 0;
        return;
    }
    if (state->loading_w < state->loading_target) {
        state->loading_w += (state->loading_target - state->loading_w) / 4 + 24;
        if (state->loading_target < SCREEN_WIDTH && state->loading_w > state->loading_target)
            state->loading_w = state->loading_target;
    }
    fill(0, HEADER_HEIGHT - 2, state->loading_w, 2, COL_ACCENT);
}

static void draw_header(BrowserState *state) {
    char number[12];
    fill(0, 0, SCREEN_WIDTH, HEADER_HEIGHT, COL_BG_CHROME);
    draw_loading_line(state);

    if (state->focus == FOCUS_TABS) {
        strcpy(browser_append_number(number, state->tab_count), " open");
        print(GLYPH_TABS " Tabs", CONTENT_X, BAR_Y + 4, COL_TEXT_PRIMARY);
        print(number, SCREEN_WIDTH - CONTENT_X - text_width(number), BAR_Y + 4, COL_TEXT_SECONDARY);
        draw_tabs_message(state);
        return;
    }

    browser_append_number(number, state->active_tab + 1);
    draw_surface(BADGE_X, BAR_Y, BAR_H, BAR_H, false);
    print_centered(state->home_active ? GLYPH_HOME : number, BADGE_X, BAR_H, BAR_Y + 4, COL_TEXT_PRIMARY);

    bool menu_open = state->focus == FOCUS_MENU || state->focus == FOCUS_THEMES;
    uint8_t color = menu_open ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    draw_card(MENU_X, BAR_Y, BAR_H, BAR_H, color, color);
    for (int i = 0; i < 3; i++)
        fill(MENU_X + 7, BAR_Y + 3 + i * 4, 2, 2, menu_open ? COL_ACCENT : COL_ICON_DEFAULT);

    /* A message replaces the address for a moment, so it covers nothing else. */
    draw_address_or_message(state);
}

static void draw_navbar(const BrowserState *state) {
    const bool in_tabs = state->focus == FOCUS_TABS, in_image = state->focus == FOCUS_IMAGE;
    char tabs_label[14] = GLYPH_TABS " Tabs (";
    strcpy(browser_append_number(tabs_label + strlen(tabs_label), state->tab_count), ")");

    const char *const labels[5] = {
        in_tabs ? GLYPH_CLOSE " Close" : GLYPH_BACK " Back",
        in_tabs ? GLYPH_TRASH " Clear" : GLYPH_RELOAD " Reload",
        GLYPH_HOME " Home",
        tabs_label,
        in_tabs ? GLYPH_PLUS " New" : "Forward " GLYPH_FORWARD
    };
    /* Buttons that would do nothing are greyed out. */
    const bool enabled[5] = {
        in_image || (in_tabs ? state->tab_count > 0 : browser_can_go_back(state)),
        !in_image && (in_tabs ? state->tab_count > 0 : !state->home_active),
        !in_image && (in_tabs || !state->home_active),
        !in_image,
        !in_image && (in_tabs ? state->tab_count < MAX_TABS : browser_can_go_forward(state))
    };

    fill(0, NAVBAR_Y, SCREEN_WIDTH, NAVBAR_HEIGHT, COL_BG_CHROME);
    for (int i = 0; i < 5; i++) {
        uint8_t color = !enabled[i] ? COL_BORDER : (in_tabs && i == 3) ? COL_ACCENT : COL_ICON_DEFAULT;
        print_centered(labels[i], i * NAV_SLOT_W, NAV_SLOT_W, NAVBAR_Y + 6, color);
    }
}

/* --- Pages --- */

/* Distance of the first link from the top of the page. */
static int link_y(const BrowserState *state, int index) {
    return VIEWPORT_Y + browser_links_top(state->page_type) + index * ROW_PITCH - state->tab->scroll_y;
}

#define LINK_BAR_H (ROW_H - 8)
static int link_bar_h = LINK_BAR_H; /* Grows from the middle when another link is selected. */

static void draw_link_bar(int y) {
    fill(CONTENT_X + 2, y + (ROW_H - link_bar_h) / 2, 2, link_bar_h, COL_ACCENT);
}

static void draw_link(const BrowserState *state, int index) {
    const BrowserTab *tab = state->tab;
    int y = link_y(state, index);
    if (y <= VIEWPORT_Y - ROW_H || y >= NAVBAR_Y) return;

    bool selected = index == tab->selected_link;
    uint8_t color = selected ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    const char *url = browser_link_url(state, index);
    const char *label;
    char title[MAX_TITLE_LEN];
    int count;
    if (state->page_type == PAGE_BOOKMARKS) {
        label = state->bookmarks[index].title;
    } else if (state->page_type == PAGE_HISTORY) {
        browser_title_from_url(title, url);
        label = title;
    } else {
        label = browser_fixed_links(state->page_type, &count)[index].label;
    }

    draw_card(CONTENT_X, y, CONTENT_W, ROW_H, color, color);
    if (selected) draw_link_bar(y);
    print_page_icon(url, CONTENT_X + 10, y + 8, selected ? COL_ACCENT : COL_TEXT_SECONDARY);
    print_fit(label, CONTENT_X + 24, y + 4, CONTENT_W - 44, COL_TEXT_PRIMARY);
    /* Secondary text is too faint on the raised fill. */
    print_fit(url, CONTENT_X + 24, y + 13, CONTENT_W - 44, selected ? COL_TEXT_PRIMARY : COL_TEXT_SECONDARY);
    if (state->page_type == PAGE_HISTORY && index == tab->history_count - 1 - tab->history_index)
        print(GLYPH_DOT, CONTENT_X + CONTENT_W - 12, y + 8, COL_ACCENT);
}

void browser_ui_draw_wordmark(int letters, uint8_t net_color, uint8_t ce_color) {
    /* "NetCE" in 5x7 blocks of 4x4 pixels. */
    static const uint8_t wordmark[5][7] = {
        { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 },
        { 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x11, 0x0E },
        { 0x04, 0x04, 0x1F, 0x04, 0x04, 0x05, 0x02 },
        { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E },
        { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F }
    };
    for (int i = 0; i < letters; i++)
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (wordmark[i][row] & (16 >> col))
                    fill(SCREEN_WIDTH / 2 - 56 + i * 23 + col * 4, WORDMARK_Y + row * 4, 4, 4,
                         i < 3 ? net_color : ce_color);
}

static void draw_home(const BrowserState *state) {
    browser_ui_draw_wordmark(5, COL_TEXT_PRIMARY, COL_ACCENT);
    browser_ui_draw_message(state->bookmark_count ? "UP: address    MODE: menu    1-9: bookmarks" : "UP: address    MODE: menu",
                            COL_TEXT_SECONDARY);
}

static void draw_portal(int y, const char *heading, const char *line1, const char *line2, const char *subheading) {
    print_heading(heading, y);
    print(line1, CONTENT_X, y + 16, COL_TEXT_SECONDARY);
    print(line2, CONTENT_X, y + 26, COL_TEXT_SECONDARY);
    print(subheading, CONTENT_X, y + 44, COL_TEXT_PRIMARY);
}

static void draw_help(int y) {
    static const char *const keys[][2] = {
        { "LINK", "Address bar" },
        { "MODE", "Menu" },
        { "F1 to F5", "Bottom bar buttons" },
        { "UP/DOWN", "Select links or scroll" },
        { "+ and -", "One screen down or up" },
        { "( and )", "Top or bottom of the page" },
        { "* and /", "Next or previous heading" },
        { "COS (F)", "Find text on the page" },
        { "ENTER", "Open, press, type or send" },
        { "2ND", "Select an image, ENTER opens it" },
        { "PRGM", "The page as a picture, 2ND/ALPHA: zoom" },
        { "ALPHA", "Fast scrolling, or a digit/symbol" },
        { "VARS", "Show the address of a link" },
        { "CLEAR", "Erase text, close or quit" },
        { "DEL", "Delete text, bookmark or tab" },
        { "In Tabs", "F1 close, F2 twice close all, F5 new" }
    };
    print_heading("NetCE Browser Controls", y);
    y += 16;
    for (int i = 0; i < 16; i++, y += 11) {
        print(keys[i][0], CONTENT_X, y, COL_TEXT_PRIMARY);
        print(keys[i][1], CONTENT_X + 64, y, COL_TEXT_SECONDARY);
    }
}

#define MIN_FIELD_W 140
static int field_x, field_y; /* Of the selected field, when the page was drawn. */

/* A 6x3 arrow that points down (dir 1) or up (dir -1). y is its tip. */
static void draw_list_arrow(int x, int y, int dir, uint8_t color) {
    gfx_SetColor(color);
    for (int i = 0; i < 3; i++) gfx_HorizLine(x + 2 - i, y - i * dir, 2 + i * 2);
}

/* A text field or select. It covers what was there, so it can be redrawn without the page. */
static void draw_field(BrowserState *state, int link, int x, int y) {
    int w = CONTENT_X + CONTENT_W - x;
    const bool selected = link == state->tab->selected_link;
    const bool choosing = selected && state->focus == FOCUS_OPTIONS;
    const bool is_list = page_field_type(link) == FIELD_SELECT;
    IN_PROGRAM static char text[MAX_URL_LEN]; /* On the stack, it would make the code much larger. */
    if (selected) {
        field_x = x;
        field_y = y;
    }
    /* As wide as on the page, but there must be room to type. */
    if (page_field_get(link, PART_WIDTH, text) > 0) {
        int wide = (int)strtoul(text, NULL, 10);
        y -= 6;
        if (selected && state->focus == FOCUS_FIELD) {
            if (wide < MIN_FIELD_W) wide = MIN_FIELD_W;
            if (wide > w) x -= wide - w;
            w = wide;
        } else if (wide < w) {
            w = wide;
        }
    }
    if (selected && state->focus == FOCUS_FIELD) {
        page_field_get(link, PART_LABEL, text);
        draw_edit_bar(state, x, y, w, text);
        return;
    }
    uint8_t color = selected && !choosing ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    draw_card(x, y, w, BAR_H, color, choosing ? COL_ACCENT : COL_BORDER);
    if (selected && !choosing) fill(x + 2, y + 4, 2, BAR_H - 8, COL_ACCENT);

    page_field_text(link, text);
    bool empty = text[0] == '\0';
    if (empty) page_field_get(link, PART_LABEL, text);
    print_fit(text, x + 8, y + 4, w - (is_list ? 28 : 16),
              empty && !selected ? COL_TEXT_SECONDARY : COL_TEXT_PRIMARY);
    if (!is_list) return;
    if (choosing) draw_list_arrow(x + w - 14, y + 4, -1, COL_ACCENT);
    draw_list_arrow(x + w - 14, y + (choosing ? 11 : 9), 1, choosing ? COL_ACCENT : COL_ICON_DEFAULT);
}

static int print_part(const char *part, int count, int x, int y, uint8_t color, bool bold) {
    return bold ? font_print_bold(part, count, x, y, color) : font_print(part, count, x, y, color);
}

static int part_width(const char *part, int count, bool bold) {
    int w = 0;
    while (count--) w += font_char_width(*part++, bold);
    return w;
}

/* Draws n characters of a link, field or button. Returns the x after them. */
static int draw_link_part(BrowserState *state, int link, const char *part, int n, int x, int y, bool bold) {
    bool selected = page_link_same(link, state->tab->selected_link);
    char type = page_field_type(link);
    if (*part == FIELD_BOX) {
        draw_field(state, link, x, y + 1);
        return x;
    }
    if (*part == GLYPH_CHECK_OFF[0]) {
        static const char *const glyphs[] = { GLYPH_CHECK_OFF, GLYPH_CHECK_ON, GLYPH_RADIO_OFF, GLYPH_RADIO_ON };
        if (selected) fill(x - 2, y - 2, 11, 11, COL_BG_ELEVATED);
        x = print(glyphs[(type == FIELD_RADIO ? 2 : 0) + page_field_is_on(link)], x, y, selected ? COL_ACCENT : COL_TEXT_PRIMARY);
        part++;
        if (--n == 0) return x;
    }
    int w = part_width(part, n, bold) - 1;
    if (type == FIELD_BUTTON) {
        gfx_SetColor(selected ? COL_ACCENT : COL_TEXT_SECONDARY);
        fill_soft(x, y - 2, w + 1, 10);
        return print_part(part, n, x, y, COL_BG_PRIMARY, bold);
    }
    if (selected) fill(x - 1, y, w + 2, PAGE_LINE_H, COL_BG_ELEVATED);
    if (selected || !type) { /* The label of a checkbox does not look like a link. */
        gfx_SetColor(selected ? COL_ACCENT : COL_ICON_MUTED);
        gfx_HorizLine(x, y + 9, w);
    }
    return print_part(part, n, x, y, COL_TEXT_PRIMARY, bold);
}

/* link is the first link that starts on this line or later. Returns the same for the next line. */
static int draw_web_line(BrowserState *state, const char *line, int link, int y) {
    uint8_t style = (uint8_t)*line++;
    bool bold = style & LINE_BOLD;
    bool in_link = style & LINE_IN_LINK;
    const int left = CONTENT_X + LINE_INDENT(style) * PAGE_INDENT;
    const uint8_t color = style & LINE_DIM ? COL_TEXT_SECONDARY : COL_TEXT_PRIMARY;
    int x = left;
    if (in_link) link--;
    if (style & LINE_QUOTE) fill(left - 6, y - 2, 2, PAGE_LINE_H, COL_BORDER);
    if (style & LINE_RULE) fill(left, y + (*line ? 9 : 4), CONTENT_X + CONTENT_W - left, 1, COL_BORDER);
    while (*line) {
        int n = (int)strcspn(line, "\x04\x0e\x0f");
        x = n && in_link ? draw_link_part(state, link, line, n, x, y, bold)
                         : print_part(line, n, x, y, color, bold);
        line += n;
        if (*line == COLUMN) {
            x = left + COLUMN_X(line[1]);
            line += 2;
        } else if (*line == LINK_START) {
            in_link = true;
            line++;
        } else if (*line == LINK_END) {
            in_link = false;
            link++;
            line++;
        }
    }
    return in_link ? link + 1 : link;
}

/* Draws the found text again, in the accent color. */
static void draw_match(const char *line, const PageMatch *match, int y) {
    const bool bold = *line & LINE_BOLD;
    const int left = CONTENT_X + LINE_INDENT(*line) * PAGE_INDENT;
    int x = left;
    for (int i = 1; line[i]; i++) {
        if (line[i] == COLUMN) {
            x = left + COLUMN_X(line[++i]);
        } else if (line[i] != LINK_START && line[i] != LINK_END) {
            int w = font_char_width(line[i], bold);
            if (i >= match->start && i < match->start + match->length) {
                fill(x - 1, y - 1, w + 1, 10, COL_ACCENT);
                print_part(line + i, 1, x, y, COL_BG_PRIMARY, bold);
            }
            x += w;
        }
    }
}

#define ABOVE_LINE 5 /* Fields can start this far above their line, and buttons two rows. */

/* Draws the part of the page between two rows of the screen. clear is for rows that are not empty yet. */
static void draw_web_rows(BrowserState *state, int top, int bottom, bool clear) {
    if (top < VIEWPORT_Y) top = VIEWPORT_Y;
    if (bottom > NAVBAR_Y) bottom = NAVBAR_Y;
    if (top >= bottom) return;
    font_set_clip((uint8_t)top, (uint8_t)bottom);
    if (clear) fill(0, top, SCREEN_WIDTH, bottom - top, COL_BG_PRIMARY);
    const int page_y = VIEWPORT_Y + 8 - state->tab->scroll_y;
    const int lines = page_lines();
    int line = top > page_y ? (top - page_y) / PAGE_LINE_H : 0;
    if (line > 0) line--; /* A field in it reaches into the next line. */
    int link = 0;
    while (link < page_links() && page_link_line(link) < line) link++;
    const char *text = page_line(line);
    for (int y = page_y + line * PAGE_LINE_H; line < lines && y < bottom + ABOVE_LINE; line++, y += PAGE_LINE_H) {
        link = draw_web_line(state, text, link, y);
        if (state->focus == FOCUS_FIND && state->find_done && state->match.count && line == state->match.line)
            draw_match(text, &state->match, y);
        text += strlen(text) + 1;
    }
    for (int i = 0; i < images_count(); i++)
        images_draw(i, CONTENT_X + images_x(i), page_y + images_line(i) * PAGE_LINE_H, top, bottom);
    font_set_clip(VIEWPORT_Y, NAVBAR_Y);
}

static void draw_link_rows(BrowserState *state, int link) {
    char type = page_field_type(link);
    int line = page_link_line(link), end = line + (type == FIELD_TEXT || type == FIELD_SELECT ? 2 : 1);
    for (const char *text = page_line(end); end < page_lines() && (*text & LINE_IN_LINK); end++) text += strlen(text) + 1;
    int y = VIEWPORT_Y + 8 - state->tab->scroll_y;
    draw_web_rows(state, y + line * PAGE_LINE_H - ABOVE_LINE, y + end * PAGE_LINE_H, true);
}

static void draw_web_link(BrowserState *state, int link) {
    if (link >= page_links()) return;
    for (int i = 0; i < page_links(); i++)
        if (page_link_same(i, link)) draw_link_rows(state, i);
}

static int drawn_scroll_y; /* Of the web page on screen. */

/* Copies what stays visible from the screen, because drawing it again takes several times as long. */
static void move_web_page(BrowserState *state, int old_link) {
    int up = state->tab->scroll_y - drawn_scroll_y;
    int kept = VIEWPORT_H - (up < 0 ? -up : up);
    if (kept <= 0) {
        draw_web_rows(state, VIEWPORT_Y, NAVBAR_Y, true);
        return;
    }
    int from = VIEWPORT_Y + (up > 0 ? up : 0), to = VIEWPORT_Y + (up < 0 ? -up : 0);
    gfx_CopyRectangle(gfx_screen, gfx_buffer, 0, (uint8_t)from, 0, (uint8_t)to, SCREEN_WIDTH, (uint8_t)kept);
    if (up > 0) draw_web_rows(state, NAVBAR_Y - up, NAVBAR_Y, true);
    else draw_web_rows(state, VIEWPORT_Y, VIEWPORT_Y - up, true);
    if (old_link != state->tab->selected_link) {
        draw_web_link(state, old_link);
        draw_web_link(state, state->tab->selected_link);
    }
    fill(SCREEN_WIDTH - 5, VIEWPORT_Y, 3, VIEWPORT_H, COL_BG_PRIMARY); /* The scroll bar moved too. */
}

/* old_link is the selected link on screen, or -1 to draw everything. */
static void draw_web_page(BrowserState *state, int old_link) {
    BrowserTab *tab = state->tab;
    const int lines = page_lines();
    int overflow = 8 + lines * PAGE_LINE_H + 4 - VIEWPORT_H;
    state->max_scroll_y = (int16_t)(overflow > 0 ? overflow : 0);
    if (lines == 0) { /* Keeps scroll_y for when the page is loaded. */
        if (web_held()) {
            print_heading("Open this page again?", VIEWPORT_Y + 8);
            print_fit(tab->title, CONTENT_X, VIEWPORT_Y + 24, CONTENT_W, COL_TEXT_PRIMARY);
            print_fit(tab->url, CONTENT_X, VIEWPORT_Y + 40, CONTENT_W, COL_TEXT_SECONDARY);
            print("ENTER: load it", CONTENT_X, VIEWPORT_Y + 56, COL_TEXT_SECONDARY);
            return;
        }
        const char *error = web_error();
        print_heading(error ? "Page not loaded" : "Loading...", VIEWPORT_Y + 8);
        print_fit(tab->url, CONTENT_X, VIEWPORT_Y + 24, CONTENT_W, COL_TEXT_SECONDARY);
        print_fit(error ? error : "CLEAR: stop", CONTENT_X, VIEWPORT_Y + 40, CONTENT_W,
                  error ? COL_TEXT_PRIMARY : COL_TEXT_SECONDARY);
        if (error) print("WINDOW: try again", CONTENT_X, VIEWPORT_Y + 56, COL_TEXT_SECONDARY);
        return;
    }
    if (tab->scroll_y > state->max_scroll_y) tab->scroll_y = state->max_scroll_y;
    if (old_link < 0) draw_web_rows(state, VIEWPORT_Y, NAVBAR_Y, false);
    else move_web_page(state, old_link);
    drawn_scroll_y = tab->scroll_y;
    draw_scrollbar(4, VIEWPORT_H, VIEWPORT_H + state->max_scroll_y, tab->scroll_y);
}

static void draw_page(BrowserState *state) {
    BrowserTab *tab = state->tab;
    int links = browser_link_count(state);
    int overflow = browser_links_top(state->page_type) + links * ROW_PITCH + 4 - VIEWPORT_H;
    state->max_scroll_y = (int16_t)(overflow > 0 ? overflow : 0);
    if (tab->scroll_y > state->max_scroll_y) tab->scroll_y = state->max_scroll_y;

    int y = VIEWPORT_Y + 8 - tab->scroll_y;
    switch (state->page_type) {
        case PAGE_NEW_TAB:
            if (state->home_active) draw_home(state);
            break;
        case PAGE_BOOKMARKS:
            print_heading("Bookmarks", y);
            if (links == 0)
                print("Open a page, then press MODE to bookmark it.", CONTENT_X, y + 16, COL_TEXT_SECONDARY);
            break;
        case PAGE_HISTORY:
            print_heading("History", y);
            break;
        case PAGE_TIPLANET:
            draw_portal(y, "TI-Planet Community Portal", "Welcome to TI-Planet on TI-84 Plus CE. Browse",
                        "C/ASM programs, tutorials and hardware specs.", "Featured links");
            break;
        case PAGE_CEMETECH:
            draw_portal(y, "Cemetech - TI-84 Plus CE", "eZ80 toolchain and GraphX showcase. Explore open-",
                        "source CE libraries, tools and forum releases.", "Related pages");
            break;
        case PAGE_HELP:
            draw_help(y);
            break;
        default:
            print_heading(tab->title, y);
            print("Address", CONTENT_X, y + 16, COL_TEXT_SECONDARY);
            print_fit(tab->url, CONTENT_X, y + 26, CONTENT_W, COL_TEXT_PRIMARY);
            break;
    }
    for (int i = 0; i < links; i++) draw_link(state, i);
    draw_scrollbar(4, VIEWPORT_H, VIEWPORT_H + state->max_scroll_y, tab->scroll_y);
}

/* --- Tab overview --- */

/* Wraps the URL. The card has room for 6 lines; a full-length URL needs about that many. */
static void print_wrapped(const char *url, int x, int y, int max_w) {
    for (int row = 0; row < 6 && *url; row++, y += 9) {
        int n = font_fit(url, max_w);
        font_print(url, n, x, y, COL_TEXT_SECONDARY);
        url += n;
    }
}

static void draw_tab_card(const BrowserTab *tab, int number, int x, int y, bool selected) {
    const int w = 148;
    const int title_h = 14;
    uint8_t border = selected ? COL_ACCENT : COL_BORDER;
    uint8_t color = selected ? COL_ACCENT : COL_BG_SECONDARY;
    uint8_t text = selected ? COL_BG_PRIMARY : COL_TEXT_PRIMARY;

    draw_card(x, y, w, 86, COL_BG_PRIMARY, border);
    gfx_SetColor(color);
    gfx_HorizLine(x + 2, y + 1, w - 4);
    gfx_FillRectangle(x + 1, y + 2, w - 2, title_h - 2);
    gfx_SetColor(border);
    gfx_HorizLine(x + 1, y + title_h, w - 2);

    char num[3];
    browser_append_number(num, number);
    int num_w = font_width(num, 2);
    print_page_icon(tab->url, x + 6, y + 4, text);
    print_fit(tab->title, x + 17, y + 4, w - 28 - num_w, text);
    print(num, x + w - 5 - num_w, y + 4, text);
    print_wrapped(tab->url, x + 6, y + 21, w - 11);
}

static void draw_tabs(const BrowserState *state) {
    if (state->tab_count == 0) {
        const int center_y = VIEWPORT_Y + VIEWPORT_H / 2;
        print_centered("No tabs open", 0, SCREEN_WIDTH - 1, center_y - 10, COL_TEXT_PRIMARY);
        print_centered("Press GRAPH to open one", 0, SCREEN_WIDTH - 1, center_y + 3, COL_TEXT_SECONDARY);
        return;
    }
    int first = state->tab_scroll_row * 2;
    for (int i = first; i < first + 4 && i < state->tab_count; i++)
        draw_tab_card(state->tabs[i], i + 1, 8 + (i & 1) * 156, VIEWPORT_Y + 8 + (i - first) / 2 * 94,
                      i == state->tab_selected);
    draw_scrollbar(8, 2, (state->tab_count + 1) / 2, state->tab_scroll_row);
}

/* --- Menu and theme selector --- */

static int dropdown_h; /* How far it has unrolled. 0 when closed. */
static bool dropdown_moving;

/* Draws the box and the highlight, which glides to selected_y, and limits what follows to the box. Returns false if
 * the box has just rolled up. */
static bool draw_dropdown(bool open, int h, int selected_y) {
    static int highlight_y;
    if (dropdown_h == 0) highlight_y = selected_y;
    highlight_y = ease(highlight_y, selected_y, 2, 1);
    if (open) dropdown_h = ease(dropdown_h, h, 2, 8);
    else dropdown_h -= h - dropdown_h + 8; /* The opposite, like the question below. */
    dropdown_moving = dropdown_h != h || highlight_y != selected_y;
    if (dropdown_h < 8) {
        dropdown_h = dropdown_moving = 0;
        return false;
    }
    draw_card(DROPDOWN_X, DROPDOWN_Y, DROPDOWN_W, dropdown_h, COL_BG_SECONDARY, COL_BORDER);
    font_set_clip(DROPDOWN_Y, (uint8_t)(DROPDOWN_Y + dropdown_h - 2));
    draw_surface(DROPDOWN_X + 4, highlight_y, DROPDOWN_W - 8, DROPDOWN_ROW, true);
    return true;
}

static void draw_menu(const BrowserState *state) {
    const char *const labels[6] = {
        state->sync_enabled ? "Autosave: ON" : "Autosave: OFF", "Theme", "New tab", "Bookmarks",
        browser_is_bookmarked(state, state->tab->url) ? "Remove bookmark" : "Bookmark page", "History"
    };
    int y = DROPDOWN_Y + 4;
    int selected = state->menu_selected;
    if (!draw_dropdown(state->focus == FOCUS_MENU, state->home_active ? 116 : 132,
                       y + 12 + selected * DROPDOWN_ROW + (selected < 2 ? 0 : 16))) return;
    for (int i = 0; i < 6; i++) {
        if (i == 4 && state->home_active) continue;
        if (i == 0 || i == 2) {
            if (i == 2) y += 4;
            print(i == 0 ? "Settings" : "Browser", DROPDOWN_X + 12, y + 2, COL_TEXT_SECONDARY);
            y += 12;
        }
        print(labels[i], DROPDOWN_X + 12, y + 4, COL_TEXT_PRIMARY);
        y += DROPDOWN_ROW;
    }
}

static void draw_theme_selector(const BrowserState *state) {
    int y = DROPDOWN_Y;
    if (!draw_dropdown(state->focus == FOCUS_THEMES, 20 + THEME_COUNT * DROPDOWN_ROW, y + 16 + state->theme * DROPDOWN_ROW)) return;
    print("Theme", DROPDOWN_X + 12, y + 6, COL_TEXT_SECONDARY);
    y += 16;
    for (int i = 0; i < THEME_COUNT; i++, y += DROPDOWN_ROW) {
        print(theme_names[i], DROPDOWN_X + 12, y + 4, COL_TEXT_PRIMARY);
        /* Page color with a text and an accent square on it. */
        const int x = DROPDOWN_X + DROPDOWN_W - 28;
        uint8_t swatch = (uint8_t)(COL_SWATCHES + i * 3);
        fill(x, y + 4, 16, 8, swatch);
        fill(x + 3, y + 6, 4, 4, swatch + 1);
        fill(x + 9, y + 6, 4, 4, swatch + 2);
    }
}

/* Opens from the middle of the page, and folds up the same way. On Home it just covers the title and the text below
 * it. Returns true if there is another step. */
static bool draw_close_question(const BrowserState *state) {
    const UIFocusMode focus = state->focus;
    static int shown_h; /* 0 when closed. */
    const int w = 172, h = 74, center_y = VIEWPORT_Y + VIEWPORT_H / 2;
    const int x = (SCREEN_WIDTH - w) / 2, y = center_y - h / 2;
    if (focus == FOCUS_CLOSE) shown_h = ease(shown_h, h, 2, 8);
    else shown_h -= h - shown_h + 8; /* The opposite: slow first, then faster. */
    if (shown_h <= 0 || (focus != FOCUS_CLOSE && focus != FOCUS_VIEWPORT)) {
        shown_h = 0;
        return false;
    }
    const int top = center_y - shown_h / 2;
    draw_card(x, top, w, shown_h, COL_BG_SECONDARY, COL_BORDER);
    font_set_clip((uint8_t)(top + 2), (uint8_t)(top + shown_h - 2));
    static const char title[] = "Close NetCE?";
    font_print_bold(title, MAX_TITLE_LEN, x + (w - part_width(title, sizeof(title) - 1, true) + 1) / 2, y + 11, COL_TEXT_PRIMARY);
    print_centered(state->sync_enabled ? "Your tabs will be saved" : "Your tabs will not be saved", x, w, y + 26, COL_TEXT_SECONDARY);
    for (int i = 0; i < 2; i++) {
        const int button_x = x + 8 + i * 80;
        if (state->stay_selected == (i == 0)) draw_surface(button_x, y + 44, 76, 22, true);
        else draw_card(button_x, y + 44, 76, 22, COL_BG_SECONDARY, COL_BORDER);
        print_centered(i == 0 ? "Stay" : "Close", button_x, 77, y + 51, COL_TEXT_PRIMARY);
    }
    return focus != FOCUS_CLOSE || shown_h != h;
}

void browser_ui_draw(BrowserState *state) {
    static bool same_page;     /* Both buffers hold the current page. */
    static uint8_t drawn_link[2]; /* The selected link in the back buffer and on screen. */
    uint8_t selected = state->tab->selected_link;
    const bool has_cards = state->page_type != PAGE_WEB; /* Web pages are redrawn as a whole. */
    if (has_cards && drawn_link[1] != selected) link_bar_h = 0;
    /* One more redraw after it is complete, for the other buffer. */
    bool link_bar_moving = link_bar_h < LINK_BAR_H;
    link_bar_h = ease(link_bar_h, LINK_BAR_H, 2, 1);

    font_set_clip(VIEWPORT_Y, NAVBAR_Y); /* Bookmarks can be taller than the page area. */
    if (state->focus != FOCUS_IMAGE) images_close_large();
    if (state->page_changed) {
        bool is_web = state->page_type == PAGE_WEB && state->focus != FOCUS_TABS && state->focus != FOCUS_IMAGE;
        /* While a page loads, its last line can still grow. */
        bool moved = is_web && state->page_moved && page_lines() > 0 && !web_loading();
        if (!moved) gfx_FillScreen(COL_BG_PRIMARY); /* Faster than filling only the page area. */
        if (is_web) draw_web_page(state, moved ? drawn_link[1] : -1);
        else if (state->focus == FOCUS_TABS) draw_tabs(state);
        else if (state->focus == FOCUS_IMAGE) print_centered("Loading picture...", 0, SCREEN_WIDTH, VIEWPORT_Y + VIEWPORT_H / 2 - 4, COL_TEXT_SECONDARY);
        else draw_page(state);
    } else {
        if (!same_page || state->focus == FOCUS_IMAGE) { /* The large image arrives on the screen only. */
            gfx_BlitScreen();
            drawn_link[0] = drawn_link[1];
        }
        if (!has_cards) {
            if (state->focus == FOCUS_FIELD || state->focus == FOCUS_OPTIONS) draw_field(state, selected, field_x, field_y);
        } else if (state->focus == FOCUS_VIEWPORT && drawn_link[0] != selected) {
            draw_link(state, drawn_link[0]);
            draw_link(state, selected);
        } else if (state->focus != FOCUS_TABS && browser_link_count(state) > 0) {
            draw_link_bar(link_y(state, selected));
        }
    }
    font_set_clip(0, SCREEN_HEIGHT);

    if (state->page_changed) draw_navbar(state);
    draw_header(state);
    static bool is_menu; /* Or the themes. The one that is open, or was last. */
    const bool is_open = state->focus == FOCUS_MENU || state->focus == FOCUS_THEMES;
    if (is_open) is_menu = state->focus == FOCUS_MENU;
    if (state->focus == FOCUS_IMAGE) dropdown_h = 0; /* The picture arrives on the screen only. */
    if (!is_open && !dropdown_h) dropdown_moving = false;
    else if (is_menu) draw_menu(state);
    else draw_theme_selector(state);
    bool question_moving = draw_close_question(state);
    font_set_clip(0, SCREEN_HEIGHT);

    same_page = !state->page_changed;
    drawn_link[0] = drawn_link[1];
    drawn_link[1] = selected;
    state->page_changed = false;
    /* Keep drawing until the animations end. */
    state->needs_redraw = state->loading_w >= SCREEN_WIDTH || (state->loading_w > 0 && state->loading_w < state->loading_target) || dropdown_moving || message_moving || link_bar_moving || question_moving;
    if ((question_moving && state->focus != FOCUS_CLOSE) || (dropdown_moving && !is_open)) browser_redraw_page(state); /* They uncover the page. */
}

void browser_ui_draw_message(const char *message, uint8_t color) {
    print_centered(message, 0, SCREEN_WIDTH - 1, WORDMARK_Y + 42, color);
}
