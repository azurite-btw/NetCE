/* PC test for browser_state.c, input.c and themes.c. See "Test" in DEVELOPING.md for the command. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fileioc.h>
#include <graphx.h>
#include <keypadc.h>
#include "browser_state.h"
#include "config.h"
#include "themes.h"
#include "input.h"
#include "font.h"
#include "page.h"
#include "web.h"

/* In-memory AppVars. A handle is the slot index plus one. */
typedef struct {
    bool exists;
    size_t len, pos;
    uint8_t data[16384];
} AppVar;
static AppVar vars[3]; /* 0: save, 1: temporary copy, 2: settings */
static size_t space = sizeof(vars[0].data); /* Lower this to make writes fail. */
static int save_count;

static AppVar *find(const char *name) {
    if (strcmp(name, SAVE_APPVAR_NAME) == 0) return &vars[0];
    if (strcmp(name, SETTINGS_APPVAR_NAME) == 0) return &vars[2];
    assert(strcmp(name, TEMP_APPVAR_NAME) == 0);
    return &vars[1];
}
uint8_t ti_Open(const char *name, const char *mode) {
    AppVar *v = find(name);
    if (mode[0] == 'w') {
        save_count++;
        v->exists = true;
        v->len = 0;
    }
    v->pos = 0;
    return v->exists ? (uint8_t)(v - vars + 1) : 0;
}
int ti_Close(uint8_t handle) { return handle; }
size_t ti_Write(const void *data, size_t size, size_t count, uint8_t handle) {
    AppVar *v = &vars[handle - 1];
    if (v->pos + size * count > space) return 0;
    memcpy(v->data + v->pos, data, size * count);
    v->len = v->pos += size * count;
    return count;
}
size_t ti_Read(void *data, size_t size, size_t count, uint8_t handle) {
    AppVar *v = &vars[handle - 1];
    size_t avail = (v->len - v->pos) / size;
    if (count > avail) count = avail;
    memcpy(data, v->data + v->pos, size * count);
    v->pos += size * count;
    return count;
}
int ti_Delete(const char *name) {
    AppVar *v = find(name);
    bool existed = v->exists;
    v->exists = false;
    return existed;
}
uint8_t ti_Rename(const char *old_name, const char *new_name) {
    AppVar *from = find(old_name), *to = find(new_name);
    if (to->exists) return 1;
    if (!from->exists) return 2;
    *to = *from;
    from->exists = false;
    return 0;
}

int images_add(int w, int h) { (void)w; (void)h; return -1; }
void images_place(int image, int line, int x) { (void)image; (void)line; (void)x; }
/* Three images, 300 pixels apart. */
static int picture = -1, pictures;
int images_selected(void) { return picture; }
void images_select(int image) { picture = image; }
int images_next(int scroll_y) { (void)scroll_y; return pictures ? (picture + 1) % pictures : -1; }
int images_middle(int image) { return image * 300 - 50; }
int images_count(void) { return pictures; }

static BrowserState s;

/* test_web.c tests the real ones. */
static bool with_web, loading;
static int reloads, web_stops, shows;
bool web_available(void) { return with_web; }
void web_show(BrowserState *state) { (void)state; shows++; }
void web_reload(BrowserState *state) { (void)state; reloads++; }
static const char *moved = "";
void web_open_view(BrowserState *state) { state->focus = FOCUS_IMAGE; }
void web_move_view(BrowserState *state, const char *where) { (void)state; moved = where; }
void web_open_image(BrowserState *state) { state->focus = FOCUS_IMAGE; }
static int submits, submitted;
void web_submit(BrowserState *state, int link) { (void)state; submits++; submitted = link; }
static int holds;
void web_hold(BrowserState *s) { (void)s; holds++; }
static bool held;
bool web_held(void) { return held; }
bool web_stop(BrowserState *state) {
    (void)state;
    web_stops += loading;
    return loading && !(loading = false);
}
bool web_loading(void) { return loading; }
int font_char_width(char c, bool bold) { (void)c; return 6 + bold; }

static void restart(void) {
    for (int i = 0; i < MAX_TABS; i++) free(s.tabs[i]); /* On the calculator, they end with the program. */
    browser_state_init(&s);
}

static void fresh(void) {
    vars[0].exists = vars[1].exists = vars[2].exists = false;
    restart();
}

static void test_navigation(void) {
    fresh();
    assert(s.home_active && s.tab_count == 0 && s.bookmark_count == 3);

    browser_navigate(&s, "https://tiplanet.org");
    assert(!s.home_active && s.tab_count == 1 && s.page_type == PAGE_TIPLANET);
    browser_navigate(&s, "about:help");
    browser_go_back(&s);
    assert(s.page_type == PAGE_TIPLANET && browser_can_go_forward(&s));
    browser_navigate(&s, "https://cemetech.net");
    assert(!browser_can_go_forward(&s) && s.tab->history_count == 2);

    char url[] = "page0";
    for (int i = 0; i < 9; i++) {
        url[4] = (char)('0' + i);
        browser_navigate(&s, url);
    }
    assert(s.tab->history_count == MAX_HISTORY);
    assert(strcmp(s.tab->history[0], "page3") == 0);
    assert(strcmp(s.tab->history[MAX_HISTORY - 1], "page8") == 0);
}

