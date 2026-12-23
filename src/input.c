#include "input.h"
#include "config.h"
#include "images.h"
#include "page.h"
#include "themes.h"
#include "url.h"
#include "web.h"
#include <keypadc.h>
#include <string.h>

/* Characters by [letters][key group - 2][bit]. The letters are those printed on the keypad. */
static const char keymap[2][5][8] = {
    { "", "0147,", ":258(", "-369)", "\0+-*/^" },
    { "\0xsnida", "_ytojeb", ".zupkfc", "-?vqlg", "\0 wrmh" }
};

/* Key repeat timing, in input_update() calls (at least 16 ms each). */
#define REPEAT_DELAY 24
#define REPEAT_RATE_TEXT 1
#define REPEAT_RATE_LIST 4 /* Slower, because lists and menus are short. */
#define CLEAR_CONFIRM_TIME 180
#define FAST_LINES 8 /* About half a screen, so that the eyes can follow. */
#define SCROLL_TIME 60 /* About a second. */
#define ADDRESS_TIME 150
#define IDLE_EXIT 18750 /* About 5 minutes. */
#define IDLE_WARN (IDLE_EXIT - 1875) /* About 30 seconds before that. */

static uint8_t prev_data[8];
static uint8_t hold_time;
static bool repeating;
static uint16_t idle_time;
static bool symbol_typed; /* The next character is a letter again. */
static bool clear_armed; /* The next WINDOW press closes all tabs. */

static bool key_pressed(uint8_t group, uint8_t mask) {
    return (kb_Data[group] & (uint8_t)~prev_data[group] & mask) != 0;
}

static bool new_key(uint8_t ignored_group1_keys) {
    if (key_pressed(1, (uint8_t)~ignored_group1_keys)) return true;
    for (uint8_t i = 2; i <= 7; i++)
        if (key_pressed(i, 0xFF)) return true;
    return false;
}

static bool any_key(void) {
    for (uint8_t i = 1; i <= 7; i++)
        if (kb_Data[i]) return true;
    return false;
}

static bool is_typing(const BrowserState *state) {
    return state->focus == FOCUS_OMNIBAR || state->focus == FOCUS_FIELD || state->focus == FOCUS_FIND;
}

/* Held arrows repeat everywhere. Characters and DEL repeat only while editing
 * text, because elsewhere DEL closes tabs and removes bookmarks. */
static void update_key_repeat(const BrowserState *state) {
    uint8_t held[8] = { 0 };
    held[7] = 0xFF;
    if (is_typing(state)) {
        held[1] = kb_Del;
        for (int g = 0; g < 5; g++)
            for (int bit = 0; bit < 8; bit++)
                if (keymap[state->alpha_lock][g][bit]) held[g + 2] |= (uint8_t)(1 << bit);
    }
    bool any = false;
    for (int i = 1; i <= 7; i++) {
        held[i] &= kb_Data[i] & prev_data[i];
        if (held[i]) any = true;
    }

    repeating = false;
    /* A new key restarts the delay, so overlapping presses in fast typing never repeat. */
    if (!any || new_key(0)) {
        hold_time = 0;
        return;
    }
    if (++hold_time < REPEAT_DELAY) return;

    /* Forget the held keys so key_pressed() reports them again. */
    hold_time = REPEAT_DELAY - (is_typing(state) ? REPEAT_RATE_TEXT : REPEAT_RATE_LIST);
    for (int i = 1; i <= 7; i++) prev_data[i] &= (uint8_t)~held[i];
    repeating = true;
}

static void hide_status(BrowserState *state) {
    state->status_timer = 0;
    state->needs_redraw = true;
}

/* Exits after a long time without keys, because the main loop never lets the
 * calculator turn off. Returns true if a key only dismissed the warning. */
static bool update_idle_time(BrowserState *state) {
    if (new_key(0)) {
        bool warned = idle_time >= IDLE_WARN;
        idle_time = 0;
        if (warned) hide_status(state);
        return warned;
    }
    if (++idle_time >= IDLE_WARN && idle_time < IDLE_EXIT && (idle_time - IDLE_WARN) % 63 == 0) {
        static char msg[40] = "Idle: closing in ";
        strcpy(browser_append_number(msg + 17, (IDLE_EXIT - idle_time) * 16 / 1000), "s, press any key");
        browser_set_status(state, msg);
        state->status_timer = 255;
    }
    return false;
}

