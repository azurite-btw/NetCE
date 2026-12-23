#include "browser_state.h"
#include "config.h"
#include "page.h"
#include "themes.h"
#include "url.h"
#include "web.h"
#include <fileioc.h>
#include <stdlib.h>
#include <string.h>

#define NEW_TAB_URL "home://start"
#define SAVE_VERSION 8
#define SAVE_VERSION_FULL 7 /* Always holds MAX_TABS tabs and MAX_BOOKMARKS bookmarks. */
#define SETTINGS_VERSION 1

/* Followed in the AppVar by the tabs, the bookmark count and the bookmarks. */
typedef struct {
    char magic[4];
    uint8_t version;
    uint8_t home_active;
    uint8_t unused;
    uint8_t tab_count;
    uint8_t active_tab;
} SaveHeader;

BrowserPageType browser_page_type(const char *url) {
    if (url[0] == '\0' || strcmp(url, NEW_TAB_URL) == 0 || strcmp(url, "netce://newtab") == 0)
        return PAGE_NEW_TAB;
    if (strcmp(url, "chrome://bookmarks") == 0) return PAGE_BOOKMARKS;
    if (strcmp(url, "chrome://history") == 0) return PAGE_HISTORY;
    if (strstr(url, "tiplanet.org")) return PAGE_TIPLANET;
    if (strstr(url, "cemetech.net")) return PAGE_CEMETECH;
    if (strstr(url, "about:help") || strcmp(url, "help") == 0) return PAGE_HELP;
    return PAGE_UNKNOWN;
}

static void copy_title(char *title, const char *text) {
    if (strlcpy(title, text, MAX_TITLE_LEN) >= MAX_TITLE_LEN) strcpy(title + MAX_TITLE_LEN - 4, "...");
}

void browser_title_from_url(char *title, const char *url) {
    static const char *const names[] = {
        [PAGE_NEW_TAB] = "New Tab", [PAGE_BOOKMARKS] = "Bookmarks", [PAGE_HISTORY] = "History",
        [PAGE_TIPLANET] = "TI-Planet", [PAGE_CEMETECH] = "Cemetech", [PAGE_HELP] = "NetCE Help"
    };
    const char *name = names[browser_page_type(url)];
    copy_title(title, name ? name : url_host(url));
}

void browser_set_title(BrowserTab *tab, const char *title) {
    copy_title(tab->title, title);
}

int browser_scroll_percent(const BrowserState *state) {
    return state->max_scroll_y > 0 ? (int)((int32_t)state->tab->scroll_y * 100 / state->max_scroll_y) : 0;
}

char *browser_append_number(char *out, int n) {
    if (n >= 10) out = browser_append_number(out, n / 10); /* printf() would add 5 KB. */
    *out++ = (char)('0' + n % 10);
    *out = '\0';
    return out;
}

void browser_redraw_page(BrowserState *state) {
    state->needs_redraw = state->page_changed = true;
    state->page_moved = false;
}

void browser_move_page(BrowserState *state) {
    bool only_moved = !state->page_changed || state->page_moved;
    browser_redraw_page(state);
    state->page_moved = only_moved;
}

void browser_set_status(BrowserState *state, const char *msg) {
    state->status_msg = msg;
    state->status_timer = 45;
    state->needs_redraw = true;
}

static void autosave(BrowserState *state) {
    if (state->sync_enabled && !browser_save(state))
        browser_set_status(state, "Autosave failed: Low RAM");
}

/* Call after changing which tab is shown or its URL. */
static void show_page(BrowserState *state) {
    static BrowserTab home_tab; /* Always empty. Not in BrowserState, which counts as program size. */
    BrowserTab *tab = state->tab = state->home_active ? &home_tab : state->tabs[state->active_tab];
    state->page_type = browser_page_type(tab->url);
    /* Without lwIP-CE, web addresses keep their built-in pages. */
    if (web_available() && (state->page_type == PAGE_UNKNOWN || state->page_type == PAGE_TIPLANET ||
                            state->page_type == PAGE_CEMETECH))
        state->page_type = PAGE_WEB;
    web_show(state);
    state->max_scroll_y = 0;
    /* Bookmarks may have been removed from another tab. */
    int links = browser_link_count(state);
    if (tab->selected_link >= links) tab->selected_link = links ? (uint8_t)(links - 1) : 0;
    browser_redraw_page(state);
}

static void show_home(BrowserState *state) {
    state->home_active = true;
    show_page(state);
}

static void open_url(BrowserState *state, const char *url) {
    BrowserTab *tab = state->tab;
    strcpy(tab->url, url);
    browser_title_from_url(tab->title, url);
    tab->scroll_y = 0;
    tab->selected_link = 0;
    state->loading_w = 1;
    state->loading_target = SCREEN_WIDTH;
    show_page(state);
}