static void test_tabs(void) {
    fresh();
    char url[] = "tab0";
    for (int i = 0; i < MAX_TABS; i++) {
        url[3] = (char)('0' + i);
        assert(browser_new_tab(&s, url));
    }
    assert(!browser_new_tab(&s, "extra") && s.tab_count == MAX_TABS);

    browser_switch_tab(&s, 5);
    browser_close_tab(&s, 2);
    assert(s.active_tab == 4 && strcmp(s.tab->url, "tab5") == 0);
    browser_close_tab(&s, 4);
    assert(s.active_tab == 4 && strcmp(s.tab->url, "tab6") == 0);
    while (s.tab_count) browser_close_tab(&s, 0);
    assert(s.home_active);

    /* Closing another tab must not show the page again, which would load it if it was stopped. */
    browser_new_tab(&s, "a");
    browser_new_tab(&s, "b");
    int before = shows;
    browser_close_tab(&s, 0);
    assert(shows == before && s.active_tab == 0 && s.tab == s.tabs[0] && strcmp(s.tab->url, "b") == 0);
    browser_close_tab(&s, 0);
    assert(shows == before + 1 && s.home_active);

    /* Closing a tab from Home must not load another tab's links behind Home. */
    browser_new_tab(&s, "https://tiplanet.org");
    browser_new_tab(&s, "about:help");
    browser_go_home(&s);
    browser_close_tab(&s, 1);
    assert(s.home_active && s.tab_count == 1 && s.tab->url[0] == '\0');
    assert(browser_link_count(&s) == 0);
}

static void test_bookmarks(void) {
    fresh();
    browser_navigate(&s, "example");
    browser_toggle_bookmark(&s);
    assert(browser_is_bookmarked(&s, "example"));
    browser_toggle_bookmark(&s);
    assert(!browser_is_bookmarked(&s, "example"));
    char url[] = "mark0";
    for (int i = 0; i < 9; i++) {
        url[4] = (char)('0' + i);
        browser_navigate(&s, url);
        browser_toggle_bookmark(&s);
    }
    assert(s.bookmark_count == MAX_BOOKMARKS);
    assert(!browser_is_bookmarked(&s, s.tab->url));
    assert(strstr(s.status_msg, "Max 10 bookmarks"));
}

static void test_save(void) {
    fresh();
    browser_navigate(&s, "https://tiplanet.org");
    browser_new_tab(&s, "about:help");
    browser_set_sync(&s, true);
    /* Header, 2 tabs, bookmark count, 3 bookmarks. */
    assert(vars[0].exists && vars[0].len == 9 + 2 * 933 + 1 + 3 * 160 && !vars[1].exists);

    restart();
    assert(s.sync_enabled && s.tab_count == 2 && s.active_tab == 1);
    assert(s.page_type == PAGE_HELP);

    save_count = 0;
    browser_new_tab(&s, "x");
    assert(save_count == 1);

    /* Out of space at every stage: the previous save must survive. */
    static const size_t limits[] = { 0, 9, 2000, 2808, 2809, 3288 };
    for (size_t i = 0; i < sizeof(limits) / sizeof(limits[0]); i++) {
        space = limits[i];
        browser_navigate(&s, i % 2 ? "y" : "w");
        assert(strstr(s.status_msg, "Autosave failed") && !vars[1].exists);
        space = sizeof(vars[0].data);
        restart();
        assert(s.sync_enabled && s.tab_count == 3 && strcmp(s.tab->url, "x") == 0);
    }

    /* Interrupted between delete and rename: only the temporary copy is left. */
    vars[1] = vars[0];
    vars[0].exists = false;
    int before = holds;
    restart();
    assert(s.tab_count == 3 && vars[0].exists && !vars[1].exists);
    assert(holds == before + 1); /* A restored web page asks first. */

    /* Interrupted while writing: the partial copy must be ignored. */
    vars[1] = vars[0];
    vars[1].len = 100;
    restart();
    assert(s.tab_count == 3);
    browser_set_sync(&s, false);
    assert(!vars[0].exists && !vars[1].exists);

    browser_set_sync(&s, true);
    vars[0].len--; /* A truncated save must be rejected. */
    restart();
    assert(!s.sync_enabled && s.home_active && s.tab_count == 0 && s.bookmark_count == 3);

    vars[0].len++;
    /* Numbers and texts that are too large must not lead out of the arrays. */
    static AppVar good;
    good = vars[0];
    BrowserTab damaged;
    memcpy(&damaged, vars[0].data + 9, sizeof(damaged));
    memset(damaged.url, 'x', sizeof(damaged.url));
    damaged.history_count = 200;
    damaged.history_index = 100;
    memcpy(vars[0].data + 9, &damaged, sizeof(damaged));
    restart();
    assert(s.tab_count == 3 && strlen(s.tabs[0]->url) == MAX_URL_LEN - 1);
    assert(s.tabs[0]->history_count == MAX_HISTORY && s.tabs[0]->history_index == MAX_HISTORY - 1);
    vars[0] = good;
    vars[0].data[9 + 3 * sizeof(BrowserTab)] = MAX_BOOKMARKS + 1;
    vars[0].len += 8 * sizeof(BookmarkItem); /* As many as it says. */
    restart();
    assert(!s.sync_enabled && s.tab_count == 0 && s.bookmark_count == 3);
    vars[0] = good;

    vars[0].data[0] = 'X'; /* So must a bad magic. */
    restart();
    assert(!s.sync_enabled && s.tab_count == 0);
}

/* Version 7 always holds all 10 tab and bookmark slots. */
static void test_old_save(void) {
    fresh();
    browser_navigate(&s, "https://tiplanet.org");
    browser_new_tab(&s, "about:help");
    browser_navigate(&s, "page");
    browser_toggle_bookmark(&s);
    static const uint8_t header[9] = { 'N', 'C', 'E', '6', 7, 0, 0, 2, 1 };
    uint8_t handle = ti_Open(SAVE_APPVAR_NAME, "w");
    ti_Write(header, sizeof(header), 1, handle);
    static const BrowserTab unused;
    for (int i = 0; i < MAX_TABS; i++) ti_Write(s.tabs[i] ? s.tabs[i] : &unused, sizeof(BrowserTab), 1, handle);
    ti_Write(&s.bookmark_count, 1, 1, handle);
    ti_Write(s.bookmarks, sizeof(s.bookmarks), 1, handle);
    assert(vars[0].len == 10940);

    restart();
    assert(s.sync_enabled && s.tab_count == 2 && s.active_tab == 1 && strcmp(s.tab->url, "page") == 0);
    assert(browser_can_go_back(&s) && s.bookmark_count == 4 && browser_is_bookmarked(&s, "page"));
}