/* Any other key cancels a pending "close all tabs". */
static void update_clear_confirmation(BrowserState *state) {
    if (!clear_armed) return;
    if (new_key(kb_Window)) hide_status(state);
    if (state->status_timer == 0) clear_armed = false;
}

static void set_focus(BrowserState *state, UIFocusMode focus) {
    state->focus = focus;
    browser_redraw_page(state);
}

/* edit_url already has the text. */
static void start_typing(BrowserState *state, UIFocusMode focus) {
    set_focus(state, focus);
    state->edit_scroll = 0;
    state->alpha_lock = true;
    symbol_typed = false;
    state->blink_time = 0;
    state->cursor_pos = (uint8_t)strlen(state->edit_url);
}

static void focus_omnibar(BrowserState *state) {
    strcpy(state->edit_url, state->tab->url);
    start_typing(state, FOCUS_OMNIBAR);
    state->status_timer = 0; /* Messages cover the address bar. */
}

static void scroll_to(BrowserState *state, int y) {
    if (y > state->max_scroll_y) y = state->max_scroll_y;
    if (y < 0) y = 0;
    if (y == state->tab->scroll_y) return;
    state->tab->scroll_y = (int16_t)y;
    state->scroll_timer = SCROLL_TIME;
    browser_move_page(state);
}

/* The scroll bar returns to its normal color as the time runs out. */
static void update_scroll_timer(BrowserState *state) {
    if (state->scroll_timer == 0) return;
    if (--state->scroll_timer == 0) state->needs_redraw = true;
    themes_light_scrollbar(state->theme, state->scroll_timer < THEMES_FADE_STEPS ? state->scroll_timer : THEMES_FADE_STEPS);
}

/* Keys that scroll far, on every page. Returns true if one is used. */
static bool update_scroll_keys(BrowserState *state) {
    const int screen = VIEWPORT_H - 2 * PAGE_LINE_H; /* Two lines stay visible. */
    if (key_pressed(6, kb_Add)) scroll_to(state, state->tab->scroll_y + screen);
    else if (key_pressed(6, kb_Sub)) scroll_to(state, state->tab->scroll_y - screen);
    else if (key_pressed(4, kb_LParen)) scroll_to(state, 0);
    else if (key_pressed(5, kb_RParen)) scroll_to(state, state->max_scroll_y);
    else return false;
    return true;
}

static void select_link(BrowserState *state, int index) {
    state->tab->selected_link = (uint8_t)index;
    state->needs_redraw = true;
    int row_top = browser_links_top(state->page_type) + index * ROW_PITCH;
    int y = state->tab->scroll_y;
    if (row_top - 4 < y) y = row_top - 4;
    if (index == 0) y = 0; /* Show the heading too. */
    if (row_top + ROW_H > y + VIEWPORT_H - 4) y = row_top + ROW_H - (VIEWPORT_H - 4);
    scroll_to(state, y);
}

static int web_link_y(int link) {
    return 8 + page_link_line(link) * PAGE_LINE_H;
}

static bool web_link_visible(const BrowserState *state, int link) {
    int y = web_link_y(link) - state->tab->scroll_y;
    char type = page_field_type(link);
    return y >= 0 && y <= VIEWPORT_H - PAGE_LINE_H * (type == FIELD_TEXT || type == FIELD_SELECT ? 2 : 1);
}

/* Returns the next link in this direction, which may be past the last one. If the selected one was scrolled away,
 * it starts at the edge of the screen. */
static int next_web_link(const BrowserState *state, int dir) {
    int links = page_links();
    int link = state->tab->selected_link;
    if (link < links && web_link_visible(state, link)) {
        do link += dir; while (link >= 0 && link < links && page_link_repeats(link));
        return link;
    }
    link = dir > 0 ? 0 : links - 1;
    while (link >= 0 && link < links && !web_link_visible(state, link)) link += dir;
    return link;
}

/* Selects the next link on screen in this direction, or scrolls if there is none. */
static void move_on_web_page(BrowserState *state, int dir) {
    if (state->fast_scroll) {
        scroll_to(state, state->tab->scroll_y + dir * FAST_LINES * PAGE_LINE_H);
        return;
    }
    int link = next_web_link(state, dir);
    if (link >= 0 && link < page_links() && web_link_visible(state, link)) {
        state->tab->selected_link = (uint8_t)link;
        browser_move_page(state);
    } else {
        scroll_to(state, state->tab->scroll_y + dir * 3 * PAGE_LINE_H);
    }
}

