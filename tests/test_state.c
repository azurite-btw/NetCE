/* PC test for browser_state.c. See "Test" in README.md for the command. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <fileioc.h>
#include "browser_state.h"

/* One in-memory AppVar. */
static uint8_t file[16384];
static size_t file_len, file_pos;
static bool file_exists, disk_full;
static int save_count;

uint8_t ti_Open(const char *name, const char *mode) {
    assert(strcmp(name, SAVE_APPVAR_NAME) == 0);
    if (mode[0] == 'w') {
        save_count++;
        file_exists = true;
        file_len = 0;
    }
    file_pos = 0;
    return file_exists ? 1 : 0;
}
int ti_Close(uint8_t handle) { return handle; }
size_t ti_Write(const void *data, size_t size, size_t count, uint8_t handle) {
    (void)handle;
    if (disk_full || file_pos + size * count > sizeof(file)) return 0;
    memcpy(file + file_pos, data, size * count);
    file_len = file_pos += size * count;
    return count;
}
size_t ti_Read(void *data, size_t size, size_t count, uint8_t handle) {
    (void)handle;
    size_t avail = (file_len - file_pos) / size;
    if (count > avail) count = avail;
    memcpy(data, file + file_pos, size * count);
    file_pos += size * count;
    return count;
}
int ti_Delete(const char *name) {
    (void)name;
    file_exists = false;
    return 1;
}

static BrowserState s;

static void fresh(void) {
    file_exists = false;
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
    assert(file_len == 10940);

    browser_state_init(&s);
    assert(s.sync_enabled && s.tab_count == 2 && s.active_tab == 1);
    assert(s.page_type == PAGE_HELP);

    save_count = 0;
    browser_new_tab(&s, "x");
    assert(save_count == 1);
    disk_full = true;
    browser_navigate(&s, "y");
    assert(strstr(s.status_msg, "Autosave failed") && strcmp(s.url, "y") == 0);
    disk_full = false;
    browser_navigate(&s, "z");

    file_len--; /* A truncated save must be rejected. */
    browser_state_init(&s);
    assert(!s.sync_enabled && s.home_active && s.tab_count == 0 && s.bookmark_count == 3);

    file_len++;
    file[0] = 'X'; /* So must a bad magic. */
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