bool browser_new_tab(BrowserState *state, const char *url) {
    if (state->tab_count >= MAX_TABS) {
        browser_set_status(state, "Max 10 tabs open");
        return false;
    }
    BrowserTab *tab = calloc(1, sizeof(BrowserTab));
    if (!tab) {
        browser_set_status(state, "No memory for a new tab");
        return false;
    }
    state->active_tab = state->tab_selected = state->tab_count++;
    state->home_active = false;
    state->tab = state->tabs[state->active_tab] = tab;
    strcpy(tab->history[0], url);
    tab->history_count = 1;
    open_url(state, url);
    autosave(state);
    return true;
}

void browser_switch_tab(BrowserState *state, int index) {
    if (index >= state->tab_count || (index == state->active_tab && !state->home_active)) return;
    state->active_tab = state->tab_selected = (uint8_t)index;
    state->home_active = false;
    show_page(state);
    autosave(state);
}

static void free_tabs(BrowserState *state, int first) {
    for (int i = first; i < MAX_TABS; i++) {
        free(state->tabs[i]);
        state->tabs[i] = NULL;
    }
}

void browser_close_tab(BrowserState *state, int index) {
    if (index >= state->tab_count) return;
    int last = --state->tab_count;
    const bool shown = state->tabs[index] == state->tab;
    free(state->tabs[index]);
    memmove(&state->tabs[index], &state->tabs[index + 1], (size_t)(last - index) * sizeof(state->tabs[0]));
    state->tabs[last] = NULL;

    if (state->active_tab > 0 && (index < state->active_tab || state->active_tab == last)) state->active_tab--;
    if (state->tab_selected > 0 && state->tab_selected == last) state->tab_selected--;
    if (last == 0) state->home_active = true;
    if (shown) show_page(state); /* Otherwise a page that was stopped would load again. */
    browser_set_status(state, "Closed tab");
    autosave(state);
}

void browser_clear_tabs(BrowserState *state) {
    free_tabs(state, 0);
    state->tab_count = state->active_tab = state->tab_selected = state->tab_scroll_row = 0;
    show_home(state);
    browser_set_status(state, "All tabs cleared");
    autosave(state);
}

void browser_navigate(BrowserState *state, const char *url) {
    if (url[0] == '\0') return;
    if (state->home_active) {
        browser_new_tab(state, url);
        return;
    }
    BrowserTab *tab = state->tab;
    open_url(state, url); /* First, because url may point into the history that moves below. */

    if (strcmp(tab->history[tab->history_index], tab->url) != 0) {
        if (tab->history_index < MAX_HISTORY - 1)
            tab->history_index++;
        else
            memmove(tab->history[0], tab->history[1], sizeof(tab->history) - MAX_URL_LEN);
        strcpy(tab->history[tab->history_index], tab->url);
    }
    tab->history_count = tab->history_index + 1;
    autosave(state);
}

bool browser_can_go_back(const BrowserState *state) {
    return state->tab->history_index > 0;
}

bool browser_can_go_forward(const BrowserState *state) {
    return state->tab->history_index + 1 < state->tab->history_count;
}

static void go_history(BrowserState *state, int step, const char *msg) {
    BrowserTab *tab = state->tab;
    tab->history_index = (uint8_t)(tab->history_index + step);
    open_url(state, tab->history[tab->history_index]);
    browser_set_status(state, msg);
    autosave(state);
}

void browser_go_back(BrowserState *state) {
    if (browser_can_go_back(state)) go_history(state, -1, "Back");
}

void browser_go_forward(BrowserState *state) {
    if (browser_can_go_forward(state)) go_history(state, 1, "Forward");
}

void browser_go_home(BrowserState *state) {
    state->focus = FOCUS_VIEWPORT;
    show_home(state);
    browser_set_status(state, "Home");
    autosave(state);
}

static int find_bookmark(const BrowserState *state, const char *url) {
    for (int i = 0; i < state->bookmark_count; i++)
        if (strcmp(state->bookmarks[i].url, url) == 0) return i;
    return -1;
}

bool browser_is_bookmarked(const BrowserState *state, const char *url) {
    return find_bookmark(state, url) >= 0;
}

void browser_remove_bookmark(BrowserState *state, int index) {
    if (index >= state->bookmark_count) return;
    int last = --state->bookmark_count;
    memmove(&state->bookmarks[index], &state->bookmarks[index + 1], (size_t)(last - index) * sizeof(BookmarkItem));
    if (state->page_type == PAGE_BOOKMARKS && last > 0 && state->tab->selected_link >= last)
        state->tab->selected_link = (uint8_t)(last - 1);
    browser_redraw_page(state);
    browser_set_status(state, "Bookmark removed");
    autosave(state);
}

