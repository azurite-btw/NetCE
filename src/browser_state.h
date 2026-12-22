#ifndef BROWSER_STATE_H
#define BROWSER_STATE_H

#include <stdbool.h>
#include <stdint.h>

#define MAX_URL_LEN      128
#define MAX_TITLE_LEN    32
#define MAX_HISTORY      6
#define MAX_BOOKMARKS    10
#define MAX_TABS         10
#define SAVE_APPVAR_NAME "NETCESV"
#define TEMP_APPVAR_NAME "NETCETMP"
#define SETTINGS_APPVAR_NAME "NETCESET"

typedef enum {
    PAGE_UNKNOWN = 0,
    PAGE_NEW_TAB,
    PAGE_BOOKMARKS,
    PAGE_HISTORY,
    PAGE_TIPLANET,
    PAGE_CEMETECH,
    PAGE_HELP
} BrowserPageType;

typedef enum {
    FOCUS_VIEWPORT = 0,
    FOCUS_OMNIBAR,
    FOCUS_MENU,
    FOCUS_TABS,
    FOCUS_THEMES
} UIFocusMode;

typedef struct {
    char title[MAX_TITLE_LEN];
    char url[MAX_URL_LEN];
} BookmarkItem;

/* Packed: saved to the AppVar as raw bytes, and int16_t alignment varies by toolchain version. */
typedef struct __attribute__((packed)) {
    char url[MAX_URL_LEN];
    char title[MAX_TITLE_LEN];
    char history[MAX_HISTORY][MAX_URL_LEN];
    uint8_t history_count;
    uint8_t history_index;
    int16_t scroll_y;
    uint8_t selected_link;
} BrowserTab;

typedef struct {
    UIFocusMode focus;
    bool needs_redraw;
    bool home_active; /* Home is a separate view, not a tab. */

    /* Active Tab Working Fields */
    char url[MAX_URL_LEN];
    char title[MAX_TITLE_LEN];
    BrowserPageType page_type;

    /* Address Bar Edit Buffer (url changes only on submit) */
    char edit_url[MAX_URL_LEN];
    int16_t cursor_pos;
    uint8_t edit_scroll; /* First visible character. Updated when drawn, because it depends on text width. */
    bool alpha_lock;

    /* Active Tab Navigation History */
    char history[MAX_HISTORY][MAX_URL_LEN];
    uint8_t history_count;
    uint8_t history_index;

    /* Viewport Scroll & Link Selection */
    int16_t scroll_y;
    int16_t max_scroll_y;
    uint8_t selected_link;

    /* Multi-Tab State (Up to 10 Tabs) */
    BrowserTab tabs[MAX_TABS];
    uint8_t tab_count;
    uint8_t active_tab;
    uint8_t tab_selected;
    uint8_t tab_scroll_row;

    /* Universal Categorized Menu State */
    uint8_t menu_selected;
    bool sync_enabled;

    /* Theme selector: theme is on screen, saved_theme is what CLEAR returns to. */
    uint8_t theme;
    uint8_t saved_theme;

    /* Bookmarks */
    BookmarkItem bookmarks[MAX_BOOKMARKS];
    uint8_t bookmark_count;

    /* Transient Status Toast */
    char status_msg[40];
    uint8_t status_timer;
} BrowserState;

BrowserPageType browser_page_type(const char *url);
void browser_title_from_url(char *title, const char *url); /* title holds MAX_TITLE_LEN bytes */

void browser_state_init(BrowserState *state);
void browser_sync_active_tab(BrowserState *state);
bool browser_new_tab(BrowserState *state, const char *url);
void browser_switch_tab(BrowserState *state, int index);
void browser_close_tab(BrowserState *state, int index);

void browser_navigate(BrowserState *state, const char *new_url);
bool browser_can_go_back(const BrowserState *state);
bool browser_can_go_forward(const BrowserState *state);
void browser_go_back(BrowserState *state);
void browser_go_forward(BrowserState *state);
void browser_go_home(BrowserState *state);
void browser_refresh(BrowserState *state);
void browser_clear_tabs(BrowserState *state);
void browser_set_status(BrowserState *state, const char *msg);

bool browser_is_bookmarked(const BrowserState *state, const char *url);
bool browser_toggle_bookmark(BrowserState *state);
void browser_remove_bookmark(BrowserState *state, uint8_t index);

void browser_scroll_by(BrowserState *state, int delta_y);
int browser_get_page_link_count(const BrowserState *state);
const char *browser_get_page_link_url(const BrowserState *state, int link_idx);

/* TI-OS RAM Sync (fileioc AppVar) */
bool browser_save_to_ram(BrowserState *state);
bool browser_load_from_ram(BrowserState *state);
bool browser_delete_ram_save(void);
void browser_set_sync(BrowserState *state, bool enabled);
void browser_save_theme(BrowserState *state); /* Kept apart from the session, so it works with autosave off. */

#endif /* BROWSER_STATE_H */