static void test_empty_save(void) {
    fresh();
    while (s.bookmark_count) browser_remove_bookmark(&s, 0);
    browser_set_sync(&s, true);
    assert(vars[0].len == 10);
    restart();
    assert(s.sync_enabled && s.home_active && s.tab_count == 0 && s.bookmark_count == 0);
}

uint8_t kb_Data[8];
void kb_Scan(void) {}

static bool quit;
static void frames(int n) {
    while (n--) quit = !input_update(&s);
}
static void hold(uint8_t group, uint8_t mask, int n) {
    kb_Data[group] |= mask;
    frames(n);
    kb_Data[group] &= (uint8_t)~mask;
    frames(1);
}
static void press(uint8_t group, uint8_t mask) { hold(group, mask, 1); }

static void test_typing(void) {
    fresh();
    press(7, kb_Up);
    press(2, kb_Math);
    press(4, kb_DecPnt);
    press(3, kb_Apps);
    assert(strcmp(s.edit_url, "a.b") == 0 && s.tab->url[0] == '\0');
    press(2, kb_Alpha);
    assert(!s.alpha_lock);
    press(4, kb_DecPnt); /* ALPHA counts for one character. */
    assert(s.alpha_lock);
    press(6, kb_Div);
    assert(strcmp(s.edit_url, "a.b:m") == 0);
    press(1, kb_Del);
    press(2, kb_Alpha);
    press(7, kb_Left);
    press(7, kb_Right); /* Moving the cursor doesn't use it up, but a second press does. */
    assert(!s.alpha_lock);
    press(6, kb_Div);
    assert(strcmp(s.edit_url, "a.b:/") == 0);
    press(2, kb_Alpha);
    press(2, kb_Alpha);
    assert(s.alpha_lock);
    press(2, kb_Alpha);
    kb_Data[4] = kb_2; /* The next key while the digit is still held. */
    frames(1);
    kb_Data[5] = kb_Tan;
    frames(1);
    kb_Data[4] = kb_Data[5] = 0;
    frames(1);
    assert(strlen(s.edit_url) == 7 && s.edit_url[5] == '2' && s.edit_url[6] == 'g');
    press(1, kb_Del);
    press(1, kb_Del);

    press(2, kb_Alpha);
    press(3, kb_1);
    hold(1, kb_Del, 20); /* A normal press deletes once. */
    assert(strcmp(s.edit_url, "a.b:/") == 0);
    hold(1, kb_Del, 100);
    assert(s.edit_url[0] == '\0');

    press(2, kb_Alpha);
    hold(3, kb_1, 20);
    assert(strcmp(s.edit_url, "1") == 0);
    press(2, kb_Alpha);
    hold(3, kb_1, 60); /* A held digit repeats. */
    assert(strlen(s.edit_url) > 5 && strspn(s.edit_url, "1") == strlen(s.edit_url));
    press(2, kb_Alpha);
    hold(3, kb_1, 1000); /* Stops at the length limit. */
    assert(strlen(s.edit_url) == MAX_URL_LEN - 1);
    hold(6, kb_Clear, 200); /* Must not go on to cancel, then quit. */
    assert(s.edit_url[0] == '\0' && s.focus == FOCUS_OMNIBAR && !quit);

    /* Fast typing with overlapping presses. */
    for (int i = 0; i < 10; i++) {
        kb_Data[3] = kb_1;
        frames(6);
        kb_Data[4] = kb_2;
        frames(6);
        kb_Data[3] = 0;
        frames(6);
        kb_Data[3] = kb_1;
        kb_Data[4] = 0;
    }
    kb_Data[3] = 0;
    frames(1);
    assert(strcmp(s.edit_url, "yzyzyzyzyzyzyzyzyzyz") == 0);
}

static void test_scroll_repeat(void) {
    fresh();
    browser_navigate(&s, "page");
    s.max_scroll_y = 240;
    hold(7, kb_Down, 100);
    assert(s.tab->scroll_y == 240);
    hold(7, kb_Up, 100); /* Stops at the top instead of opening the address bar. */
    assert(s.tab->scroll_y == 0 && s.focus == FOCUS_VIEWPORT);
    press(7, kb_Up);
    assert(s.focus == FOCUS_OMNIBAR);
}

static void test_link_selection(void) {
    fresh();
    browser_navigate(&s, "https://tiplanet.org");
    press(7, kb_Down);
    press(7, kb_Down);
    press(7, kb_Down);
    assert(s.tab->selected_link == 2);
    press(7, kb_Up);
    press(6, kb_Enter);
    assert(s.page_type == PAGE_HELP);
    press(7, kb_Down);
    hold(7, kb_Up, 100); /* Stops on the first link. */
    assert(s.tab->selected_link == 0 && s.focus == FOCUS_VIEWPORT);
    press(7, kb_Up);
    assert(s.focus == FOCUS_OMNIBAR);

    /* A selection past the end of a shortened list is corrected. */
    fresh();
    browser_navigate(&s, "chrome://bookmarks");
    press(7, kb_Down);
    press(7, kb_Down);
    browser_new_tab(&s, "https://tiplanet.org");
    browser_toggle_bookmark(&s);
    browser_switch_tab(&s, 0);
    assert(s.bookmark_count == 2 && s.tab->selected_link == 1);
}