/* Selects a link anywhere on the page and scrolls to it. */
static void jump_to_web_link(BrowserState *state, int link) {
    state->tab->selected_link = (uint8_t)link;
    if (!web_link_visible(state, link)) scroll_to(state, web_link_y(link) - VIEWPORT_H / 3);
    browser_move_page(state);
}

static void use_web_link(BrowserState *state, int link) {
    switch (page_field_type(link)) {
        case 0:
            browser_navigate(state, browser_link_url(state, link));
            break;
        case FIELD_BUTTON:
            web_submit(state, link);
            break;
        case FIELD_SELECT:
            set_focus(state, FOCUS_OPTIONS);
            break;
        case FIELD_TEXT:
            if (page_field_get(link, PART_VALUE, state->edit_url) < MAX_URL_LEN) start_typing(state, FOCUS_FIELD);
            else browser_set_status(state, "This text is too long to edit"); /* It would be cut off. */
            break;
        default:
            page_field_toggle(link);
            browser_redraw_page(state);
    }
}

/* 2ND selects one image after the other, and ENTER enlarges it. Any other key selects none, and CLEAR does nothing
 * else. Returns true if the key is used. */
static bool update_images(BrowserState *state) {
    if (key_pressed(1, kb_2nd)) {
        int image = images_next(state->tab->scroll_y);
        if (image < 0) return true;
        images_select(image);
        scroll_to(state, images_middle(image));
        browser_redraw_page(state);
        static char message[] = "Image 40 of 40, ENTER: enlarge";
        char *end = browser_append_number(message + 6, image + 1);
        strcpy(end, " of ");
        strcpy(browser_append_number(end + 4, images_count()), ", ENTER: enlarge");
        browser_set_status(state, message);
        return true;
    }
    if (images_selected() < 0 || !new_key(0)) return false;
    if (key_pressed(6, kb_Enter)) {
        web_open_image(state);
        return true;
    }
    images_select(-1);
    browser_redraw_page(state);
    return key_pressed(6, kb_Clear);
}

static void jump_to_heading(BrowserState *state, int dir) {
    int y = state->tab->scroll_y; /* A heading at the top of the screen is at a multiple of the line height. */
    int line = page_heading(dir > 0 ? y / PAGE_LINE_H : (y + PAGE_LINE_H - 1) / PAGE_LINE_H, dir);
    if (line >= 0) scroll_to(state, line * PAGE_LINE_H);
    if (y == state->tab->scroll_y) browser_set_status(state, dir > 0 ? "No more headings below" : "No more headings above");
}

static void show_link_address(BrowserState *state, int link) {
    static char message[MAX_URL_LEN];
    strcpy(message, browser_link_url(state, link));
    browser_set_status(state, message);
    state->status_timer = ADDRESS_TIME;
}

static void start_finding(BrowserState *state) {
    strcpy(state->edit_url, state->find_text);
    start_typing(state, FOCUS_FIND);
    state->find_done = false;
    state->status_timer = 0;
}

/* Returns false for keys that work as on other pages. */
static bool update_web_page(BrowserState *state) {
    if (update_images(state)) return true;
    int links = page_links();
    int selected = state->tab->selected_link;
    if (key_pressed(6, kb_Clear) && web_stop(state)) return true;
    if (key_pressed(1, kb_Window) || (web_held() && key_pressed(6, kb_Enter))) {
        web_reload(state);
    } else if (key_pressed(4, kb_Stat) && page_has_fields()) {
        web_submit(state, -1);
    } else if (key_pressed(4, kb_Prgm) && page_lines()) {
        web_open_view(state);
    } else if (key_pressed(4, kb_Cos) && page_lines()) {
        start_finding(state);
    } else if (key_pressed(6, kb_Mul | kb_Div) && page_lines()) {
        jump_to_heading(state, key_pressed(6, kb_Mul) ? 1 : -1);
    } else if (key_pressed(2, kb_Alpha) && page_lines()) {
        state->fast_scroll = !state->fast_scroll;
        browser_set_status(state, state->fast_scroll ? "UP/DOWN: scroll fast" : "UP/DOWN: links and text");
    } else if (key_pressed(5, kb_Vars) && selected < links && !page_field_type(selected) &&
               web_link_visible(state, selected)) {
        show_link_address(state, selected);
    } else if (key_pressed(7, kb_Down)) {
        move_on_web_page(state, 1);
    } else if (key_pressed(7, kb_Up)) {
        if (state->tab->scroll_y == 0 && (state->fast_scroll || links == 0 || selected == 0 || !web_link_visible(state, 0))) {
            state->tab->selected_link = 0;
            return false; /* To the address bar. */
        }
        move_on_web_page(state, -1);
    } else if (key_pressed(7, kb_Left | kb_Right)) {
        int dir = key_pressed(7, kb_Left) ? -1 : 1, link = next_web_link(state, dir);
        if (link < 0 || link >= links) link = selected + dir; /* None on screen, or the last one. */
        if (links) jump_to_web_link(state, (link + links) % links);
    } else if (key_pressed(6, kb_Enter)) {
        if (selected < links && web_link_visible(state, selected)) use_web_link(state, selected);
    } else {
        return false;
    }
    return true;
}

