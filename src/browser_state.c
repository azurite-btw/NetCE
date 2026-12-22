#include "browser_state.h"
#include "themes.h"
#include <fileioc.h>
#include <stddef.h>
#include <string.h>

#define SAVE_MAGIC_0 'N'
#define SAVE_MAGIC_1 'C'
#define SAVE_MAGIC_2 'E'
#define SAVE_MAGIC_3 '6'
#define SAVE_VERSION 7
#define SAVE_VERSION_LEGACY 6

typedef struct {
    char magic[4];
    uint8_t version;
    uint8_t reserved_theme_mode; /* Retained for compatibility with existing save layout. */
    bool desktop_site;
    uint8_t tab_count;
    uint8_t active_tab;
} BrowserSaveHeader;

/* The serialized layout remains byte-for-byte compatible with versions 6/7. */
typedef struct {
    BrowserSaveHeader header;
    BrowserTab tabs[MAX_TABS];
    uint8_t bookmark_count;
    BookmarkItem bookmarks[MAX_BOOKMARKS];
} BrowserSaveLayout;

/* Model the original implicit-padding struct to verify binary save compatibility. */
typedef struct {
    char magic[4];
    uint8_t version;
    uint8_t reserved_theme_mode;
    bool desktop_site;
    uint8_t tab_count;
    uint8_t active_tab;
    BrowserTab tabs[MAX_TABS];
    uint8_t bookmark_count;
    BookmarkItem bookmarks[MAX_BOOKMARKS];
} BrowserSaveLegacyLayout;

typedef char save_header_alignment_check[
    (offsetof(BrowserSaveLayout, tabs) == sizeof(BrowserSaveHeader) &&
     offsetof(BrowserSaveLegacyLayout, tabs) == sizeof(BrowserSaveHeader) &&
     sizeof(BrowserSaveLayout) == sizeof(BrowserSaveLegacyLayout)) ? 1 : -1
];

#define SETTINGS_VERSION 1