/* Greyed-out buttons must not show a message or change anything. */
static void test_disabled_buttons(void) {
    static const uint8_t keys[] = { kb_Yequ, kb_Window, kb_Zoom, kb_Graph };
    fresh();
    for (int i = 0; i < 4; i++) press(1, keys[i]);
    assert(s.home_active && s.tab_count == 0 && s.status_timer == 0);

    press(1, kb_Trace);
    press(1, kb_Yequ);
    press(1, kb_Window);
    press(1, kb_Window);
    assert(s.focus == FOCUS_TABS && s.status_timer == 0);

    for (int i = 0; i < MAX_TABS + 1; i++) press(1, kb_Graph);
    assert(s.tab_count == MAX_TABS && s.status_timer == 0);
}

/* A message must not hide the address while it is edited. */
static void test_message_while_editing(void) {
    fresh();
    browser_navigate(&s, "about:help");
    press(1, kb_Window);
    assert(s.status_timer > 0);
    press(3, kb_GraphVar);
    assert(s.focus == FOCUS_OMNIBAR && s.status_timer == 0);
}

static void test_scroll_to_link(void) {
    fresh();
    browser_navigate(&s, "chrome://bookmarks");
    s.bookmark_count = MAX_BOOKMARKS;
    s.max_scroll_y = 112;
    for (int i = 1; i < MAX_BOOKMARKS; i++) press(7, kb_Down);
    assert(s.tab->scroll_y == 108); /* 4 px below the last row. */
    for (int i = 1; i < 6; i++) press(7, kb_Up);
    assert(s.tab->selected_link == 4 && s.tab->scroll_y == 108);
    press(7, kb_Up);
    assert(s.tab->scroll_y == 24 + 3 * 28 - 4); /* 4 px above the row. */
    for (int i = 0; i < 3; i++) press(7, kb_Up);
    assert(s.tab->selected_link == 0 && s.tab->scroll_y == 0); /* The heading is visible. */
}

static void test_close_all_confirmation(void) {
    fresh();
    for (int i = 0; i < 5; i++) browser_new_tab(&s, "page");
    press(1, kb_Trace);
    hold(1, kb_Window, 100); /* Holding is one press. */
    assert(s.tab_count == 5);
    press(7, kb_Left); /* Another key cancels. */
    press(1, kb_Window);
    assert(s.tab_count == 5);
    frames(200); /* So does waiting. */
    press(1, kb_Window);
    assert(s.tab_count == 5);
    press(1, kb_Window);
    assert(s.tab_count == 0 && s.focus == FOCUS_TABS);

    browser_new_tab(&s, "a");
    browser_new_tab(&s, "b");
    hold(1, kb_Del, 100); /* DEL must not repeat here. */
    assert(s.tab_count == 1);
}

static void test_tab_overview(void) {
    fresh();
    for (int i = 0; i < 7; i++) browser_new_tab(&s, "page");
    press(1, kb_Trace);
    assert(s.tab_scroll_row == 2);
    press(1, kb_Yequ);
    assert(s.tab_count == 6 && s.tab_selected == 5 && s.tab_scroll_row == 1);
    press(1, kb_Yequ);
    assert(s.tab_selected == 4 && s.tab_scroll_row == 1);
    press(1, kb_Yequ);
    assert(s.tab_count == 4 && s.tab_scroll_row == 0); /* All of them fit. */

    press(7, kb_Up);
    press(1, kb_Mode); /* The menu is for the selected tab. */
    assert(s.focus == FOCUS_MENU && s.active_tab == 1);
}

static void test_remove_bookmark_key(void) {
    fresh();
    browser_navigate(&s, "chrome://bookmarks");
    press(7, kb_Down);
    press(7, kb_Down);
    hold(1, kb_Del, 100);
    assert(s.bookmark_count == 2 && s.tab->selected_link == 1);
    assert(strcmp(s.bookmarks[1].title, "Cemetech") == 0);
    press(1, kb_Del);
    press(1, kb_Del);
    press(1, kb_Del);
    assert(s.bookmark_count == 0 && s.tab->selected_link == 0);
}

static void test_idle_exit(void) {
    fresh();
    press(7, kb_Up);
    press(7, kb_Down);
    frames(16800); /* 5 minutes is 18750 frames; the warning starts at 16875. */
    assert(s.status_timer == 0 && !quit);
    frames(200);
    assert(strstr(s.status_msg, "Idle: closing in") && s.status_timer > 0);
    kb_Data[6] = kb_Clear; /* Only dismisses the warning; must not quit. */
    frames(1);
    assert(!quit && s.status_timer == 0);
    kb_Data[6] = 0;
    frames(18740);
    assert(!quit);
    frames(10);
    assert(quit);

    press(6, kb_Clear); /* Dismisses the warning. */
    press(6, kb_Clear);
    frames(18740);
    assert(s.focus == FOCUS_CLOSE && !quit && s.status_timer > 0);
    frames(10); /* Closes by itself while asking. */
    assert(quit);
}