static void type_char(BrowserState *state) {
    for (uint8_t g = 0; g < 5; g++) {
        for (int bit = 0; bit < 8; bit++) {
            char c = keymap[state->alpha_lock][g][bit];
            if (!c || !key_pressed(g + 2, (uint8_t)(1 << bit))) continue;
            size_t len = strlen(state->edit_url);
            if (len + 1 >= (state->focus == FOCUS_FIND ? sizeof(state->find_text) : MAX_URL_LEN)) return;
            char *cursor = &state->edit_url[state->cursor_pos++];
            memmove(cursor + 1, cursor, len + 1 - (size_t)(cursor - state->edit_url));
            *cursor = c;
            symbol_typed = !state->alpha_lock;
            return;
        }
    }
}

/* In the address bar, or in a field of a web page. */
static void update_typing(BrowserState *state) {
    const bool in_field = state->focus == FOCUS_FIELD;
    /* Not before the key is released, so that a held digit repeats. */
    if (symbol_typed && !repeating && (new_key(0) || !any_key())) {
        symbol_typed = false;
        state->alpha_lock = true;
        state->needs_redraw = true;
    }
    if (!new_key(0)) {
        if (++state->blink_time % CURSOR_BLINK == 0) state->needs_redraw = true;
        return;
    }
    state->blink_time = 0;
    state->needs_redraw = true;
    char *cursor = &state->edit_url[state->cursor_pos];
    if (key_pressed(6, kb_Clear)) { /* Erases the text first, then cancels. */
        if (state->edit_url[0] == '\0') set_focus(state, FOCUS_VIEWPORT);
        state->edit_url[0] = '\0';
        state->cursor_pos = 0;
    } else if (key_pressed(6, kb_Enter) || key_pressed(4, kb_Stat)) {
        char url[MAX_URL_LEN];
        if (!in_field && !url_from_typed(url, state->edit_url)) {
            browser_set_status(state, "Too long to search");
            return;
        }
        set_focus(state, FOCUS_VIEWPORT);
        if (in_field) web_submit(state, state->tab->selected_link);
        else browser_navigate(state, url);
    } else if (key_pressed(1, kb_Del)) {
        if (state->cursor_pos == 0) return;
        memmove(cursor - 1, cursor, strlen(cursor) + 1);
        state->cursor_pos--;
    } else if (key_pressed(7, kb_Left) && state->cursor_pos > 0) {
        state->cursor_pos--;
    } else if (key_pressed(7, kb_Right) && *cursor) {
        state->cursor_pos++;
    } else if (key_pressed(7, kb_Down)) {
        set_focus(state, FOCUS_VIEWPORT);
        if (in_field) move_on_web_page(state, 1);
    } else if (key_pressed(7, kb_Up) && in_field) {
        set_focus(state, FOCUS_VIEWPORT);
        move_on_web_page(state, -1);
    } else if (key_pressed(2, kb_Alpha)) {
        state->alpha_lock = !state->alpha_lock;
    } else {
        type_char(state);
    }
}

/* The page has the text after every key, so any way of leaving the field keeps it. */
static void update_field(BrowserState *state) {
    int link = state->tab->selected_link;
    update_typing(state);
    if (state->focus != FOCUS_FIELD || page_field_set(link, state->edit_url)) return;
    page_field_get(link, PART_VALUE, state->edit_url);
    state->cursor_pos = (uint8_t)strlen(state->edit_url);
    browser_set_status(state, "This page has no room for more");
}