static void add_bookmark(BrowserState *state, const char *title, const char *url) {
    BookmarkItem *item = &state->bookmarks[state->bookmark_count++];
    strcpy(item->title, title);
    strcpy(item->url, url);
}

void browser_toggle_bookmark(BrowserState *state) {
    int index = find_bookmark(state, state->tab->url);
    if (index >= 0) {
        browser_remove_bookmark(state, index);
    } else if (state->bookmark_count >= MAX_BOOKMARKS) {
        browser_set_status(state, "Max 10 bookmarks saved");
    } else {
        add_bookmark(state, state->tab->title, state->tab->url);
        browser_redraw_page(state);
        browser_set_status(state, "Bookmark added");
        autosave(state);
    }
}

const PageLink *browser_fixed_links(BrowserPageType type, int *count) {
    static const PageLink tiplanet[] = {
        { "Cemetech Developer Hub", "https://www.cemetech.net" },
        { "NetCE Browser Guide", "about:help" },
        { "Saved Bookmarks", "chrome://bookmarks" }
    };
    static const PageLink cemetech[] = {
        { "TI-Planet Portal", "https://tiplanet.org" },
        { "NetCE Controls & Help", "about:help" },
        { "Browsing History", "chrome://history" }
    };
    static const PageLink help[] = {
        { "Try Sample Page: TI-Planet", "https://tiplanet.org" },
        { "Try Sample Page: Cemetech", "https://www.cemetech.net" }
    };
    switch (type) {
        case PAGE_TIPLANET: *count = 3; return tiplanet;
        case PAGE_CEMETECH: *count = 3; return cemetech;
        case PAGE_HELP:     *count = 2; return help;
        default:            *count = 0; return NULL;
    }
}

int browser_links_top(BrowserPageType type) {
    return type == PAGE_HELP ? 202 : type == PAGE_TIPLANET || type == PAGE_CEMETECH ? 64 : LIST_TOP;
}

int browser_link_count(const BrowserState *state) {
    if (state->page_type == PAGE_BOOKMARKS) return state->bookmark_count;
    if (state->page_type == PAGE_HISTORY) return state->tab->history_count;
    if (state->page_type == PAGE_WEB) return page_links();
    int count;
    browser_fixed_links(state->page_type, &count);
    return count;
}

const char *browser_link_url(const BrowserState *state, int index) {
    if (state->page_type == PAGE_BOOKMARKS) return state->bookmarks[index].url;
    if (state->page_type == PAGE_HISTORY) return state->tab->history[state->tab->history_count - 1 - index];
    if (state->page_type == PAGE_WEB) {
        static char url[MAX_URL_LEN];
        return url_resolve(url, state->tab->url, page_link_href(index)) ? url : state->tab->url;
    }
    int count;
    return browser_fixed_links(state->page_type, &count)[index].url;
}

bool browser_save(const BrowserState *state) {
    const SaveHeader header = {
        { 'N', 'C', 'E', '6' }, SAVE_VERSION, state->home_active, 0, state->tab_count, state->active_tab
    };
    /* Write a full copy first, so a failed write leaves the previous save intact. */
    uint8_t handle = ti_Open(TEMP_APPVAR_NAME, "w");
    if (!handle) return false;
    bool ok = ti_Write(&header, sizeof(header), 1, handle) == 1;
    for (int i = 0; ok && i < state->tab_count; i++)
        ok = ti_Write(state->tabs[i], sizeof(BrowserTab), 1, handle) == 1;
    ok = ok && ti_Write(&state->bookmark_count, 1, 1, handle) == 1 &&
              ti_Write(state->bookmarks, sizeof(BookmarkItem), state->bookmark_count, handle) == state->bookmark_count;
    ti_Close(handle);
    if (!ok) {
        ti_Delete(TEMP_APPVAR_NAME);
        return false;
    }
    ti_Delete(SAVE_APPVAR_NAME);
    return ti_Rename(TEMP_APPVAR_NAME, SAVE_APPVAR_NAME) == 0;
}

/* A damaged save must not lead to reads or writes outside these arrays. */
static void sanitize_tab(BrowserTab *tab) {
    tab->url[MAX_URL_LEN - 1] = '\0';
    if (tab->url[0] == '\0') strcpy(tab->url, NEW_TAB_URL);
    browser_title_from_url(tab->title, tab->url);
    for (int i = 0; i < MAX_HISTORY; i++) tab->history[i][MAX_URL_LEN - 1] = '\0';
    if (tab->history_count == 0) {
        strcpy(tab->history[0], tab->url);
        tab->history_count = 1;
    }
    if (tab->history_count > MAX_HISTORY) tab->history_count = MAX_HISTORY;
    if (tab->history_index >= tab->history_count) tab->history_index = tab->history_count - 1;
    if (tab->scroll_y < 0) tab->scroll_y = 0;
    tab->selected_link = 0;
}

