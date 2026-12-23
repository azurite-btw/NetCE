#ifndef BROWSER_STATE_H
#define BROWSER_STATE_H

#include <stdbool.h>
#include <stdint.h>
#include "page.h"

#define MAX_URL_LEN      128
#define MAX_TITLE_LEN    32
#define MAX_HISTORY      6
#define MAX_BOOKMARKS    10
#define MAX_TABS         10
#define CURSOR_BLINK     32 /* A power of 2. */
#define SAVE_APPVAR_NAME "NETCESV"
#define TEMP_APPVAR_NAME "NETCETMP"
#define SETTINGS_APPVAR_NAME "NETCESET"

/* Packed enums take one byte instead of three, which makes the code smaller. */
typedef enum __attribute__((packed)) {
    PAGE_UNKNOWN = 0,
    PAGE_NEW_TAB,
    PAGE_BOOKMARKS,
    PAGE_HISTORY,
    PAGE_TIPLANET,
    PAGE_CEMETECH,
    PAGE_HELP,
    PAGE_WEB /* A real page. Never returned by browser_page_type(). */
} BrowserPageType;

typedef enum __attribute__((packed)) {
    FOCUS_VIEWPORT = 0,
    FOCUS_OMNIBAR,
    FOCUS_MENU,
    FOCUS_TABS,
    FOCUS_THEMES,
    FOCUS_FIELD,  /* Typing in the selected field of a web page */
    FOCUS_OPTIONS, /* Choosing in the selected list of a web page */
    FOCUS_CLOSE,  /* Asking whether to close NetCE */
    FOCUS_FIND,   /* Finding text on a web page */
    FOCUS_IMAGE   /* The large view of an image of a web page, or of the page itself */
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
    const char *label;
    const char *url;
} PageLink;

typedef struct {
    UIFocusMode focus;
    bool needs_redraw; /* The header, the open menu or the selected link changed. */
    bool page_changed; /* Anything else changed too. Set with browser_redraw_page(). */
    bool page_moved;   /* With page_changed: only by scrolling or selecting a link. Set with browser_move_page(). */

    BrowserTab *tab; /* What is on screen: the active tab, or an empty one on Home. */
    BrowserPageType page_type;
    int16_t max_scroll_y; /* Set when drawn. */
    bool fast_scroll; /* On web pages, UP and DOWN scroll half a screen and don't stop at links. */
    uint8_t scroll_timer; /* Not 0 just after scrolling: the scroll bar is lit and the header shows the position. */

    BrowserTab *tabs[MAX_TABS]; /* On the heap. In the program, 10 tabs would need 9 KB of RAM at launch. */
    bool home_active; /* Home is a separate view, not one of the tabs. */
    uint8_t tab_count;
    uint8_t active_tab;
    uint8_t tab_selected; /* In the tab overview */
    uint8_t tab_scroll_row;

    /* Text of the address bar or the field. The page's URL changes only on submit, but the field after each key. */
    char edit_url[MAX_URL_LEN];
    uint8_t cursor_pos;
    uint8_t edit_scroll; /* First visible character. Updated when drawn, because it depends on text width. */
    bool alpha_lock; /* Letters. ALPHA switches to digits and symbols for one character. */
    uint8_t blink_time; /* Loop passes since the last key. The cursor is hidden while the CURSOR_BLINK bit is set. */

    char find_text[32]; /* The last one, for the next time. */
    bool find_done;     /* match belongs to the text. */
    PageMatch match;

    uint8_t menu_selected;
    bool stay_selected; /* In the question whether to close NetCE. Otherwise "Close" is. */
    bool sync_enabled;

    /* Theme selector: theme is on screen, saved_theme is what CLEAR returns to. */
    uint8_t theme;
    uint8_t saved_theme;

    BookmarkItem bookmarks[MAX_BOOKMARKS];
    uint8_t bookmark_count;

    int16_t loading_w;      /* Width of the loading line. 0 when hidden. */
    int16_t loading_target; /* Where it stops. SCREEN_WIDTH when loading is complete. */

    const char *status_msg; /* Not copied, so it must stay valid. */
    uint8_t status_timer;
} BrowserState;

BrowserPageType browser_page_type(const char *url);
void browser_title_from_url(char *title, const char *url); /* title holds MAX_TITLE_LEN bytes */
int browser_scroll_percent(const BrowserState *state);
char *browser_append_number(char *out, int n);             /* Returns the new end of the text. */

void browser_state_init(BrowserState *state);
void browser_redraw_page(BrowserState *state);
void browser_move_page(BrowserState *state); /* The same after only scrolling or selecting a link. Faster on web pages. */
void browser_set_title(BrowserTab *tab, const char *title);
void browser_set_status(BrowserState *state, const char *msg);

bool browser_new_tab(BrowserState *state, const char *url);
void browser_switch_tab(BrowserState *state, int index);
void browser_close_tab(BrowserState *state, int index);
void browser_clear_tabs(BrowserState *state);

void browser_navigate(BrowserState *state, const char *url);
bool browser_can_go_back(const BrowserState *state);
bool browser_can_go_forward(const BrowserState *state);
void browser_go_back(BrowserState *state);
void browser_go_forward(BrowserState *state);
void browser_go_home(BrowserState *state);

bool browser_is_bookmarked(const BrowserState *state, const char *url);
void browser_toggle_bookmark(BrowserState *state);
void browser_remove_bookmark(BrowserState *state, int index);

/* Links of the built-in pages. Bookmarks and History list their own entries instead. */
const PageLink *browser_fixed_links(BrowserPageType type, int *count);
int browser_links_top(BrowserPageType type); /* Where their rows start on a built-in page. */
int browser_link_count(const BrowserState *state);
const char *browser_link_url(const BrowserState *state, int index);

bool browser_save(const BrowserState *state);
bool browser_delete_save(void);
void browser_set_sync(BrowserState *state, bool enabled);
void browser_save_theme(BrowserState *state); /* Kept apart from the session, so it works with autosave off. */

#endif