static void find_next(BrowserState *state, int dir) {
    if (!state->find_done) { /* Start with what is on screen. */
        state->match = (PageMatch){ .line = state->tab->scroll_y / PAGE_LINE_H };
        state->find_done = true;
    }
    page_find(state->find_text, dir, &state->match);
    if (state->match.count) {
        int y = 8 + state->match.line * PAGE_LINE_H;
        int on_screen = y - state->tab->scroll_y;
        if (on_screen < 0 || on_screen > VIEWPORT_H - PAGE_LINE_H) scroll_to(state, y - VIEWPORT_H / 3);
    }
    state->blink_time = 0;
    browser_redraw_page(state);
}

static void update_find(BrowserState *state) {
    const bool enter = key_pressed(6, kb_Enter) || key_pressed(4, kb_Stat);
    if (state->edit_url[0] && enter) {
        find_next(state, 1);
    } else if (state->edit_url[0] && key_pressed(7, kb_Up | kb_Down)) {
        find_next(state, key_pressed(7, kb_Up) ? -1 : 1);
    } else if (enter || (state->find_done && key_pressed(6, kb_Clear))) {
        set_focus(state, FOCUS_VIEWPORT);
    } else {
        update_typing(state);
        if (state->focus != FOCUS_FIND || strcmp(state->find_text, state->edit_url) == 0) return;
        strcpy(state->find_text, state->edit_url);
        if (state->find_done) browser_redraw_page(state); /* Without the old match. */
        state->find_done = false;
    }
}

static void update_options(BrowserState *state) {
    if (key_pressed(7, kb_Up | kb_Down)) {
        page_field_choose(state->tab->selected_link, key_pressed(7, kb_Up) ? -1 : 1);
        state->needs_redraw = true;
    } else if (key_pressed(6, kb_Enter | kb_Clear)) {
        set_focus(state, FOCUS_VIEWPORT);
    }
}

static uint8_t menu_count(const BrowserState *state) {
    return state->home_active ? 5 : 6;
}

static void activate_menu_item(BrowserState *state) {
    int item = state->menu_selected;
    if (state->home_active && item == 4) item = 5; /* Home has no "Bookmark page". */
    set_focus(state, item == 1 ? FOCUS_THEMES : FOCUS_VIEWPORT);
    switch (item) {
        case 0: browser_set_sync(state, !state->sync_enabled); break;
        case 2: browser_new_tab(state, "netce://newtab"); break;
        case 3: browser_navigate(state, "chrome://bookmarks"); break;
        case 4: browser_toggle_bookmark(state); break;
        case 5: browser_navigate(state, "chrome://history"); break;
    }
}

static void update_menu(BrowserState *state) {
    uint8_t count = menu_count(state);
    if (key_pressed(6, kb_Clear)) {
        set_focus(state, FOCUS_VIEWPORT);
    } else if (key_pressed(7, kb_Up)) {
        state->menu_selected = (state->menu_selected ? state->menu_selected : count) - 1;
        state->needs_redraw = true;
    } else if (key_pressed(7, kb_Down)) {
        state->menu_selected = (state->menu_selected + 1) % count;
        state->needs_redraw = true;
    } else if (key_pressed(6, kb_Enter)) {
        activate_menu_item(state);
    }
}

/* Handles every key, so the selector cannot be left with an unconfirmed theme. */
static void update_theme_selector(BrowserState *state) {
    if (key_pressed(7, kb_Up)) {
        state->theme = (state->theme ? state->theme : THEME_COUNT) - 1;
        state->needs_redraw = true;
    } else if (key_pressed(7, kb_Down)) {
        state->theme = (state->theme + 1) % THEME_COUNT;
        state->needs_redraw = true;
    } else if (key_pressed(6, kb_Enter)) {
        set_focus(state, FOCUS_VIEWPORT);
        browser_save_theme(state);
    } else if (key_pressed(6, kb_Clear) || key_pressed(1, kb_Mode)) {
        set_focus(state, FOCUS_VIEWPORT);
        state->theme = state->saved_theme;
    }
}

