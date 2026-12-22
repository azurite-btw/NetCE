#include "input.h"
#include "config.h"
#include "themes.h"
#include <keypadc.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t group;
    uint8_t mask;
    char ch;
} KeyMapEntry;

/* Verified TI-84 Plus CE keypadc matrix mappings (keycodes 11..105) */
static const KeyMapEntry alpha_keymap[] = {
    /* Row 4: MATH (41) -> A, APPS (42) -> B, PRGM (43) -> C */
    {2, kb_Math,     'a'},
    {3, kb_Apps,     'b'},
    {4, kb_Prgm,     'c'},
    /* Row 5: X^-1 (51) -> D, SIN (52) -> E, COS (53) -> F, TAN (54) -> G, ^ (55) -> H */
    {2, kb_Recip,    'd'},
    {3, kb_Sin,      'e'},
    {4, kb_Cos,      'f'},
    {5, kb_Tan,      'g'},
    {6, kb_Power,    'h'},
    /* Row 6: X^2 (61) -> I, , (62) -> J, ( (63) -> K, ) (64) -> L, / (65) -> M */
    {2, kb_Square,   'i'},
    {3, kb_Comma,    'j'},
    {4, kb_LParen,   'k'},
    {5, kb_RParen,   'l'},
    {6, kb_Div,      'm'},
    /* Row 7: LOG (71) -> N, 7 (72) -> O, 8 (73) -> P, 9 (74) -> Q, * (75) -> R */
    {2, kb_Log,      'n'},
    {3, kb_7,        'o'},
    {4, kb_8,        'p'},
    {5, kb_9,        'q'},
    {6, kb_Mul,      'r'},
    /* Row 8: LN (81) -> S, 4 (82) -> T, 5 (83) -> U, 6 (84) -> V, - (85) -> W */
    {2, kb_Ln,       's'},
    {3, kb_4,        't'},
    {4, kb_5,        'u'},
    {5, kb_6,        'v'},
    {6, kb_Sub,      'w'},
    /* Row 9: STO-> (91) -> X, 1 (92) -> Y, 2 (93) -> Z, 3 (94) -> ?, + (95) -> space */
    {2, kb_Sto,      'x'},
    {3, kb_1,        'y'},
    {4, kb_2,        'z'},
    {5, kb_3,        '?'},
    {6, kb_Add,      ' '},
    /* Row 10: 0 (102) -> _, . (103) -> ., (-) (104) -> - */
    {3, kb_0,        '_'},
    {4, kb_DecPnt,   '.'},
    {5, kb_Chs,      '-'},
};

static const KeyMapEntry digit_keymap[] = {
    /* Row 10: 0 (102), . (103) -> :, (-) (104) */
    {3, kb_0,        '0'},
    {4, kb_DecPnt,   ':'},
    {5, kb_Chs,      '-'},
    /* Row 9: 1 (92), 2 (93), 3 (94), + (95) */
    {3, kb_1,        '1'},
    {4, kb_2,        '2'},
    {5, kb_3,        '3'},
    {6, kb_Add,      '+'},
    /* Row 8: 4 (82), 5 (83), 6 (84), - (85) */
    {3, kb_4,        '4'},
    {4, kb_5,        '5'},
    {5, kb_6,        '6'},
    {6, kb_Sub,      '-'},
    /* Row 7: 7 (72), 8 (73), 9 (74), * (75) */
    {3, kb_7,        '7'},
    {4, kb_8,        '8'},
    {5, kb_9,        '9'},
    {6, kb_Mul,      '*'},
    /* Row 6: , (62), ( (63), ) (64), / (65) */
    {3, kb_Comma,    ','},
    {4, kb_LParen,   '('},
    {5, kb_RParen,   ')'},
    {6, kb_Div,      '/'},
    /* Row 5: ^ (55) */
    {6, kb_Power,    '^'},
};

/* Key repeat timing, in input_update() calls (at least 16 ms each). */
#define REPEAT_DELAY 24
#define REPEAT_RATE  3
#define CLEAR_CONFIRM_TIME 180
#define IDLE_EXIT 18750 /* About 5 minutes. */
#define IDLE_WARN (IDLE_EXIT - 1875) /* About 30 seconds before that. */