static void copy_str_bounded(char *dst, const char *src, size_t dst_size) {
    if (dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    strncpy(dst, src, dst_size - 1);
    dst[dst_size - 1] = '\0';
}

BrowserPageType browser_page_type(const char *url) {
    if (url[0] == '\0' || strcmp(url, "home://start") == 0 || strcmp(url, "netce://newtab") == 0)
        return PAGE_NEW_TAB;
    if (strcmp(url, "chrome://bookmarks") == 0) return PAGE_BOOKMARKS;
    if (strcmp(url, "chrome://history") == 0) return PAGE_HISTORY;
    if (strstr(url, "tiplanet.org")) return PAGE_TIPLANET;
    if (strstr(url, "cemetech.net")) return PAGE_CEMETECH;
    if (strstr(url, "about:help") || strcmp(url, "help") == 0) return PAGE_HELP;
    return PAGE_UNKNOWN;
}

static void refresh_page_type(BrowserState *state) {
    state->page_type = browser_page_type(state->url);
}

void browser_title_from_url(char *title, const char *url) {
    const char *name;
    switch (browser_page_type(url)) {
        case PAGE_NEW_TAB:   name = "New Tab"; break;
        case PAGE_BOOKMARKS: name = "Bookmarks"; break;
        case PAGE_HISTORY:   name = "History"; break;
        case PAGE_TIPLANET:  name = "TI-Planet"; break;
        case PAGE_CEMETECH:  name = "Cemetech"; break;
        case PAGE_HELP:      name = "NETCE Help"; break;
        default:
            name = strstr(url, "://");
            name = name ? name + 3 : url;
            break;
    }
    copy_str_bounded(title, name, MAX_TITLE_LEN);
    if (strlen(name) >= MAX_TITLE_LEN) strcpy(title + MAX_TITLE_LEN - 4, "...");
}

static void update_title_from_url(BrowserState *state) {
    browser_title_from_url(state->title, state->url);
}

void browser_sync_active_tab(BrowserState *state) {
    if (state->active_tab >= state->tab_count) return;
    BrowserTab *tab = &state->tabs[state->active_tab];
    copy_str_bounded(tab->url, state->url, MAX_URL_LEN);
    copy_str_bounded(tab->title, state->title, MAX_TITLE_LEN);
    uint8_t count = state->history_count;
    if (count > MAX_HISTORY) count = MAX_HISTORY;
    tab->history_count = count;
    tab->history_index = (count == 0) ? 0 :
        (state->history_index < count ? state->history_index : (uint8_t)(count - 1));
    tab->scroll_y = state->scroll_y < 0 ? 0 : state->scroll_y;
    tab->selected_link = state->selected_link;
    memset(tab->history, 0, sizeof(tab->history));
    for (uint8_t i = 0; i < count; i++) {
        copy_str_bounded(tab->history[i], state->history[i], MAX_URL_LEN);
    }
}

static void load_active_tab(BrowserState *state) {
    if (state->active_tab >= state->tab_count) return;
    const BrowserTab *tab = &state->tabs[state->active_tab];
    copy_str_bounded(state->url, tab->url, MAX_URL_LEN);
    copy_str_bounded(state->title, tab->title, MAX_TITLE_LEN);
    refresh_page_type(state);
    update_title_from_url(state);
    uint8_t count = tab->history_count;
    if (count > MAX_HISTORY) count = MAX_HISTORY;
    state->history_count = count;
    state->history_index = (count == 0) ? 0 :
        (tab->history_index < count ? tab->history_index : (uint8_t)(count - 1));
    state->scroll_y = tab->scroll_y < 0 ? 0 : tab->scroll_y;
    state->max_scroll_y = 0;
    state->selected_link = tab->selected_link;
    memset(state->history, 0, sizeof(state->history));
    for (uint8_t i = 0; i < count; i++) {
        copy_str_bounded(state->history[i], tab->history[i], MAX_URL_LEN);
    }
    /* Bookmarks may have been removed from another tab. */
    int link_count = browser_get_page_link_count(state);
    if (state->selected_link >= link_count)
        state->selected_link = link_count ? (uint8_t)(link_count - 1) : 0;
    state->needs_redraw = true;
}

static void init_tab_defaults(BrowserTab *tab, const char *initial_url) {
    memset(tab, 0, sizeof(BrowserTab));
    copy_str_bounded(tab->url, initial_url ? initial_url : "home://start", MAX_URL_LEN);
    if (strcmp(tab->url, "home://start") == 0 ||
        strcmp(tab->url, "netce://newtab") == 0 || tab->url[0] == '\0') {
        copy_str_bounded(tab->title, "New Tab", MAX_TITLE_LEN);
    } else {
        copy_str_bounded(tab->title, tab->url, MAX_TITLE_LEN);
    }
    copy_str_bounded(tab->history[0], tab->url, MAX_URL_LEN);
    tab->history_count = 1;
    tab->history_index = 0;
    tab->scroll_y = 0;
    tab->selected_link = 0;
}

static void init_default_bookmarks(BrowserState *state) {
    state->bookmark_count = 3;
    copy_str_bounded(state->bookmarks[0].title, "TI-Planet", MAX_TITLE_LEN);
    copy_str_bounded(state->bookmarks[0].url, "https://tiplanet.org", MAX_URL_LEN);
    copy_str_bounded(state->bookmarks[1].title, "Cemetech", MAX_TITLE_LEN);
    copy_str_bounded(state->bookmarks[1].url, "https://cemetech.net", MAX_URL_LEN);
    copy_str_bounded(state->bookmarks[2].title, "NETCE Help", MAX_TITLE_LEN);
    copy_str_bounded(state->bookmarks[2].url, "about:help", MAX_URL_LEN);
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
    memset(state, 0, sizeof(BrowserState));
    state->focus = FOCUS_VIEWPORT;
    state->alpha_lock = true;
    state->sync_enabled = false;
    state->needs_redraw = true;
    load_theme(state);

    if (browser_load_from_ram(state)) {
        state->sync_enabled = true;
        browser_set_status(state, "Session restored");
        return;
    }

    /* Home is a standalone view. A new installation starts with no tabs. */
    state->home_active = true;
    state->tab_count = 0;
    state->active_tab = 0;
    state->tab_selected = 0;
    state->tab_scroll_row = 0;
    state->url[0] = '\0';
    copy_str_bounded(state->title, "Home", MAX_TITLE_LEN);
    refresh_page_type(state);
    init_default_bookmarks(state);
}

static void autosave(BrowserState *state) {
    if (state->sync_enabled && !browser_save_to_ram(state))
        browser_set_status(state, "Autosave failed: Low RAM");
}

bool browser_new_tab(BrowserState *state, const char *url) {
    if (state->tab_count >= MAX_TABS) {
        browser_set_status(state, "Max 10 tabs open");
        return false;
    }
    if (!state->home_active) browser_sync_active_tab(state);
    uint8_t idx = state->tab_count;
    init_tab_defaults(&state->tabs[idx], url ? url : "home://start");
    state->tab_count++;
    state->home_active = false;
    state->active_tab = idx;
    state->tab_selected = idx;
    load_active_tab(state);
    browser_sync_active_tab(state);
    state->needs_redraw = true;
    autosave(state);
    return true;
}

void browser_switch_tab(BrowserState *state, int index) {
    if (index < 0 || index >= (int)state->tab_count) return;
    if ((uint8_t)index == state->active_tab && !state->home_active) return;
    if (!state->home_active) browser_sync_active_tab(state);
    state->active_tab = (uint8_t)index;
    state->home_active = false;
    state->tab_selected = (uint8_t)index;
    load_active_tab(state);
    autosave(state);
}

void browser_close_tab(BrowserState *state, int index) {
    if (index < 0 || index >= (int)state->tab_count) return;
    /* Preserve the active page before shifting/removing tab records. */
    if (!state->home_active) browser_sync_active_tab(state);

    for (uint8_t i = (uint8_t)index; i + 1 < state->tab_count; i++) {
        state->tabs[i] = state->tabs[i + 1];
    }
    state->tab_count--;

    if (state->tab_count == 0) {
        memset(state->tabs, 0, sizeof(state->tabs));
        state->active_tab = 0;
        state->tab_selected = 0;
        state->tab_scroll_row = 0;
        state->home_active = true;
        state->url[0] = '\0';
        refresh_page_type(state);
        copy_str_bounded(state->title, "Home", MAX_TITLE_LEN);
        memset(state->history, 0, sizeof(state->history));
        state->history_count = 0;
        state->history_index = 0;
        state->scroll_y = 0;
        state->max_scroll_y = 0;
        state->selected_link = 0;
    } else {
        if (state->active_tab >= state->tab_count) {
            state->active_tab = state->tab_count - 1;
        } else if ((uint8_t)index < state->active_tab) {
            state->active_tab--;
        }
        if (state->tab_selected >= state->tab_count) {
            state->tab_selected = state->tab_count - 1;
        }
        /* On Home, loading a tab would put its page and links behind the Home view. */
        if (!state->home_active) load_active_tab(state);
    }

    state->needs_redraw = true;
    browser_set_status(state, "Closed tab");
    autosave(state);
}

void browser_navigate(BrowserState *state, const char *new_url) {
    if (!new_url || new_url[0] == '\0') return;
    if (state->home_active || state->tab_count == 0) {
        browser_new_tab(state, new_url);
        return;
    }
    copy_str_bounded(state->url, new_url, MAX_URL_LEN);
    refresh_page_type(state);

    if (state->history_index + 1 < state->history_count) {
        state->history_count = state->history_index + 1;
    }
    if (strcmp(state->history[state->history_index], state->url) != 0) {
        if (state->history_count < MAX_HISTORY) {
            state->history_index++;
            state->history_count++;
        } else {
            for (uint8_t i = 1; i < MAX_HISTORY; i++) {
                copy_str_bounded(state->history[i - 1], state->history[i], MAX_URL_LEN);
            }
            state->history_index = MAX_HISTORY - 1;
        }
        copy_str_bounded(state->history[state->history_index], state->url, MAX_URL_LEN);
    }

    state->scroll_y = 0;
    state->max_scroll_y = 0;
    state->selected_link = 0;
    update_title_from_url(state);
    browser_sync_active_tab(state);
    state->needs_redraw = true;
    autosave(state);
}

bool browser_can_go_back(const BrowserState *state) {
    return state->history_index > 0;
}

bool browser_can_go_forward(const BrowserState *state) {
    return (state->history_index + 1) < state->history_count;
}

void browser_go_back(BrowserState *state) {
    if (!browser_can_go_back(state)) return;
    state->history_index--;
    copy_str_bounded(state->url, state->history[state->history_index], MAX_URL_LEN);
    refresh_page_type(state);
    state->scroll_y = 0;
    state->max_scroll_y = 0;
    state->selected_link = 0;
    update_title_from_url(state);
    browser_sync_active_tab(state);
    browser_set_status(state, "Back");
    autosave(state);
}

void browser_go_forward(BrowserState *state) {
    if (!browser_can_go_forward(state)) return;
    state->history_index++;
    copy_str_bounded(state->url, state->history[state->history_index], MAX_URL_LEN);
    refresh_page_type(state);
    state->scroll_y = 0;
    state->max_scroll_y = 0;
    state->selected_link = 0;
    update_title_from_url(state);
    browser_sync_active_tab(state);
    browser_set_status(state, "Forward");
    autosave(state);
}

void browser_go_home(BrowserState *state) {
    if (!state->home_active) browser_sync_active_tab(state);
    state->home_active = true;
    state->url[0] = '\0';
    refresh_page_type(state);
    copy_str_bounded(state->title, "Home", MAX_TITLE_LEN);
    memset(state->history, 0, sizeof(state->history));
    state->history_count = 0;
    state->history_index = 0;
    state->scroll_y = 0;
    state->max_scroll_y = 0;
    state->selected_link = 0;
    state->focus = FOCUS_VIEWPORT;
    state->needs_redraw = true;
    browser_set_status(state, "Home");
    autosave(state);
}

void browser_refresh(BrowserState *state) {
    if (state->home_active) {
        browser_set_status(state, "Home");
        return;
    }
    update_title_from_url(state);
    browser_sync_active_tab(state);
    browser_set_status(state, "Reloaded");
}

void browser_clear_tabs(BrowserState *state) {
    /* Keep the tab overview active while leaving no selectable tab behind. */
    state->home_active = true;
    memset(state->tabs, 0, sizeof(state->tabs));
    state->tab_count = 0;
    state->active_tab = 0;
    state->tab_selected = 0;
    state->tab_scroll_row = 0;
    state->url[0] = '\0';
    refresh_page_type(state);
    copy_str_bounded(state->title, "No tabs open", MAX_TITLE_LEN);
    memset(state->history, 0, sizeof(state->history));
    state->history_count = 0;
    state->history_index = 0;
    state->scroll_y = 0;
    state->max_scroll_y = 0;
    state->selected_link = 0;
    state->focus = FOCUS_TABS;
    state->needs_redraw = true;
    browser_set_status(state, "All tabs cleared");
    autosave(state);
}

void browser_set_status(BrowserState *state, const char *msg) {
    if (!msg) return;
    copy_str_bounded(state->status_msg, msg, sizeof(state->status_msg));
    state->status_timer = 45;
    state->needs_redraw = true;
}

bool browser_is_bookmarked(const BrowserState *state, const char *url) {
    for (uint8_t i = 0; i < state->bookmark_count; i++) {
        if (strcmp(state->bookmarks[i].url, url) == 0) {
            return true;
        }
    }
    return false;
}

void browser_remove_bookmark(BrowserState *state, uint8_t index) {
    if (index >= state->bookmark_count) return;
    for (uint8_t i = index; i + 1 < state->bookmark_count; i++) {
        state->bookmarks[i] = state->bookmarks[i + 1];
    }
    state->bookmark_count--;
    if (state->page_type == PAGE_BOOKMARKS && state->selected_link > 0 &&
        state->selected_link >= state->bookmark_count)
        state->selected_link = state->bookmark_count ? state->bookmark_count - 1 : 0;
    browser_set_status(state, "Bookmark removed");
    autosave(state);
}

bool browser_toggle_bookmark(BrowserState *state) {
    for (uint8_t i = 0; i < state->bookmark_count; i++) {
        if (strcmp(state->bookmarks[i].url, state->url) == 0) {
            browser_remove_bookmark(state, i);
            return false;
        }
    }
    if (state->bookmark_count >= MAX_BOOKMARKS) {
        browser_set_status(state, "Max 10 bookmarks saved");
        return false;
    }
    uint8_t idx = state->bookmark_count++;
    copy_str_bounded(state->bookmarks[idx].title, state->title, MAX_TITLE_LEN);
    copy_str_bounded(state->bookmarks[idx].url, state->url, MAX_URL_LEN);
    browser_set_status(state, "Bookmark added");
    autosave(state);
    return true;
}

void browser_scroll_by(BrowserState *state, int delta_y) {
    int16_t prev_y = state->scroll_y;
    int next_y = (int)state->scroll_y + delta_y;
    if (next_y < 0) next_y = 0;
    if (next_y > state->max_scroll_y) next_y = state->max_scroll_y;
    state->scroll_y = (int16_t)next_y;
    if (state->scroll_y != prev_y) {
        browser_sync_active_tab(state);
        state->needs_redraw = true;
    }
}

int browser_get_page_link_count(const BrowserState *state) {
    switch (state->page_type) {
        case PAGE_BOOKMARKS: return (int)state->bookmark_count;
        case PAGE_HISTORY:   return (int)state->history_count;
        case PAGE_TIPLANET:
        case PAGE_CEMETECH:  return 3;
        case PAGE_HELP:      return 2;
        default:             return 0;
    }
}

const char *browser_get_page_link_url(const BrowserState *state, int link_idx) {
    if (link_idx < 0) return NULL;
    switch (state->page_type) {
        case PAGE_BOOKMARKS:
            if (link_idx < (int)state->bookmark_count)
                return state->bookmarks[link_idx].url;
            return NULL;
        case PAGE_HISTORY: {
            int rev = (int)state->history_count - 1 - link_idx;
            if (rev >= 0 && rev < (int)state->history_count)
                return state->history[rev];
            return NULL;
        }
        case PAGE_TIPLANET:
            if (link_idx == 0) return "https://cemetech.net";
            if (link_idx == 1) return "about:help";
            if (link_idx == 2) return "chrome://bookmarks";
            return NULL;
        case PAGE_CEMETECH:
            if (link_idx == 0) return "https://tiplanet.org";
            if (link_idx == 1) return "about:help";
            if (link_idx == 2) return "chrome://history";
            return NULL;
        case PAGE_HELP:
            if (link_idx == 0) return "https://tiplanet.org";
            if (link_idx == 1) return "https://cemetech.net";
            return NULL;
        default:
            return NULL;
    }
}

bool browser_save_to_ram(BrowserState *state) {
    if (!state->home_active) browser_sync_active_tab(state);
    BrowserSaveHeader header;
    memset(&header, 0, sizeof(header));
    header.magic[0] = SAVE_MAGIC_0;
    header.magic[1] = SAVE_MAGIC_1;
    header.magic[2] = SAVE_MAGIC_2;
    header.magic[3] = SAVE_MAGIC_3;
    header.version = SAVE_VERSION;
    header.reserved_theme_mode = state->home_active ? 1 : 0;
    header.desktop_site = false;
    header.tab_count = state->tab_count;
    header.active_tab = state->active_tab;

    /* Write a full copy first, so a failed write leaves the previous save intact. */
    uint8_t handle = ti_Open(TEMP_APPVAR_NAME, "w");
    if (!handle) return false;
    bool ok =
        ti_Write(&header, sizeof(header), 1, handle) == 1 &&
        ti_Write(state->tabs, sizeof(BrowserTab), MAX_TABS, handle) == MAX_TABS &&
        ti_Write(&state->bookmark_count, sizeof(state->bookmark_count), 1, handle) == 1 &&
        ti_Write(state->bookmarks, sizeof(BookmarkItem), MAX_BOOKMARKS, handle) == MAX_BOOKMARKS;
    ti_Close(handle);
    if (!ok) {
        ti_Delete(TEMP_APPVAR_NAME);
        return false;
    }
    ti_Delete(SAVE_APPVAR_NAME);
    return ti_Rename(TEMP_APPVAR_NAME, SAVE_APPVAR_NAME) == 0;
}

static bool is_legacy_home_url(const char *url, const char *title) {
    if (!url) return false;
    return url[0] == '\0' ||
           strcmp(url, "start") == 0 ||
           strcmp(url, "home") == 0 ||
           strcmp(url, "Start") == 0 ||
           strcmp(url, "New Tab") == 0 ||
           (url[0] == '\0' && title && strcmp(title, "Start") == 0);
}

static void migrate_saved_home_tabs(BrowserTab *tabs, uint8_t tab_count) {
    for (uint8_t i = 0; i < tab_count; i++) {
        BrowserTab *tab = &tabs[i];
        if (is_legacy_home_url(tab->url, tab->title)) {
            copy_str_bounded(tab->url, "home://start", MAX_URL_LEN);
            copy_str_bounded(tab->title, "New Tab", MAX_TITLE_LEN);
            tab->scroll_y = 0;
            tab->selected_link = 0;
        }
        uint8_t count = tab->history_count;
        if (count > MAX_HISTORY) count = MAX_HISTORY;
        for (uint8_t j = 0; j < count; j++) {
            if (is_legacy_home_url(tab->history[j], NULL))
                copy_str_bounded(tab->history[j], "home://start", MAX_URL_LEN);
        }
    }
}

static void sanitize_saved_tabs(BrowserTab *tabs, uint8_t tab_count) {
    for (uint8_t i = 0; i < tab_count; i++) {
        BrowserTab *tab = &tabs[i];
        tab->url[MAX_URL_LEN - 1] = '\0';
        tab->title[MAX_TITLE_LEN - 1] = '\0';
        if (tab->url[0] == '\0')
            copy_str_bounded(tab->url, "home://start", MAX_URL_LEN);
        if (tab->title[0] == '\0')
            copy_str_bounded(tab->title, "New Tab", MAX_TITLE_LEN);
        if (tab->history_count > MAX_HISTORY)
            tab->history_count = MAX_HISTORY;
        if (tab->history_count == 0) {
            copy_str_bounded(tab->history[0], tab->url, MAX_URL_LEN);
            tab->history_count = 1;
            tab->history_index = 0;
        } else if (tab->history_index >= tab->history_count) {
            tab->history_index = (uint8_t)(tab->history_count - 1);
        }
        for (uint8_t j = 0; j < MAX_HISTORY; j++)
            tab->history[j][MAX_URL_LEN - 1] = '\0';
        if (tab->scroll_y < 0) tab->scroll_y = 0;
        tab->selected_link = 0;
    }
}

bool browser_load_from_ram(BrowserState *state) {
    /* Recover a save interrupted before its rename. Does nothing if the save exists. */
    ti_Rename(TEMP_APPVAR_NAME, SAVE_APPVAR_NAME);

    uint8_t handle = ti_Open(SAVE_APPVAR_NAME, "r");
    if (!handle) return false;

    BrowserSaveHeader header;
    memset(&header, 0, sizeof(header));
    bool ok = ti_Read(&header, sizeof(header), 1, handle) == 1 &&
              header.magic[0] == SAVE_MAGIC_0 &&
              header.magic[1] == SAVE_MAGIC_1 &&
              header.magic[2] == SAVE_MAGIC_2 &&
              header.magic[3] == SAVE_MAGIC_3 &&
              (header.version == SAVE_VERSION || header.version == SAVE_VERSION_LEGACY) &&
              header.tab_count <= MAX_TABS &&
              (header.tab_count == 0 || header.active_tab < header.tab_count);
    if (ok) {
        ok = ti_Read(state->tabs, sizeof(BrowserTab), MAX_TABS, handle) == MAX_TABS &&
             ti_Read(&state->bookmark_count, sizeof(state->bookmark_count), 1, handle) == 1 &&
             ti_Read(state->bookmarks, sizeof(BookmarkItem), MAX_BOOKMARKS, handle) == MAX_BOOKMARKS;
    }
    ti_Close(handle);
    if (!ok) return false;

    state->tab_count = header.tab_count;
    state->active_tab = state->tab_count ? header.active_tab : 0;
    state->home_active = (header.reserved_theme_mode != 0 || state->tab_count == 0);
    state->tab_selected = state->active_tab;
    state->tab_scroll_row = state->active_tab / 2;

    /* Terminate and bound all saved strings/counts before inspecting them. */
    sanitize_saved_tabs(state->tabs, state->tab_count);

    if (header.version == SAVE_VERSION_LEGACY && state->tab_count == 1 &&
        strcmp(state->tabs[0].url, "home://start") == 0) {
        state->tab_count = 0;
        state->active_tab = 0;
        state->tab_selected = 0;
        state->tab_scroll_row = 0;
        state->home_active = true;
    }

    migrate_saved_home_tabs(state->tabs, state->tab_count);

    if (state->bookmark_count > MAX_BOOKMARKS)
        state->bookmark_count = MAX_BOOKMARKS;
    for (uint8_t i = 0; i < state->bookmark_count; i++) {
        state->bookmarks[i].title[MAX_TITLE_LEN - 1] = '\0';
        state->bookmarks[i].url[MAX_URL_LEN - 1] = '\0';
    }

    if (state->tab_count > 0) {
        load_active_tab(state);
        if (state->home_active) {
            state->url[0] = '\0';
            refresh_page_type(state);
            copy_str_bounded(state->title, "Home", MAX_TITLE_LEN);
            state->history_count = 0;
            state->history_index = 0;
        }
    } else {
        state->home_active = true;
        state->url[0] = '\0';
        refresh_page_type(state);
        copy_str_bounded(state->title, "Home", MAX_TITLE_LEN);
        state->history_count = 0;
        state->history_index = 0;
    }
    return true;
}

bool browser_delete_ram_save(void) {
    ti_Delete(TEMP_APPVAR_NAME);
    uint8_t handle = ti_Open(SAVE_APPVAR_NAME, "r");
    if (!handle) return false;
    ti_Close(handle);
    return (ti_Delete(SAVE_APPVAR_NAME) != 0);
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

void browser_set_sync(BrowserState *state, bool enabled) {
    state->sync_enabled = enabled;
    if (enabled) {
        if (browser_save_to_ram(state)) {
            browser_set_status(state, "Autosave: ON (Saved)");
        } else {
            state->sync_enabled = false;
            browser_set_status(state, "Autosave failed: Low RAM");
        }
    } else {
        if (browser_delete_ram_save()) {
            browser_set_status(state, "Autosave: OFF (Deleted)");
        } else {
            browser_set_status(state, "Autosave: OFF");
        }
    }
}