static void select_tab(BrowserState *state, int index) {
    state->tab_selected = (uint8_t)index;
    int row = index / 2;
    if (row < state->tab_scroll_row) state->tab_scroll_row = (uint8_t)row;
    if (row > state->tab_scroll_row + 1) state->tab_scroll_row = (uint8_t)(row - 1);
    /* Closing tabs must not leave an empty row on screen. */
    while (state->tab_scroll_row && state->tab_scroll_row * 2 + 2 >= state->tab_count) state->tab_scroll_row--;
    browser_redraw_page(state);
}

/* The selected card is the tab the user returns to. */
static void leave_tabs(BrowserState *state) {
    if (state->tab_count == 0) {
        browser_go_home(state);
        return;
    }
    browser_switch_tab(state, state->tab_selected);
    set_focus(state, FOCUS_VIEWPORT);
}

static void update_tabs(BrowserState *state) {
    int selected = state->tab_selected;
    int count = state->tab_count;
    if (key_pressed(6, kb_Clear)) {
        leave_tabs(state);
    } else if (key_pressed(1, kb_Window)) {
        if (count == 0) return; /* Greyed out. */
        if (clear_armed) {
            clear_armed = false;
            browser_clear_tabs(state);
        } else {
            browser_set_status(state, "Press again to close all tabs");
            state->status_timer = CLEAR_CONFIRM_TIME;
            clear_armed = true;
        }
    } else if (key_pressed(1, kb_Zoom)) {
        browser_go_home(state);
    } else if (key_pressed(7, kb_Left) && selected > 0) {
        select_tab(state, selected - 1);
    } else if (key_pressed(7, kb_Right) && selected + 1 < count) {
        select_tab(state, selected + 1);
    } else if (key_pressed(7, kb_Up) && selected >= 2) {
        select_tab(state, selected - 2);
    } else if (key_pressed(7, kb_Down) && selected + 2 < count) {
        select_tab(state, selected + 2);
    } else if (key_pressed(6, kb_Enter)) {
        browser_switch_tab(state, selected);
        set_focus(state, FOCUS_VIEWPORT);
    } else if (key_pressed(1, kb_Graph) || key_pressed(6, kb_Add)) {
        if (count == MAX_TABS) return;
        browser_new_tab(state, "netce://newtab");
        select_tab(state, state->tab_selected);
    } else if (key_pressed(1, kb_Yequ | kb_Del)) {
        browser_close_tab(state, selected);
        select_tab(state, state->tab_selected);
    }
}

static void update_page(BrowserState *state) {
    if (state->page_type == PAGE_WEB && update_web_page(state)) return;
    if (update_scroll_keys(state)) return;
    if (state->home_active) {
        for (int i = 0; i < state->bookmark_count && i < 9; i++) {
            /* 1 to 3 are in groups 3 to 5. The rows above them have the next bits. */
            if (!key_pressed((uint8_t)(3 + i % 3), (uint8_t)(kb_1 << i / 3))) continue;
            browser_navigate(state, state->bookmarks[i].url);
            return;
        }
    }
    int links = browser_link_count(state);
    int selected = state->tab->selected_link;
    if (key_pressed(6, kb_Clear)) {
        state->stay_selected = false;
        set_focus(state, FOCUS_CLOSE);
    } else if (key_pressed(1, kb_Yequ)) {
        browser_go_back(state);
    } else if (key_pressed(1, kb_Window)) {
        if (!state->home_active) {
            browser_set_status(state, "Reloaded");
            state->loading_w = 1;
            state->loading_target = SCREEN_WIDTH;
        }
    } else if (key_pressed(1, kb_Zoom)) {
        if (!state->home_active) browser_go_home(state);
    } else if (key_pressed(1, kb_Graph)) {
        browser_go_forward(state);
    } else if (key_pressed(7, kb_Up) && selected > 0) {
        select_link(state, selected - 1);
    } else if (key_pressed(7, kb_Down) && selected + 1 < links) {
        select_link(state, selected + 1);
    } else if (key_pressed(6, kb_Enter) && links) {
        browser_navigate(state, browser_link_url(state, selected));
    } else if (key_pressed(1, kb_Del) && links && state->page_type == PAGE_BOOKMARKS) {
        browser_remove_bookmark(state, selected);
        state->max_scroll_y -= ROW_PITCH; /* Scroll before the shorter list is drawn. */
        select_link(state, state->tab->selected_link);
    } else if (key_pressed(7, kb_Up)) {
        if (state->tab->scroll_y > 0) scroll_to(state, state->tab->scroll_y - 24);
        else if (!repeating) focus_omnibar(state); /* Holding UP stops at the top. */
    } else if (key_pressed(7, kb_Down)) {
        scroll_to(state, state->tab->scroll_y + 24);
    } else if (links && state->page_type != PAGE_BOOKMARKS) {
        if (key_pressed(7, kb_Left)) select_link(state, (selected ? selected : links) - 1);
        else if (key_pressed(7, kb_Right)) select_link(state, (selected + 1) % links);
    }
}