static void test_close_question(void) {
    fresh();
    hold(6, kb_Clear, 200); /* Holding is one press: it opens the question and does not cancel it. */
    assert(s.focus == FOCUS_CLOSE && !quit);
    static const uint8_t other_keys[][2] = { { 1, kb_Mode }, { 1, kb_Trace }, { 3, kb_GraphVar }, { 7, kb_Down } };
    for (int i = 0; i < 4; i++) press(other_keys[i][0], other_keys[i][1]);
    assert(s.focus == FOCUS_CLOSE && !quit);
    s.page_changed = false;
    press(6, kb_Clear);
    assert(s.focus == FOCUS_VIEWPORT && s.page_changed && !s.page_moved && !quit);

    press(6, kb_Clear);
    press(7, kb_Left);
    assert(s.stay_selected && s.needs_redraw);
    press(6, kb_Enter);
    assert(s.focus == FOCUS_VIEWPORT && !quit);

    press(6, kb_Clear); /* Starts at "Close" again. */
    assert(!s.stay_selected);
    press(7, kb_Left);
    press(7, kb_Right);
    assert(s.focus == FOCUS_CLOSE && !s.stay_selected);
    press(6, kb_Clear);

    press(6, kb_Clear);
    kb_Data[6] = kb_Clear | kb_Enter; /* Together, the safe one counts. */
    frames(1);
    assert(s.focus == FOCUS_VIEWPORT && !quit);
    kb_Data[6] = 0;
    frames(1);

    press(6, kb_Clear);
    kb_Data[6] = kb_Enter;
    frames(1);
    assert(quit);
    kb_Data[6] = 0;
}

static void test_image_keys(void) {
    fresh();
    with_web = true;
    browser_navigate(&s, "https://a.com/");
    s.max_scroll_y = 500;
    press(1, kb_2nd); /* The page has no images. */
    assert(picture == -1 && s.focus == FOCUS_VIEWPORT);
    pictures = 3;
    press(1, kb_2nd);
    assert(picture == 0 && s.tab->scroll_y == 0 && s.page_changed && !s.page_moved);
    press(1, kb_2nd);
    assert(picture == 1 && s.tab->scroll_y == 250);
    press(6, kb_Enter);
    assert(s.focus == FOCUS_IMAGE);
    press(1, kb_Mode);
    press(1, kb_Zoom);
    press(7, kb_Down);
    assert(s.focus == FOCUS_IMAGE && !s.home_active);
    press(1, kb_2nd);
    assert(strcmp(moved, "in") == 0 && picture == 1);
    press(2, kb_Alpha);
    assert(strcmp(moved, "out") == 0 && !s.fast_scroll);
    press(1, kb_Yequ);
    assert(s.focus == FOCUS_VIEWPORT && picture == 1 && s.tab->scroll_y == 250 && s.page_type == PAGE_WEB && s.page_changed);
    press(6, kb_Enter);
    press(6, kb_Clear);
    assert(s.focus == FOCUS_VIEWPORT && picture == 1 && !quit);
    press(6, kb_Clear); /* Selects none, and does not ask whether to close. */
    assert(s.focus == FOCUS_VIEWPORT && picture == -1);
    press(1, kb_2nd);
    press(1, kb_2nd);
    press(1, kb_2nd);
    press(1, kb_2nd); /* After the last one, the first. */
    assert(picture == 0 && s.tab->scroll_y == 0);
    s.page_changed = false;
    press(7, kb_Down); /* Also scrolls. */
    assert(picture == -1 && s.tab->scroll_y == 3 * PAGE_LINE_H && !s.page_moved);
    pictures = 0;
    with_web = false;
}

static void test_long_title(void) {
    fresh();
    browser_navigate(&s, "https://0123456789012345678901234567890"); /* 31 characters fit. */
    assert(strcmp(s.tab->title, "0123456789012345678901234567890") == 0);
    browser_navigate(&s, "https://01234567890123456789012345678901");
    assert(strcmp(s.tab->title, "0123456789012345678901234567...") == 0);
}

static void test_theme_selector(void) {
    fresh();
    assert(s.theme == 0);
    press(1, kb_Mode);
    press(7, kb_Down);
    press(6, kb_Enter);
    assert(s.focus == FOCUS_THEMES);
    press(7, kb_Up);
    assert(s.theme == THEME_COUNT - 1);
    press(1, kb_Trace); /* Must not leave the selector. */
    assert(s.focus == FOCUS_THEMES);
    press(6, kb_Clear);
    assert(s.theme == 0 && s.focus == FOCUS_VIEWPORT && !quit && !vars[2].exists);

    press(1, kb_Mode);
    press(6, kb_Enter);
    press(7, kb_Down);
    press(7, kb_Down);
    press(6, kb_Enter);
    assert(s.theme == 2 && s.focus == FOCUS_VIEWPORT);
    browser_delete_save(); /* What quitting with autosave off does. */
    restart();
    assert(s.theme == 2 && s.saved_theme == 2 && !s.sync_enabled);

    vars[2].data[1] = THEME_COUNT; /* Unknown theme, e.g. from a newer version. */
    restart();
    assert(s.theme == 0);

    s.theme = 3;
    space = 1;
    browser_save_theme(&s);
    space = sizeof(vars[0].data);
    assert(s.theme == 3 && !vars[2].exists && strstr(s.status_msg, "Low RAM"));

    /* The menu has one item less on Home; its last item is History in both. */
    for (int home = 0; home < 2; home++) {
        fresh();
        if (!home) browser_navigate(&s, "about:help");
        press(1, kb_Mode);
        press(7, kb_Up);
        press(6, kb_Enter);
        assert(s.page_type == PAGE_HISTORY && s.focus == FOCUS_VIEWPORT);
    }
}

uint16_t gfx_palette[256];

static double luminance(int color) {
    double sum = 0;
    static const double weight[3] = { 0.0722, 0.7152, 0.2126 };
    for (int i = 0; i < 3; i++) {
        int bits = (gfx_palette[color] >> (5 * i)) & 31;
        double c = i == 1 ? (bits * 2 + (gfx_palette[color] >> 15)) / 63.0 : bits / 31.0; /* Green has 6 bits. */
        sum += weight[i] * (c <= 0.03928 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4));
    }
    return sum;
}