static bool load_save(BrowserState *state) {
    /* Recover a save interrupted before its rename. Does nothing if the save exists. */
    ti_Rename(TEMP_APPVAR_NAME, SAVE_APPVAR_NAME);

    uint8_t handle = ti_Open(SAVE_APPVAR_NAME, "r");
    if (!handle) return false;
    SaveHeader header;
    bool ok = ti_Read(&header, sizeof(header), 1, handle) == 1 && memcmp(header.magic, "NCE6", 4) == 0 &&
              (header.version == SAVE_VERSION || header.version == SAVE_VERSION_FULL) &&
              header.tab_count <= MAX_TABS && (header.tab_count == 0 || header.active_tab < header.tab_count);
    if (ok) {
        bool full = header.version == SAVE_VERSION_FULL;
        const int tabs = full ? MAX_TABS : header.tab_count;
        for (int i = 0; ok && i < tabs; i++) {
            state->tabs[i] = malloc(sizeof(BrowserTab));
            ok = state->tabs[i] && ti_Read(state->tabs[i], sizeof(BrowserTab), 1, handle) == 1;
        }
        ok = ok && ti_Read(&state->bookmark_count, 1, 1, handle) == 1 && state->bookmark_count <= MAX_BOOKMARKS;
        size_t bookmarks = full ? MAX_BOOKMARKS : state->bookmark_count;
        ok = ok && ti_Read(state->bookmarks, sizeof(BookmarkItem), bookmarks, handle) == bookmarks;
    }
    ti_Close(handle);
    free_tabs(state, ok ? header.tab_count : 0);
    if (!ok) return false;

    state->tab_count = header.tab_count;
    state->active_tab = state->tab_selected = header.tab_count ? header.active_tab : 0;
    state->home_active = header.home_active || header.tab_count == 0;
    for (int i = 0; i < state->tab_count; i++) sanitize_tab(state->tabs[i]);
    for (int i = 0; i < state->bookmark_count; i++) {
        state->bookmarks[i].title[MAX_TITLE_LEN - 1] = '\0';
        state->bookmarks[i].url[MAX_URL_LEN - 1] = '\0';
    }
    return true;
}

static void load_theme(BrowserState *state) {
    uint8_t data[2]; /* Format version, theme */
    uint8_t handle = ti_Open(SETTINGS_APPVAR_NAME, "r");
    if (!handle) return;
    if (ti_Read(data, sizeof(data), 1, handle) == 1 && data[0] == SETTINGS_VERSION && data[1] < THEME_COUNT)
        state->theme = state->saved_theme = data[1];
    ti_Close(handle);
}

void browser_state_init(BrowserState *state) {
    memset(state, 0, sizeof(*state));
    state->alpha_lock = true;
    load_theme(state);

    bool restored = load_save(state);
    if (restored) {
        state->sync_enabled = true;
        browser_set_status(state, "Session restored");
    } else {
        state->home_active = true;
        state->bookmark_count = 0;
        add_bookmark(state, "TI-Planet", "https://tiplanet.org");
        add_bookmark(state, "Cemetech", "https://www.cemetech.net");
        add_bookmark(state, "NetCE Help", "about:help");
    }
    show_page(state);
    if (restored) web_hold(state); /* The network may not be connected. */
}

bool browser_delete_save(void) {
    ti_Delete(TEMP_APPVAR_NAME);
    return ti_Delete(SAVE_APPVAR_NAME) != 0;
}

void browser_set_sync(BrowserState *state, bool enabled) {
    state->sync_enabled = enabled && browser_save(state);
    if (enabled)
        browser_set_status(state, state->sync_enabled ? "Autosave: ON (Saved)" : "Autosave failed: Low RAM");
    else
        browser_set_status(state, browser_delete_save() ? "Autosave: OFF (Deleted)" : "Autosave: OFF");
}

void browser_save_theme(BrowserState *state) {
    const uint8_t data[2] = { SETTINGS_VERSION, state->theme };
    state->saved_theme = state->theme;
    uint8_t handle = ti_Open(SETTINGS_APPVAR_NAME, "w");
    bool ok = handle && ti_Write(data, sizeof(data), 1, handle) == 1;
    if (handle) ti_Close(handle);
    if (!ok) {
        ti_Delete(SETTINGS_APPVAR_NAME);
        browser_set_status(state, "Theme not saved: Low RAM");
    }
}