static void update_picture(BrowserState *state) {
    static const struct { uint8_t group, keys; char where[7]; } moves[] = {
        { 7, kb_Down, "down" }, { 6, kb_Add, "down" }, { 7, kb_Up, "up" }, { 6, kb_Sub, "up" }, { 7, kb_Left, "left" },
        { 7, kb_Right, "right" }, { 4, kb_LParen, "top" }, { 5, kb_RParen, "bottom" }, { 1, kb_2nd, "in" }, { 2, kb_Alpha, "out" }
    };
    if (repeating) return; /* A new picture takes longer than that. */
    if (key_pressed(1, kb_Yequ) || key_pressed(6, kb_Clear) || key_pressed(4, kb_Prgm)) set_focus(state, FOCUS_VIEWPORT);
    for (uint8_t i = 0; i < sizeof(moves) / sizeof(moves[0]); i++)
        if (key_pressed(moves[i].group, moves[i].keys)) web_move_view(state, moves[i].where);
}

/* Returns false to close the program. */
static bool handle_keys(BrowserState *state) {
    if (state->focus == FOCUS_CLOSE) {
        if (key_pressed(6, kb_Clear)) {
            set_focus(state, FOCUS_VIEWPORT);
        } else if (key_pressed(6, kb_Enter)) {
            if (!state->stay_selected) return false;
            set_focus(state, FOCUS_VIEWPORT);
        } else if (key_pressed(7, kb_Left | kb_Right)) {
            state->stay_selected = (kb_Data[7] & kb_Left) != 0;
            state->needs_redraw = true;
        }
    } else if (state->focus == FOCUS_IMAGE) {
        update_picture(state);
    } else if (state->focus == FOCUS_THEMES) {
        update_theme_selector(state);
    } else if (key_pressed(1, kb_Mode)) {
        if (state->focus == FOCUS_TABS) leave_tabs(state);
        if (state->menu_selected >= menu_count(state)) state->menu_selected = menu_count(state) - 1;
        set_focus(state, state->focus == FOCUS_MENU ? FOCUS_VIEWPORT : FOCUS_MENU);
    } else if (key_pressed(1, kb_Trace)) {
        if (state->focus == FOCUS_TABS) {
            leave_tabs(state);
        } else {
            set_focus(state, FOCUS_TABS);
            select_tab(state, state->active_tab);
        }
    } else if (key_pressed(3, kb_GraphVar)) {
        if (is_typing(state) || state->focus == FOCUS_OPTIONS) set_focus(state, FOCUS_VIEWPORT);
        else if (state->focus == FOCUS_VIEWPORT) focus_omnibar(state);
    } else switch (state->focus) {
        case FOCUS_OMNIBAR: update_typing(state); break;
        case FOCUS_FIELD:   update_field(state); break;
        case FOCUS_FIND:    update_find(state); break;
        case FOCUS_OPTIONS: update_options(state); break;
        case FOCUS_MENU:    update_menu(state); break;
        case FOCUS_TABS:    update_tabs(state); break;
        default:            update_page(state);
    }
    return true;
}

static void remember_keys(void) {
    for (int i = 1; i <= 7; i++) prev_data[i] = kb_Data[i];
}

void input_init(void) {
    kb_Scan();
    remember_keys();
}

bool input_update(BrowserState *state) {
    kb_Scan();
    if (state->status_timer > 0 && --state->status_timer == 0) state->needs_redraw = true;

    update_scroll_timer(state);

    bool running = true;
    if (!update_idle_time(state)) {
        update_key_repeat(state);
        update_clear_confirmation(state);
        running = handle_keys(state) && idle_time < IDLE_EXIT;
    }
    remember_keys();
    return running;
}