static bool check_contrast(int theme, int fg, int bg, double min) {
    double a = luminance(fg) + 0.05, b = luminance(bg) + 0.05;
    double ratio = a > b ? a / b : b / a;
    if (ratio < min)
        fprintf(stderr, "%s: color %d on %d has contrast %.2f, needs %.2f\n", theme_names[theme], fg, bg, ratio, min);
    return ratio >= min;
}

/* 4.5 for text and 3 for icons and markers, as in WCAG AA. */
static void test_theme_contrast(void) {
    bool ok = true;
    for (int t = 0; t < THEME_COUNT; t++) {
        themes_apply((uint8_t)t);
        static const int backgrounds[] = { COL_BG_PRIMARY, COL_BG_SECONDARY, COL_BG_CHROME, COL_BG_ELEVATED };
        for (int i = 0; i < 4; i++) {
            ok &= check_contrast(t, COL_TEXT_PRIMARY, backgrounds[i], 4.5);
            ok &= check_contrast(t, COL_ACCENT, backgrounds[i], backgrounds[i] == COL_BG_CHROME ? 4.5 : 3);
            if (i < 3) ok &= check_contrast(t, COL_TEXT_SECONDARY, backgrounds[i], 4.5);
            if (i < 2) ok &= check_contrast(t, COL_ICON_MUTED, backgrounds[i], 3);
        }
        ok &= check_contrast(t, COL_BG_PRIMARY, COL_ACCENT, 4.5); /* Title of the selected tab card. */
        /* Disabled buttons: visible, but clearly weaker than enabled ones. */
        ok &= check_contrast(t, COL_BORDER, COL_BG_CHROME, 2);
        ok &= check_contrast(t, COL_BORDER, COL_TEXT_PRIMARY, 2);
        /* Neighboring areas must not blend together. */
        ok &= check_contrast(t, COL_BG_CHROME, COL_BG_PRIMARY, 1.07);
        ok &= check_contrast(t, COL_BG_CHROME, COL_BG_SECONDARY, 1.06);
        ok &= check_contrast(t, COL_BG_SECONDARY, COL_BG_PRIMARY, 1.12);
        ok &= check_contrast(t, COL_BG_SECONDARY, COL_BG_ELEVATED, 1.12);
    }
    assert(ok);
}

static void test_blend_ends(void) {
    for (int t = 0; t < THEME_COUNT; t++) {
        themes_apply((uint8_t)t);
        for (int i = 0; i < COL_COUNT; i++) {
            assert(themes_blend((uint8_t)t, (uint8_t)i, THEMES_FADE_STEPS) == gfx_palette[i]);
            assert(themes_blend((uint8_t)t, (uint8_t)i, 0) == gfx_palette[COL_BG_PRIMARY]);
        }
    }
}

static void test_fade_out(void) {
    while (themes_fade(3)) {}
    assert(gfx_palette[COL_BG_PRIMARY] != 0);
    int steps = 0;
    while (themes_fade(THEME_BLACK)) steps++;
    assert(steps == 24);
    for (int i = 0; i < COL_COUNT; i++) assert(gfx_palette[i] == 0);
}

/* A page of 60 lines, with links on lines 0, 1, 30 and 59. */
static void test_web_page_keys(void) {
    fresh();
    with_web = true;
    browser_navigate(&s, "https://a.com/");
    assert(s.page_type == PAGE_WEB);
    page_clear();
    for (int i = 0; i < 60; i++) {
        bool link = i < 2 || i == 30 || i == 59;
        if (link) page_link(i == 30 ? "/thirty" : i ? "/other" : "/first");
        page_put('x');
        if (link) page_link_end();
        page_break(false);
    }
    assert(page_lines() == 60 && page_links() == 4);
    s.max_scroll_y = 8 + 60 * PAGE_LINE_H + 4 - VIEWPORT_H; /* As when drawn. */

    press(4, kb_Prgm);
    assert(s.focus == FOCUS_IMAGE);
    press(5, kb_RParen);
    assert(strcmp(moved, "bottom") == 0);
    hold(7, kb_Down, 200);
    assert(strcmp(moved, "down") == 0 && s.tab->selected_link == 0);
    press(4, kb_Prgm);
    assert(s.focus == FOCUS_VIEWPORT);

    press(7, kb_Down);
    assert(s.tab->selected_link == 1 && s.tab->scroll_y == 0);
    assert(s.page_changed && !s.page_moved); /* The new page is not drawn yet. */
    s.page_changed = false;
    press(7, kb_Down);
    assert(s.tab->selected_link == 1 && s.tab->scroll_y == 3 * PAGE_LINE_H); /* No more links on screen. */
    assert(s.page_changed && s.page_moved);
    browser_redraw_page(&s);
    assert(!s.page_moved);
    press(6, kb_Enter); /* The selected link is not visible any more. */
    assert(strcmp(s.tab->url, "https://a.com/") == 0);
    int presses = 0;
    while (s.tab->selected_link != 2) {
        press(7, kb_Down);
        assert(++presses < 10);
    }
    while (s.tab->selected_link != 3) press(7, kb_Down);
    assert(s.tab->scroll_y + VIEWPORT_H >= 8 + 60 * PAGE_LINE_H);
    press(7, kb_Down);
    press(7, kb_Down);
    assert(s.tab->selected_link == 3 && s.tab->scroll_y == s.max_scroll_y);
    s.tab->selected_link = 0;
    press(7, kb_Left); /* Starts from what is on screen. */
    assert(s.tab->selected_link == 3 && s.tab->scroll_y == s.max_scroll_y);
    press(7, kb_Right); /* Wraps to the first link. */
    assert(s.tab->selected_link == 0 && s.tab->scroll_y == 0);
    press(7, kb_Left);
    assert(s.tab->selected_link == 3 && s.tab->scroll_y == s.max_scroll_y);
    while (s.tab->selected_link > 0) press(7, kb_Up);
    while (s.tab->scroll_y > 0) press(7, kb_Up);
    press(7, kb_Up);
    assert(s.focus == FOCUS_OMNIBAR);
    press(7, kb_Down);

    press(1, kb_Window);
    assert(reloads == 1);
    held = true; /* "Open this page again?" */
    press(6, kb_Enter);
    assert(reloads == 2);
    held = false;
    loading = true;
    press(6, kb_Clear); /* Stops loading instead of quitting. */
    assert(web_stops == 1 && s.focus == FOCUS_VIEWPORT && !quit);
    press(6, kb_Clear); /* Nothing to stop any more. */
    assert(web_stops == 1 && s.focus == FOCUS_CLOSE && !quit);
    press(6, kb_Clear);
    press(7, kb_Right);
    press(7, kb_Right);
    press(6, kb_Enter);
    assert(strcmp(s.tab->url, "https://a.com/thirty") == 0 && s.tab->history_count == 2);

    /* UP at the top leads to the address bar even if the selected link is far below. */
    page_clear();
    for (int i = 0; i < 60; i++) {
        if (i >= 58) page_link("/low");
        page_put('x');
        if (i >= 58) page_link_end();
        page_break(false);
    }
    s.tab->selected_link = 1;
    s.tab->scroll_y = 0;
    press(7, kb_Up);
    assert(s.focus == FOCUS_OMNIBAR);
    press(7, kb_Down);
    page_clear(); /* No links any more, as in the answer to a form. */
    s.tab->selected_link = 1;
    press(7, kb_Up);
    assert(s.focus == FOCUS_OMNIBAR);
    press(7, kb_Down);
    press(7, kb_Down);
    press(7, kb_Right);
    press(6, kb_Enter);
    with_web = false;
}

