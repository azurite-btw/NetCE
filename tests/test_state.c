/* PC test for browser_state.c. See "Test" in README.md for the command. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <fileioc.h>
#include "browser_state.h"

/* In-memory AppVars. A handle is the slot index plus one. */
typedef struct {
    bool exists;
    size_t len, pos;
    uint8_t data[16384];
} AppVar;
static AppVar vars[2]; /* 0: save, 1: temporary copy */
static size_t space = sizeof(vars[0].data); /* Lower this to make writes fail. */
static int save_count;

static AppVar *find(const char *name) {
    if (strcmp(name, SAVE_APPVAR_NAME) == 0) return &vars[0];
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

static BrowserState s;

static void fresh(void) {
    vars[0].exists = vars[1].exists = false;
    browser_state_init(&s);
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
    assert(!browser_can_go_forward(&s) && s.history_count == 2);

    char url[] = "page0";
    for (int i = 0; i < 9; i++) {
        url[4] = (char)('0' + i);
        browser_navigate(&s, url);
    }
    assert(s.history_count == MAX_HISTORY);
    assert(strcmp(s.history[0], "page3") == 0);
    assert(strcmp(s.history[MAX_HISTORY - 1], "page8") == 0);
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
    assert(s.active_tab == 4 && strcmp(s.url, "tab5") == 0);
    browser_close_tab(&s, 4);
    assert(s.active_tab == 4 && strcmp(s.url, "tab6") == 0);
    while (s.tab_count) browser_close_tab(&s, 0);
    assert(s.home_active);

    /* Closing a tab from Home must not load another tab's links behind Home. */
    browser_new_tab(&s, "https://tiplanet.org");
    browser_new_tab(&s, "about:help");
    browser_go_home(&s);
    browser_close_tab(&s, 1);
    assert(s.home_active && s.tab_count == 1 && s.url[0] == '\0');
    assert(browser_get_page_link_count(&s) == 0);
}

static void test_bookmarks(void) {
    fresh();
    browser_navigate(&s, "example");
    assert(browser_toggle_bookmark(&s) && browser_is_bookmarked(&s, "example"));
    assert(!browser_toggle_bookmark(&s) && !browser_is_bookmarked(&s, "example"));
    char url[] = "mark0";
    for (int i = 0; i < 9; i++) {
        url[4] = (char)('0' + i);
        browser_navigate(&s, url);
        browser_toggle_bookmark(&s);
    }
    assert(s.bookmark_count == MAX_BOOKMARKS);
    assert(!browser_is_bookmarked(&s, s.url));
    assert(strstr(s.status_msg, "Max 10 bookmarks"));
}

static void test_save(void) {
    fresh();
    browser_navigate(&s, "https://tiplanet.org");
    browser_new_tab(&s, "about:help");
    browser_set_sync(&s, true);
    /* Size written by the original build: 9 + 10 * 933 + 1 + 10 * 160. */
    assert(vars[0].exists && vars[0].len == 10940 && !vars[1].exists);

    browser_state_init(&s);
    assert(s.sync_enabled && s.tab_count == 2 && s.active_tab == 1);
    assert(s.page_type == PAGE_HELP);

    save_count = 0;
    browser_new_tab(&s, "x");
    assert(save_count == 1);

    /* Out of space at every stage: the previous save must survive. */
    static const size_t limits[] = { 0, 9, 5000, 9339, 9340, 10939 };
    for (size_t i = 0; i < sizeof(limits) / sizeof(limits[0]); i++) {
        space = limits[i];
        browser_navigate(&s, i % 2 ? "y" : "w");
        assert(strstr(s.status_msg, "Autosave failed") && !vars[1].exists);
        space = sizeof(vars[0].data);
        browser_state_init(&s);
        assert(s.sync_enabled && s.tab_count == 3 && strcmp(s.url, "x") == 0);
    }

    /* Interrupted between delete and rename: only the temporary copy is left. */
    vars[1] = vars[0];
    vars[0].exists = false;
    browser_state_init(&s);
    assert(s.tab_count == 3 && vars[0].exists && !vars[1].exists);

    /* Interrupted while writing: the partial copy must be ignored. */
    vars[1] = vars[0];
    vars[1].len = 100;
    browser_state_init(&s);
    assert(s.tab_count == 3);
    browser_set_sync(&s, false);
    assert(!vars[0].exists && !vars[1].exists);

    browser_set_sync(&s, true);
    vars[0].len--; /* A truncated save must be rejected. */
    browser_state_init(&s);
    assert(!s.sync_enabled && s.home_active && s.tab_count == 0 && s.bookmark_count == 3);

    vars[0].len++;
    vars[0].data[0] = 'X'; /* So must a bad magic. */
    browser_state_init(&s);
    assert(!s.sync_enabled && s.tab_count == 0);
}

int main(void) {
    test_navigation();
    test_tabs();
    test_bookmarks();
    test_save();
    puts("all state tests passed");
    return 0;
}