static uint8_t prev_data[8];
static uint8_t hold_time;
static bool repeating;
static uint16_t idle_time;
static bool clear_armed; /* The next WINDOW press closes all tabs. */

static bool key_pressed(uint8_t group, uint8_t mask) {
    return ((kb_Data[group] & mask) != 0) && ((prev_data[group] & mask) == 0);
}

static bool new_key(uint8_t ignored_group1_keys) {
    for (int i = 1; i <= 7; i++) {
        uint8_t fresh = kb_Data[i] & (uint8_t)~prev_data[i];
        if (i == 1) fresh &= (uint8_t)~ignored_group1_keys;
        if (fresh) return true;
    }
    return false;
}

static const KeyMapEntry *active_keymap(const BrowserState *state, size_t *count) {
    if (state->alpha_lock) {
        *count = sizeof(alpha_keymap) / sizeof(alpha_keymap[0]);
        return alpha_keymap;
    }
    *count = sizeof(digit_keymap) / sizeof(digit_keymap[0]);
    return digit_keymap;
}

/* Held arrows repeat everywhere. Characters and DEL repeat only while editing
 * text, because elsewhere DEL closes tabs and removes bookmarks. */
static void update_key_repeat(const BrowserState *state) {
    uint8_t held[8] = { 0 };
    held[7] = 0xFF;
    if (state->focus == FOCUS_OMNIBAR) {
        size_t count;
        const KeyMapEntry *table = active_keymap(state, &count);
        for (size_t i = 0; i < count; i++) held[table[i].group] |= table[i].mask;
        held[1] = kb_Del;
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
    hold_time = REPEAT_DELAY - REPEAT_RATE;
    for (int i = 1; i <= 7; i++) prev_data[i] &= (uint8_t)~held[i];
    repeating = true;
}

/* Exits after a long time without keys, because the main loop never lets the
 * calculator turn off. Returns true if a key only dismissed the warning. */
static bool update_idle_exit(BrowserState *state, InputEvents *events) {
    if (new_key(0)) {
        bool warned = idle_time >= IDLE_WARN;
        idle_time = 0;
        if (warned) {
            state->status_timer = 0;
            state->needs_redraw = true;
        }
        return warned;
    }
    if (++idle_time >= IDLE_EXIT) {
        events->quit_requested = true;
    } else if (idle_time >= IDLE_WARN && (idle_time - IDLE_WARN) % 63 == 0) {
        char msg[sizeof(state->status_msg)];
        snprintf(msg, sizeof(msg), "Idle: closing in %ds, press any key", (IDLE_EXIT - idle_time) * 16 / 1000);
        browser_set_status(state, msg);
        state->status_timer = 255;
    }
    return false;
}

/* Any other key cancels a pending "close all tabs". */
static void update_clear_confirmation(BrowserState *state) {
    if (!clear_armed) return;
    if (new_key(kb_Window)) {
        state->status_timer = 0;
        state->needs_redraw = true;
    }
    if (state->status_timer == 0) clear_armed = false;
}

/* Assumes the Bookmarks/History row layout. Other link pages fit on one screen. */
static void show_selected_link(BrowserState *state) {
    int row_top = LIST_TOP + (int)state->selected_link * ROW_PITCH;
    int target_scroll = state->scroll_y;
    if (row_top - 4 < target_scroll) target_scroll = row_top - 4;
    if (state->selected_link == 0) target_scroll = 0; /* Show the heading too. */
    if (row_top + ROW_H > target_scroll + VIEWPORT_H - 4)
        target_scroll = row_top + ROW_H - (VIEWPORT_H - 4);
    if (target_scroll < 0) target_scroll = 0;
    if (target_scroll > state->max_scroll_y) target_scroll = state->max_scroll_y;
    if (target_scroll != state->scroll_y)
        browser_scroll_by(state, target_scroll - state->scroll_y);
}

static void focus_omnibar(BrowserState *state) {
    state->focus = FOCUS_OMNIBAR;
    state->edit_scroll = 0;
    state->status_timer = 0; /* Messages cover the address bar. */
    strcpy(state->edit_url, state->url); /* Same size, and url is always terminated. */
    state->cursor_pos = (int16_t)strlen(state->edit_url);
    state->needs_redraw = true;
}

static void clamp_and_scroll_viewport(BrowserState *state, int delta) {
    int next_y = (int)state->scroll_y + delta;
    if (next_y < 0) next_y = 0;
    if (next_y > (int)state->max_scroll_y) next_y = (int)state->max_scroll_y;
    if (next_y != (int)state->scroll_y) {
        state->scroll_y = (int16_t)next_y;
        state->needs_redraw = true;
    }
}

static void insert_char(BrowserState *state, char c) {
    size_t len = strlen(state->edit_url);
    if (len >= MAX_URL_LEN - 1) return;

    if (state->cursor_pos < 0) state->cursor_pos = 0;
    if ((size_t)state->cursor_pos > len) state->cursor_pos = (int16_t)len;

    for (size_t i = len + 1; i > (size_t)state->cursor_pos; i--) {
        state->edit_url[i] = state->edit_url[i - 1];
    }
    state->edit_url[state->cursor_pos] = c;
    state->cursor_pos++;
    state->needs_redraw = true;
}

static void delete_char(BrowserState *state) {
    size_t len = strlen(state->edit_url);
    if (state->cursor_pos <= 0 || len == 0) return;

    if ((size_t)state->cursor_pos > len) state->cursor_pos = (int16_t)len;

    for (size_t i = (size_t)state->cursor_pos - 1; i < len; i++) {
        state->edit_url[i] = state->edit_url[i + 1];
    }
    state->cursor_pos--;
    state->needs_redraw = true;
}

static void handle_omnibar_typing(BrowserState *state) {
    /* Keycode 31: ALPHA toggles between 'A' (letters) and '1' (digits/symbols) */
    if (key_pressed(2, kb_Alpha)) {
        state->alpha_lock = !state->alpha_lock;
        state->needs_redraw = true;
        return;
    }

    size_t count;
    const KeyMapEntry *table = active_keymap(state, &count);

    for (size_t i = 0; i < count; i++) {
        if (key_pressed(table[i].group, table[i].mask)) {
            insert_char(state, table[i].ch);
            return;
        }
    }
}

static uint8_t current_menu_count(const BrowserState *state) {
    return state->home_active ? 5 : 6;
}

static void execute_menu_selection(BrowserState *state) {
    uint8_t idx = state->menu_selected;
    if (state->home_active && idx == 4) idx = 5; /* Home has no "Bookmark page". */
    state->focus = FOCUS_VIEWPORT;
    switch (idx) {
        case 0: browser_set_sync(state, !state->sync_enabled); break;
        case 1: state->focus = FOCUS_THEMES; break;
        case 2: browser_new_tab(state, "netce://newtab"); state->focus = FOCUS_VIEWPORT; break;
        case 3: browser_navigate(state, "chrome://bookmarks"); break;
        case 4: browser_toggle_bookmark(state); break;
        case 5: browser_navigate(state, "chrome://history"); break;
    }
    state->needs_redraw = true;
}

/* Handles every key, so the selector cannot be left with an unconfirmed theme. */
static void update_theme_selector(BrowserState *state) {
    if (key_pressed(7, kb_Up)) {
        state->theme = (state->theme == 0) ? THEME_COUNT - 1 : state->theme - 1;
    } else if (key_pressed(7, kb_Down)) {
        state->theme = (state->theme + 1) % THEME_COUNT;
    } else if (key_pressed(6, kb_Enter)) {
        browser_save_theme(state);
        state->focus = FOCUS_VIEWPORT;
    } else if (key_pressed(6, kb_Clear) || key_pressed(1, kb_Mode)) {
        state->theme = state->saved_theme;
        state->focus = FOCUS_VIEWPORT;
    } else {
        return;
    }
    state->needs_redraw = true;
}

static void leave_tabs_overview(BrowserState *state) {
    /* With no open tabs, exiting the overview must return to the real Home view. */
    /* Index 0 is not a valid tab when the count is zero. Treat either
     * condition as Home rather than attempting to restore a selected tab. */
    if (state->tab_count == 0 || state->active_tab >= state->tab_count) {
        browser_go_home(state);
        state->tab_selected = 0;
        state->tab_scroll_row = 0;
        state->needs_redraw = true;
        return;
    }

    /* The highlighted card is the tab the user returns to. */
    if (state->tab_selected < state->tab_count) {
        browser_switch_tab(state, state->tab_selected);
    }
    state->focus = FOCUS_VIEWPORT;
    state->needs_redraw = true;
}

static void ensure_tab_visible(BrowserState *state) {
    if (state->tab_count == 0) {
        state->tab_selected = 0;
        state->tab_scroll_row = 0;
        return;
    }
    if (state->tab_selected >= state->tab_count) {
        state->tab_selected = state->tab_count - 1;
    }

    int sel_row = (int)state->tab_selected / 2;
    if (sel_row < (int)state->tab_scroll_row) {
        state->tab_scroll_row = (uint8_t)sel_row;
    } else if (sel_row >= (int)state->tab_scroll_row + 2) {
        state->tab_scroll_row = (uint8_t)(sel_row - 1);
    }
}

void input_init(void) {
    kb_Scan();
    for (int i = 1; i <= 7; i++) {
        prev_data[i] = kb_Data[i];
    }
}

void input_update(BrowserState *state, InputEvents *events) {
    events->quit_requested = false;
    kb_Scan();

    if (state->status_timer > 0) {
        state->status_timer--;
        if (state->status_timer == 0) {
            state->needs_redraw = true;
        }
    }

    if (update_idle_exit(state, events)) goto save_prev;
    update_key_repeat(state);
    update_clear_confirmation(state);

    if (state->focus == FOCUS_THEMES) {
        update_theme_selector(state);
        goto save_prev;
    }

    /* Keycode 22: MODE toggles the Universal 3-Dot Menu from any screen */
    if (key_pressed(1, kb_Mode)) {
        if (state->focus == FOCUS_MENU) {
            state->focus = FOCUS_VIEWPORT;
        } else {
            if (state->menu_selected >= current_menu_count(state))
                state->menu_selected = current_menu_count(state) - 1;
            state->focus = FOCUS_MENU;
        }
        state->needs_redraw = true;
        goto save_prev;
    }

    /* TRACE (F4) toggles the Tabs Overview, including when no tabs are open. */
    if (key_pressed(1, kb_Trace)) {
        if (state->focus == FOCUS_TABS) {
            leave_tabs_overview(state);
        } else {
            state->tab_selected = (state->tab_count > 0) ? state->active_tab : 0;
            ensure_tab_visible(state);
            state->focus = FOCUS_TABS;
        }
        state->needs_redraw = true;
        goto save_prev;
    }

    /* LINK key (blue label above X,T,theta,n) toggles the Omni Bar. */
    if (key_pressed(3, kb_GraphVar)) {
        if (state->focus == FOCUS_OMNIBAR) {
            state->focus = FOCUS_VIEWPORT;
        } else if (state->focus == FOCUS_VIEWPORT) {
            focus_omnibar(state);
        }
        state->needs_redraw = true;
        goto save_prev;
    }

    /* --- 1. Omni Bar Editing Mode --- */
    if (state->focus == FOCUS_OMNIBAR) {
        /* Keycode 45: CLEAR clears text first, or cancels editing */
        if (key_pressed(6, kb_Clear)) {
            if (state->edit_url[0] != '\0') {
                state->edit_url[0] = '\0';
                state->cursor_pos = 0;
            } else {
                state->focus = FOCUS_VIEWPORT;
            }
            state->needs_redraw = true;
            goto save_prev;
        }

        /* Keycode 105 (ENTER) or Keycode 33 (STAT): Submit search / URL */
        if (key_pressed(6, kb_Enter) || key_pressed(4, kb_Stat)) {
            browser_navigate(state, state->edit_url);
            state->focus = FOCUS_VIEWPORT;
            state->needs_redraw = true;
            goto save_prev;
        }

        /* Keycode 23: DEL backspace */
        if (key_pressed(1, kb_Del)) {
            delete_char(state);
            goto save_prev;
        }

        /* Keycode 24 & 26: LEFT / RIGHT cursor movement */
        if (key_pressed(7, kb_Left) && state->cursor_pos > 0) {
            state->cursor_pos--;
            state->needs_redraw = true;
            goto save_prev;
        }
        if (key_pressed(7, kb_Right) && (size_t)state->cursor_pos < strlen(state->edit_url)) {
            state->cursor_pos++;
            state->needs_redraw = true;
            goto save_prev;
        }

        /* Keycode 34: DOWN exits Omni Bar back to viewport */
        if (key_pressed(7, kb_Down)) {
            state->focus = FOCUS_VIEWPORT;
            state->needs_redraw = true;
            goto save_prev;
        }

        handle_omnibar_typing(state);
        goto save_prev;
    }

    /* --- 2. Universal 3-Dot Menu Overlay --- */
    if (state->focus == FOCUS_MENU) {
        /* Keycode 45: CLEAR closes menu */
        if (key_pressed(6, kb_Clear)) {
            state->focus = FOCUS_VIEWPORT;
            state->needs_redraw = true;
            goto save_prev;
        }
        /* Keycode 25 & 34: UP / DOWN menu selection */
        if (key_pressed(7, kb_Up)) {
            state->menu_selected = (state->menu_selected == 0)
                ? (current_menu_count(state) - 1)
                : (state->menu_selected - 1);
            state->needs_redraw = true;
            goto save_prev;
        }
        if (key_pressed(7, kb_Down)) {
            state->menu_selected = (state->menu_selected + 1) % current_menu_count(state);
            state->needs_redraw = true;
            goto save_prev;
        }
        /* Keycode 105: ENTER activates selected menu item */
        if (key_pressed(6, kb_Enter)) {
            execute_menu_selection(state);
            goto save_prev;
        }
        goto save_prev;
    }

    /* --- 3. Tabs Overview Mode --- */
    if (state->focus == FOCUS_TABS) {
        /* Keycode 45: CLEAR returns to viewport */
        if (key_pressed(6, kb_Clear)) {
            leave_tabs_overview(state);
            goto save_prev;
        }
        /* F2 twice clears every open tab; F3 returns to the separate Home view. */
        if (key_pressed(1, kb_Window)) {
            if (state->tab_count == 0) goto save_prev; /* Greyed out. */
            if (clear_armed) {
                clear_armed = false;
                browser_clear_tabs(state);
            } else {
                browser_set_status(state, "Press again to close all tabs");
                state->status_timer = CLEAR_CONFIRM_TIME;
                clear_armed = true;
            }
            goto save_prev;
        }
        if (key_pressed(1, kb_Zoom)) {
            browser_go_home(state);
            goto save_prev;
        }
        /* Keycodes 24, 26, 25, 34: 2-column grid navigation */
        if (key_pressed(7, kb_Left) && state->tab_selected > 0) {
            state->tab_selected--;
            ensure_tab_visible(state);
            state->needs_redraw = true;
            goto save_prev;
        }
        if (key_pressed(7, kb_Right) && (int)state->tab_selected + 1 < (int)state->tab_count) {
            state->tab_selected++;
            ensure_tab_visible(state);
            state->needs_redraw = true;
            goto save_prev;
        }
        if (key_pressed(7, kb_Up) && (int)state->tab_selected >= 2) {
            state->tab_selected -= 2;
            ensure_tab_visible(state);
            state->needs_redraw = true;
            goto save_prev;
        }
        if (key_pressed(7, kb_Down) && (int)state->tab_selected + 2 < (int)state->tab_count) {
            state->tab_selected += 2;
            ensure_tab_visible(state);
            state->needs_redraw = true;
            goto save_prev;
        }
        /* Keycode 105: ENTER opens selected tab */
        if (key_pressed(6, kb_Enter)) {
            browser_switch_tab(state, state->tab_selected);
            state->focus = FOCUS_VIEWPORT;
            state->needs_redraw = true;
            goto save_prev;
        }
        /* Keycode 15 (GRAPH / F5) or Keycode 95 (+): Add new tab and stay in overview */
        if (key_pressed(1, kb_Graph) || key_pressed(6, kb_Add)) {
            if (state->tab_count < MAX_TABS) browser_new_tab(state, "netce://newtab");
            ensure_tab_visible(state);
            goto save_prev;
        }
        /* Keycode 11 (Y= / F1) or Keycode 23 (DEL): Close selected tab */
        if (key_pressed(1, kb_Yequ) || key_pressed(1, kb_Del)) {
            browser_close_tab(state, state->tab_selected);
            if (state->tab_selected >= state->tab_count && state->tab_count > 0) {
                state->tab_selected = state->tab_count - 1;
            }
            ensure_tab_visible(state);
            state->needs_redraw = true;
            goto save_prev;
        }
        goto save_prev;
    }

    /* --- 4. Normal Viewport Navigation --- */
    /* Keycode 45: CLEAR quits the browser */
    if (key_pressed(6, kb_Clear)) {
        events->quit_requested = true;
        goto save_prev;
    }

    /* Keycode 11 (Y= / F1): Back */
    if (key_pressed(1, kb_Yequ)) {
        browser_go_back(state);
        state->needs_redraw = true;
        goto save_prev;
    }

    /* Keycode 12 (WINDOW / F2): Refresh */
    if (key_pressed(1, kb_Window)) {
        browser_refresh(state);
        goto save_prev;
    }

    /* Keycode 13 (ZOOM / F3): Home */
    if (key_pressed(1, kb_Zoom)) {
        if (!state->home_active) browser_go_home(state);
        goto save_prev;
    }

    /* Keycode 15 (GRAPH / F5): Forward */
    if (key_pressed(1, kb_Graph)) {
        browser_go_forward(state);
        state->needs_redraw = true;
        goto save_prev;
    }

    /* Links are vertical lists, so UP/DOWN select them. UP on the first link and
     * DOWN on the last fall through to scrolling. */
    int link_count = browser_get_page_link_count(state);
    if (link_count > 0) {
        bool up = key_pressed(7, kb_Up) && state->selected_link > 0;
        bool down = key_pressed(7, kb_Down) && state->selected_link + 1 < link_count;
        if (up || down) {
            if (up) state->selected_link--;
            else state->selected_link++;
            show_selected_link(state);
            state->needs_redraw = true;
            goto save_prev;
        }
        if (key_pressed(6, kb_Enter)) {
            const char *target = browser_get_page_link_url(state, state->selected_link);
            if (target) browser_navigate(state, target);
            goto save_prev;
        }
        /* Keycode 23: DEL removes the selected bookmark */
        if (state->page_type == PAGE_BOOKMARKS && key_pressed(1, kb_Del)) {
            browser_remove_bookmark(state, state->selected_link);
            /* The list is one row shorter; scroll before it is next drawn. */
            state->max_scroll_y = state->max_scroll_y > ROW_PITCH ? state->max_scroll_y - ROW_PITCH : 0;
            show_selected_link(state);
            goto save_prev;
        }
    }

    /* Keycode 25: UP scrolls up, or focuses Omni Bar when at the top */
    if (key_pressed(7, kb_Up)) {
        if (state->scroll_y > 0) {
            clamp_and_scroll_viewport(state, -24);
        } else if (!repeating) { /* Holding UP stops at the top. */
            focus_omnibar(state);
        }
        goto save_prev;
    }

    /* Keycode 34: DOWN scrolls down */
    if (key_pressed(7, kb_Down)) {
        clamp_and_scroll_viewport(state, 24);
        goto save_prev;
    }

    /* Keycode 24 & 26: LEFT / RIGHT also cycle through the links */
    if (link_count > 0 && state->page_type != PAGE_BOOKMARKS) {
        if (key_pressed(7, kb_Left)) {
            state->selected_link = (state->selected_link == 0)
                ? (uint8_t)(link_count - 1)
                : (state->selected_link - 1);
            state->needs_redraw = true;
            goto save_prev;
        }
        if (key_pressed(7, kb_Right)) {
            state->selected_link = (uint8_t)((state->selected_link + 1) % link_count);
            state->needs_redraw = true;
            goto save_prev;
        }
    }

save_prev:
    for (int i = 1; i <= 7; i++) {
        prev_data[i] = kb_Data[i];
    }
}