/* 60 lines. Lines 10 and 40 are headings, and "Needle" is on lines 5 and 50. */
static void test_far_keys(void) {
    fresh();
    with_web = true;
    browser_navigate(&s, "https://a.com/");
    page_clear();
    for (int i = 0; i < 60; i++) {
        page_set_heading(i == 10 || i == 40);
        if (i == 0) page_link("/first");
        for (const char *c = i == 5 || i == 50 ? "a Needle" : "x"; *c; c++) page_put(*c);
        if (i == 0) page_link_end();
        page_break(false);
    }
    s.max_scroll_y = 8 + 60 * PAGE_LINE_H + 4 - VIEWPORT_H;

    press(5, kb_Vars); /* Where the link leads. */
    assert(s.status_timer > 100 && strcmp(s.status_msg, "https://a.com/first") == 0);
    press(6, kb_Add);
    assert(s.tab->scroll_y == VIEWPORT_H - 2 * PAGE_LINE_H && s.scroll_timer > 0);
    s.status_msg = "";
    press(5, kb_Vars); /* The link is not visible any more. */
    assert(s.status_msg[0] == '\0');
    press(6, kb_Sub);
    assert(s.tab->scroll_y == 0);
    press(5, kb_RParen);
    assert(s.tab->scroll_y == s.max_scroll_y);
    press(6, kb_Add);
    assert(s.tab->scroll_y == s.max_scroll_y);
    press(4, kb_LParen);
    assert(s.tab->scroll_y == 0);
    for (int i = 0; i < 100; i++) press(0, 0);
    assert(s.scroll_timer == 0);

    /* ALPHA switches to fast scrolling, which passes by the links. */
    press(2, kb_Alpha);
    press(7, kb_Down);
    assert(s.tab->scroll_y == 8 * PAGE_LINE_H);
    hold(7, kb_Down, 100);
    assert(s.tab->scroll_y == s.max_scroll_y);
    hold(7, kb_Up, 200);
    assert(s.tab->scroll_y == 0 && s.focus == FOCUS_VIEWPORT);
    press(7, kb_Up);
    assert(s.focus == FOCUS_OMNIBAR);
    press(3, kb_GraphVar);
    press(2, kb_Alpha);
    press(7, kb_Down);
    assert(s.tab->scroll_y == 3 * PAGE_LINE_H);
    press(4, kb_LParen);

    press(6, kb_Mul);
    assert(s.tab->scroll_y == 10 * PAGE_LINE_H);
    press(6, kb_Mul);
    assert(s.tab->scroll_y == 40 * PAGE_LINE_H);
    press(6, kb_Mul);
    assert(s.tab->scroll_y == 40 * PAGE_LINE_H && strcmp(s.status_msg, "No more headings below") == 0);
    press(6, kb_Div);
    assert(s.tab->scroll_y == 10 * PAGE_LINE_H);

    press(4, kb_LParen);
    press(4, kb_Cos);
    assert(s.focus == FOCUS_FIND && s.edit_url[0] == '\0');
    strcpy(s.edit_url, "needl"); /* As typed. */
    s.cursor_pos = 5;
    press(5, kb_Cos); /* Types a letter of group 5. */
    press(1, kb_Del);
    assert(strcmp(s.find_text, "needl") == 0 && !s.find_done);
    press(6, kb_Enter);
    assert(s.focus == FOCUS_FIND && s.match.number == 1 && s.match.count == 2 && s.tab->scroll_y == 0);
    press(6, kb_Enter);
    assert(s.match.number == 2 && s.match.line == 50 && s.tab->scroll_y > 0 && s.page_changed && !s.page_moved);
    press(7, kb_Down);
    assert(s.match.number == 1);
    press(7, kb_Up);
    assert(s.match.number == 2);
    press(4, kb_Stat); /* The same as ENTER, and not a search on the web. */
    assert(s.focus == FOCUS_FIND && s.match.number == 1 && strcmp(s.tab->url, "https://a.com/") == 0);
    press(6, kb_Clear);
    assert(s.focus == FOCUS_VIEWPORT && !quit);
    press(4, kb_Cos); /* The text is still there. The next key erases it, and the one after that leaves. */
    assert(strcmp(s.edit_url, "needl") == 0);
    press(6, kb_Clear);
    assert(s.focus == FOCUS_FIND && s.edit_url[0] == '\0');
    for (int i = 0; i < 60; i++) press(5, kb_Sin);
    assert(strlen(s.edit_url) == sizeof(s.find_text) - 1);
    press(6, kb_Enter);
    assert(s.match.count == 0 && s.match.number == 0);
    press(1, kb_Mode);
    assert(s.focus == FOCUS_MENU);
    press(1, kb_Mode);
    page_clear();
    press(4, kb_Cos);
    assert(s.focus == FOCUS_VIEWPORT); /* Nothing to search. */
    with_web = false;

    fresh();
    browser_go_home(&s);
    s.bookmark_count = 5;
    strcpy(s.bookmarks[4].url, "https://five.com/");
    press(3, kb_7); /* There are not that many. */
    assert(s.home_active);
    press(4, kb_5);
    assert(!s.home_active && strcmp(s.tab->url, "https://five.com/") == 0);
}

static const char *value_of(int link) {
    static char out[MAX_URL_LEN];
    page_field_text(link, out);
    return out;
}

static void test_form_keys(void) {
    fresh();
    with_web = true;
    browser_navigate(&s, "https://a.com/");
    page_clear();
    press(4, kb_Stat); /* Nothing to update without fields. */
    assert(submits == 0);
    page_field("\x02\x31\x03t\x01old\x04Name"); /* Number 1, type t, value "old" */
    page_field("\x02\x32\x03t\x01");
    page_field("\x02\x33\x03" "c\x01\x30");
    page_field("\x02\x34\x03s\x01one\x05one|two|three");
    page_link("\x03" "b\x02\x35");
    page_put('x');
    page_link_end();

    press(6, kb_Enter);
    assert(s.focus == FOCUS_FIELD && strcmp(s.edit_url, "old") == 0 && s.cursor_pos == 3);
    press(2, kb_Math);
    assert(strcmp(value_of(0), "olda") == 0 && strcmp(s.tab->url, "https://a.com/") == 0);
    hold(1, kb_Del, 100);
    assert(value_of(0)[0] == '\0' && s.focus == FOCUS_FIELD);
    hold(2, kb_Math, 100); /* Characters repeat. */
    assert(strlen(value_of(0)) > 5);
    press(6, kb_Clear);
    press(3, kb_Apps);
    press(7, kb_Down); /* To the next field, without sending. */
    assert(s.focus == FOCUS_VIEWPORT && s.tab->selected_link == 1 && strcmp(value_of(0), "b") == 0 && submits == 0);
    press(6, kb_Enter);
    press(7, kb_Up);
    assert(s.focus == FOCUS_VIEWPORT && s.tab->selected_link == 0);
    press(6, kb_Enter);
    press(1, kb_Mode); /* Any way out keeps the text. */
    assert(s.focus == FOCUS_MENU && strcmp(value_of(0), "b") == 0);
    press(1, kb_Mode);
    press(6, kb_Enter);
    press(6, kb_Enter);
    assert(submits == 1 && submitted == 0 && s.focus == FOCUS_VIEWPORT);
    press(6, kb_Enter);
    press(6, kb_Clear);
    press(6, kb_Clear); /* Leaves the empty field, and does not quit. */
    assert(s.focus == FOCUS_VIEWPORT && !quit && value_of(0)[0] == '\0');

    press(7, kb_Down);
    press(7, kb_Down);
    press(6, kb_Enter);
    assert(page_field_is_on(2) && submits == 1);
    press(7, kb_Down);
    press(6, kb_Enter);
    assert(s.focus == FOCUS_OPTIONS);
    press(7, kb_Down);
    assert(strcmp(value_of(3), "two") == 0 && s.tab->selected_link == 3);
    hold(7, kb_Down, 100);
    assert(strcmp(value_of(3), "three") == 0);
    press(7, kb_Up);
    press(6, kb_Enter);
    assert(s.focus == FOCUS_VIEWPORT && strcmp(value_of(3), "two") == 0 && submits == 1);
    press(7, kb_Down);
    press(6, kb_Enter);
    assert(submits == 2 && submitted == 4);
    press(4, kb_Stat);
    assert(submits == 3 && submitted == -1);

    /* Text that would be cut off can't be edited. */
    char field[220] = "\x02\x31\x01";
    page_clear();
    memset(field + 3, 'x', 200);
    page_field(field);
    s.tab->selected_link = 0;
    press(6, kb_Enter);
    assert(s.focus == FOCUS_VIEWPORT && strstr(s.status_msg, "too long"));
    with_web = false;
}

int main(void) {
    test_theme_selector();
    test_theme_contrast();
    test_blend_ends();
    test_fade_out();
    test_navigation();
    test_tabs();
    test_bookmarks();
    test_save();
    test_old_save();
    test_empty_save();
    test_typing();
    test_scroll_repeat();
    test_link_selection();
    test_disabled_buttons();
    test_message_while_editing();
    test_scroll_to_link();
    test_close_all_confirmation();
    test_tab_overview();
    test_remove_bookmark_key();
    test_web_page_keys();
    test_far_keys();
    test_form_keys();
    test_close_question();
    test_image_keys();
    test_idle_exit();
    test_long_title();
    puts("all tests passed");
    return 0;
}
