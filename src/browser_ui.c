#include "browser_ui.h"
#include "config.h"
#include "logo.h"
#include <graphx.h>
#include <stdio.h>
#include <string.h>

/* Fast O(1) corner inset lookup (supports radius 0..4 without per-scanline sqrt loops) */
static int get_corner_inset(int r, int dist_from_edge) {
    if (r <= 0 || dist_from_edge >= r) return 0;
    if (r == 1) return 1;
    if (r == 2) return (dist_from_edge == 0) ? 2 : 1;
    if (r == 3) {
        static const uint8_t r3[3] = { 2, 1, 0 };
        return r3[dist_from_edge];
    }
    static const uint8_t r4[4] = { 3, 1, 1, 0 };
    return (dist_from_edge < 4) ? r4[dist_from_edge] : 0;
}

static void draw_rounded_box_internal(int x, int y, int w, int h, int radius,
                                      uint8_t fill_col, uint8_t border_col, bool round_bottom) {
    if (w <= 0 || h <= 0) return;

    int r = radius;
    if (r < 0) r = 0;
    if (r > 4) r = 4;
    if (r * 2 > w) r = w / 2;
    if (round_bottom) {
        if (r * 2 > h) r = h / 2;
    } else {
        if (r > h) r = h;
    }

    int prev_inset = r + 1;
    for (int dy = 0; dy < h; dy++) {
        int inset = 0;
        if (dy < r) {
            inset = get_corner_inset(r, dy);
        } else if (round_bottom && dy >= h - r) {
            inset = get_corner_inset(r, h - 1 - dy);
        }

        int row_x = x + inset;
        int row_w = w - (inset * 2);
        if (row_w <= 0) continue;

        bool is_top = (dy == 0);
        bool is_bottom = (round_bottom && dy == h - 1);

        if (is_top || is_bottom) {
            gfx_SetColor(border_col);
            gfx_HorizLine(row_x, y + dy, row_w);
        } else {
            gfx_SetColor(fill_col);
            gfx_HorizLine(row_x, y + dy, row_w);

            gfx_SetColor(border_col);
            gfx_SetPixel(row_x, y + dy);
            gfx_SetPixel(row_x + row_w - 1, y + dy);

            if (dy < r && prev_inset > inset + 1) {
                int step = prev_inset - inset - 1;
                gfx_HorizLine(row_x + 1, y + dy, step);
                gfx_HorizLine(row_x + row_w - 1 - step, y + dy, step);
            } else if (round_bottom && dy >= h - r) {
                int next_inset = (dy + 1 < h) ? get_corner_inset(r, h - 2 - dy) : (r + 1);
                if (next_inset > inset + 1) {
                    int step = next_inset - inset - 1;
                    gfx_HorizLine(row_x + 1, y + dy, step);
                    gfx_HorizLine(row_x + row_w - 1 - step, y + dy, step);
                }
            }
        }
        prev_inset = inset;
    }
}

void ui_draw_rounded_card(int x, int y, int w, int h, int radius, uint8_t fill_col, uint8_t border_col) {
    draw_rounded_box_internal(x, y, w, h, radius, fill_col, border_col, true);
}

static const uint8_t mini_font_glyphs[][6] = {
    {0x0,0x0,0x0,0x0,0x0,0x0},
    {0x4,0x4,0x4,0x4,0x0,0x4},
    {0xA,0xA,0x0,0x0,0x0,0x0},
    {0xA,0xF,0xA,0xF,0xA,0x0},
    {0x4,0xF,0xC,0x6,0xF,0x4},
    {0x9,0x2,0x4,0x4,0x9,0x0},
    {0x4,0xA,0x4,0xA,0x5,0x0},
    {0x4,0x4,0x0,0x0,0x0,0x0},
    {0x2,0x4,0x4,0x4,0x2,0x0},
    {0x4,0x2,0x2,0x2,0x4,0x0},
    {0x0,0xA,0x4,0xA,0x0,0x0},
    {0x0,0x4,0xE,0x4,0x0,0x0},
    {0x0,0x0,0x0,0x0,0x4,0x8},
    {0x0,0x0,0xE,0x0,0x0,0x0},
    {0x0,0x0,0x0,0x0,0x4,0x0},
    {0x1,0x2,0x4,0x4,0x8,0x0},
    {0x6,0x9,0x9,0x9,0x6,0x0},
    {0x4,0xC,0x4,0x4,0xE,0x0},
    {0xE,0x1,0x6,0x8,0xF,0x0},
    {0xE,0x1,0x6,0x1,0xE,0x0},
    {0x9,0x9,0xF,0x1,0x1,0x0},
    {0xF,0x8,0xE,0x1,0xE,0x0},
    {0x6,0x8,0xE,0x9,0x6,0x0},
    {0xF,0x1,0x2,0x4,0x4,0x0},
    {0x6,0x9,0x6,0x9,0x6,0x0},
    {0x6,0x9,0x7,0x1,0x6,0x0},
    {0x0,0x4,0x0,0x4,0x0,0x0},
    {0x0,0x4,0x0,0x4,0x8,0x0},
    {0x2,0x4,0x8,0x4,0x2,0x0},
    {0x0,0xE,0x0,0xE,0x0,0x0},
    {0x8,0x4,0x2,0x4,0x8,0x0},
    {0x6,0x9,0x2,0x0,0x2,0x0},
    {0x6,0x9,0xB,0x8,0x6,0x0},
    {0x6,0x9,0xF,0x9,0x9,0x0},
    {0xE,0x9,0xE,0x9,0xE,0x0},
    {0x7,0x8,0x8,0x8,0x7,0x0},
    {0xE,0x9,0x9,0x9,0xE,0x0},
    {0xF,0x8,0xE,0x8,0xF,0x0},
    {0xF,0x8,0xE,0x8,0x8,0x0},
    {0x7,0x8,0xB,0x9,0x7,0x0},
    {0x9,0x9,0xF,0x9,0x9,0x0},
    {0xE,0x4,0x4,0x4,0xE,0x0},
    {0x7,0x2,0x2,0xA,0x4,0x0},
    {0x9,0xA,0xC,0xA,0x9,0x0},
    {0x8,0x8,0x8,0x8,0xF,0x0},
    {0x9,0xF,0xF,0x9,0x9,0x0},
    {0x9,0xD,0xB,0x9,0x9,0x0},
    {0x6,0x9,0x9,0x9,0x6,0x0},
    {0xE,0x9,0xE,0x8,0x8,0x0},
    {0x6,0x9,0x9,0xB,0x7,0x0},
    {0xE,0x9,0xE,0xA,0x9,0x0},
    {0x7,0x8,0x6,0x1,0xE,0x0},
    {0xE,0x4,0x4,0x4,0x4,0x0},
    {0x9,0x9,0x9,0x9,0x6,0x0},
    {0x9,0x9,0x9,0x6,0x6,0x0},
    {0x9,0x9,0xF,0xF,0x9,0x0},
    {0x9,0x9,0x6,0x9,0x9,0x0},
    {0x9,0x9,0x6,0x4,0x4,0x0},
    {0xF,0x2,0x4,0x8,0xF,0x0},
    {0x6,0x4,0x4,0x4,0x6,0x0},
    {0x8,0x4,0x2,0x2,0x1,0x0},
    {0x6,0x2,0x2,0x2,0x6,0x0},
    {0x4,0xA,0x0,0x0,0x0,0x0},
    {0x0,0x0,0x0,0x0,0xF,0x0},
    {0x4,0x2,0x0,0x0,0x0,0x0},
    {0x0,0x7,0x9,0x9,0x7,0x0},
    {0x8,0xE,0x9,0x9,0xE,0x0},
    {0x0,0x7,0x8,0x8,0x7,0x0},
    {0x1,0x7,0x9,0x9,0x7,0x0},
    {0x0,0x6,0xF,0x8,0x7,0x0},
    {0x3,0x4,0xE,0x4,0x4,0x0},
    {0x0,0x7,0x9,0x7,0x1,0x6},
    {0x8,0xE,0x9,0x9,0x9,0x0},
    {0x4,0x0,0x4,0x4,0x4,0x0},
    {0x2,0x0,0x2,0x2,0xA,0x4},
    {0x8,0x9,0xE,0xA,0x9,0x0},
    {0xC,0x4,0x4,0x4,0xE,0x0},
    {0x0,0xF,0xF,0x9,0x9,0x0},
    {0x0,0xE,0x9,0x9,0x9,0x0},
    {0x0,0x6,0x9,0x9,0x6,0x0},
    {0x0,0xE,0x9,0xE,0x8,0x8},
    {0x0,0x7,0x9,0x7,0x1,0x1},
    {0x0,0xB,0xC,0x8,0x8,0x0},
    {0x0,0x7,0xC,0x3,0xE,0x0},
    {0x4,0xE,0x4,0x4,0x3,0x0},
    {0x0,0x9,0x9,0x9,0x7,0x0},
    {0x0,0x9,0x9,0x6,0x6,0x0},
    {0x0,0x9,0x9,0xF,0xF,0x0},
    {0x0,0x9,0x6,0x6,0x9,0x0},
    {0x0,0x9,0x9,0x7,0x1,0x6},
    {0x0,0xF,0x2,0x4,0xF,0x0},
};

static void draw_mini_text(const char *str, int x, int y, uint8_t color) {
    gfx_SetColor(color);
    int cx = x;
    while (*str) {
        unsigned char ch = (unsigned char)(*str++);
        if (ch >= 32 && ch <= 122) {
            const uint8_t *g = mini_font_glyphs[ch - 32];
            for (int r = 0; r < 6; r++) {
                uint8_t bits = g[r];
                if (bits & 0x8) gfx_SetPixel(cx,     y + r);
                if (bits & 0x4) gfx_SetPixel(cx + 1, y + r);
                if (bits & 0x2) gfx_SetPixel(cx + 2, y + r);
                if (bits & 0x1) gfx_SetPixel(cx + 3, y + r);
            }
        }
        cx += 5;
    }
}

/* Prints text, ending it with "..." if it is wider than max_w pixels. */
static void print_fit(const char *text, int x, int y, int max_w) {
    char buf[MAX_URL_LEN + 20];
    if ((int)gfx_GetStringWidth(text) > max_w) {
        int w = (int)gfx_GetStringWidth("...");
        size_t n = 0;
        while (text[n] && n < sizeof(buf) - 4) {
            w += (int)gfx_GetCharWidth(text[n]);
            if (w > max_w) break;
            buf[n] = text[n];
            n++;
        }
        strcpy(buf + n, "...");
        text = buf;
    }
    gfx_PrintStringXY(text, x, y);
}

/* A full-length URL wraps to at most 5 lines, which fits the card. */
static void draw_tab_card_url(const char *url, int x, int y, int w) {
    char line[33];
    size_t max_chars = (size_t)w / 5;
    if (max_chars > sizeof(line) - 1) max_chars = sizeof(line) - 1;
    for (; *url; y += 9) {
        size_t n = strlen(url);
        if (n > max_chars) n = max_chars;
        memcpy(line, url, n);
        line[n] = '\0';
        draw_mini_text(line, x, y, COL_TEXT_SECONDARY);
        url += n;
    }
}

static void draw_vertical_scrollbar(int track_x, int track_y, int track_h,
                                    int visible_units, int total_units, int scroll_pos) {
    if (total_units <= visible_units || track_h <= 0) return;

    int thumb_h = (visible_units * track_h) / total_units;
    if (thumb_h < 14) thumb_h = 14;
    if (thumb_h > track_h) thumb_h = track_h;

    int max_scroll = total_units - visible_units;
    int thumb_y = track_y + ((scroll_pos * (track_h - thumb_h)) / max_scroll);

    gfx_SetColor(COL_BORDER);
    gfx_VertLine(track_x + 1, track_y, track_h);

    gfx_SetColor(COL_ACCENT);
    gfx_FillRectangle(track_x, thumb_y, 3, thumb_h);
}

static void format_location(const BrowserState *state, char *out, size_t out_size) {
    if (state->home_active) {
        snprintf(out, out_size, "NetCE://Home");
    } else if (state->page_type == PAGE_NEW_TAB) {
        snprintf(out, out_size, "NetCE://New Tab");
    } else if (state->page_type == PAGE_BOOKMARKS) {
        snprintf(out, out_size, "NetCE://Bookmarks");
    } else if (state->page_type == PAGE_HISTORY) {
        snprintf(out, out_size, "NetCE://History");
    } else if (state->page_type == PAGE_HELP) {
        snprintf(out, out_size, "NetCE://Help");
    } else {
        const char *loc = strstr(state->url, "://");
        loc = loc ? loc + 3 : state->url;
        snprintf(out, out_size, "NetCE://%s", loc);
    }
}

static void draw_header(const BrowserLayout *layout, const BrowserState *state) {
    gfx_SetColor(COL_BG_PRIMARY);
    gfx_FillRectangle(layout->header.x, layout->header.y, layout->header.w, layout->header.h);

    gfx_SetColor(COL_BORDER);
    gfx_HorizLine(0, layout->header.h - 1, SCREEN_WIDTH);

    /* The overview keeps the header as a compact, intentional status bar. */
    if (state->focus == FOCUS_TABS) {
        char count_buf[16];
        snprintf(count_buf, sizeof(count_buf), "%u OPEN", (unsigned)state->tab_count);
        draw_mini_text("TABS", 8, layout->header.y + (layout->header.h - 6) / 2,
                       COL_TEXT_PRIMARY);
        int count_w = (int)strlen(count_buf) * 5;
        draw_mini_text(count_buf, SCREEN_WIDTH - count_w - 9,
                       layout->header.y + (layout->header.h - 6) / 2,
                       COL_TEXT_SECONDARY);
        return;
    }

    ui_draw_rounded_card(layout->tab_badge.x, layout->tab_badge.y,
                         layout->tab_badge.w, layout->tab_badge.h,
                         UI_CORNER_RADIUS, COL_BG_SECONDARY, COL_BORDER);

    char tab_num_str[4];
    if (state->home_active) {
        strcpy(tab_num_str, "H");
    } else {
        int active_num = state->tab_count == 0 ? 0 : (int)state->active_tab + 1;
        if (active_num > MAX_TABS) active_num = MAX_TABS;
        snprintf(tab_num_str, sizeof(tab_num_str), "%d", active_num);
    }
    int num_len = (int)strlen(tab_num_str);
    int num_px_w = (num_len * 5) - 1;
    draw_mini_text(tab_num_str,
                   layout->tab_badge.x + (layout->tab_badge.w - num_px_w) / 2,
                   layout->tab_badge.y + (layout->tab_badge.h - 5) / 2,
                   COL_TEXT_PRIMARY);

    bool menu_focused = (state->focus == FOCUS_MENU);
    uint8_t menu_fill = menu_focused ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    ui_draw_rounded_card(layout->menu_btn.x, layout->menu_btn.y,
                         layout->menu_btn.w, layout->menu_btn.h,
                         UI_CORNER_RADIUS, menu_fill,
                         menu_focused ? COL_ACCENT : COL_BORDER);

    /* Three 2x2 dots, centered as a vertical column. */
    int dot_x = layout->menu_btn.x + layout->menu_btn.w / 2 - 1;
    int dot_y = layout->menu_btn.y + layout->menu_btn.h / 2 - 5;
    gfx_SetColor(menu_focused ? COL_ACCENT : COL_ICON_DEFAULT);
    for (int i = 0; i < 3; i++) gfx_FillRectangle(dot_x, dot_y + i * 4, 2, 2);

    bool omni_focused = (state->focus == FOCUS_OMNIBAR);
    uint8_t omni_fill = omni_focused ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    uint8_t pill_border = omni_focused ? COL_ACCENT : COL_BORDER;
    ui_draw_rounded_card(layout->omni_bar.x, layout->omni_bar.y,
                         layout->omni_bar.w, layout->omni_bar.h,
                         UI_CORNER_RADIUS, omni_fill, pill_border);

    int text_start_x = layout->omni_bar.x + 7;
    int text_end_x = layout->omni_bar.x + layout->omni_bar.w - 6;
    int text_y = layout->omni_bar.y + (layout->omni_bar.h - 8) / 2;

    if (state->focus == FOCUS_OMNIBAR) {
        /* Use an even width so the 8px system-font glyph has equal side
         * padding inside the badge rather than a one-pixel visual bias. */
        int badge_w = 14;
        int badge_h = layout->omni_bar.h - 4;
        int badge_x = layout->omni_bar.x + layout->omni_bar.w - badge_w - 4;
        int badge_y = layout->omni_bar.y + 2;

        ui_draw_rounded_card(badge_x, badge_y, badge_w, badge_h,
                             UI_CORNER_RADIUS > 1 ? UI_CORNER_RADIUS - 1 : 1,
                             omni_fill, COL_BORDER);

        const char *badge = state->alpha_lock ? "A" : "1";
        gfx_SetTextFGColor(COL_ACCENT);
        gfx_SetTextBGColor(omni_fill);
        int badge_text_w = (int)gfx_GetStringWidth(badge);
        gfx_PrintStringXY(badge, badge_x + (badge_w - badge_text_w) / 2,
                          badge_y + (badge_h - 8) / 2);

        text_end_x = badge_x - 4;
    }

    int max_text_w = text_end_x - text_start_x;
    int max_chars = max_text_w / 8;
    if (max_chars < 1) max_chars = 1;

    char location_buf[MAX_URL_LEN + 16];
    const char *display_text = state->edit_url;
    if (state->focus != FOCUS_OMNIBAR) {
        format_location(state, location_buf, sizeof(location_buf));
        display_text = location_buf;
    }

    int len = (int)strlen(display_text);
    int start_idx = 0;
    if (state->focus == FOCUS_OMNIBAR && state->cursor_pos > max_chars - 1) {
        start_idx = state->cursor_pos - (max_chars - 1);
    }

    char visible_buf[48];
    int copy_len = len - start_idx;
    if (copy_len > max_chars) copy_len = max_chars;
    if (copy_len >= (int)sizeof(visible_buf)) copy_len = (int)sizeof(visible_buf) - 1;
    if (copy_len < 0) copy_len = 0;

    memcpy(visible_buf, display_text + start_idx, copy_len);
    visible_buf[copy_len] = '\0';

    gfx_SetTextFGColor(state->focus == FOCUS_OMNIBAR ? COL_TEXT_PRIMARY : COL_TEXT_SECONDARY);
    gfx_SetTextBGColor(omni_fill);

    if (len == 0 && state->focus == FOCUS_OMNIBAR) {
        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        gfx_PrintStringXY("Search or type URL", text_start_x, text_y);
    } else if (state->focus != FOCUS_OMNIBAR) {
        print_fit(display_text, text_start_x, text_y, max_text_w);
    } else {
        gfx_PrintStringXY(visible_buf, text_start_x, text_y);
    }

    if (state->focus == FOCUS_OMNIBAR) {
        char prefix[48];
        int rel_cursor = state->cursor_pos - start_idx;
        if (rel_cursor < 0) rel_cursor = 0;
        if (rel_cursor > copy_len) rel_cursor = copy_len;
        memcpy(prefix, visible_buf, rel_cursor);
        prefix[rel_cursor] = '\0';

        int cursor_x = text_start_x + gfx_GetStringWidth(prefix);
        if (cursor_x <= text_end_x) {
            gfx_SetColor(COL_ACCENT);
            gfx_VertLine(cursor_x, layout->omni_bar.y + 3, layout->omni_bar.h - 6);
        }
    }
}

static void draw_navbar(const BrowserLayout *layout, const BrowserState *state) {
    bool in_tabs = (state->focus == FOCUS_TABS);
    /* The bottom navigation keeps its normal background in every view. */
    gfx_SetColor(COL_BG_PRIMARY);
    gfx_FillRectangle(layout->navbar.x, layout->navbar.y, layout->navbar.w, layout->navbar.h);

    gfx_SetColor(COL_BORDER);
    gfx_HorizLine(0, layout->navbar.y, SCREEN_WIDTH);

    char tabs_label[12];
    snprintf(tabs_label, sizeof(tabs_label), "Tabs (%u)", (unsigned)state->tab_count);

    const char *slot_labels[5] = {
        in_tabs ? "Close" : "Back",
        "Reload",
        "Home",
        tabs_label,
        in_tabs ? "New" : "Forward"
    };
    if (in_tabs) slot_labels[1] = "Clear";

    /* Clear is active in overview; Home is muted only while already home. */
    uint8_t slot_colors[5] = {
        (in_tabs || browser_can_go_back(state)) ? COL_ICON_DEFAULT : COL_ICON_MUTED,
        in_tabs ? COL_ICON_DEFAULT : COL_ICON_DEFAULT,
        (state->home_active && !in_tabs) ? COL_ICON_MUTED : COL_ICON_DEFAULT,
        in_tabs ? COL_ACCENT : COL_ICON_DEFAULT,
        in_tabs ? ((state->tab_count < MAX_TABS) ? COL_ICON_DEFAULT : COL_ICON_MUTED)
                : (browser_can_go_forward(state) ? COL_ICON_DEFAULT : COL_ICON_MUTED)
    };

    for (int i = 0; i < 5; i++) {
        int label_w = (int)strlen(slot_labels[i]) * 5 - 1;
        int label_x = layout->nav_slots[i].x +
                      (layout->nav_slots[i].w - label_w) / 2;
        int label_y = layout->navbar.y + (layout->navbar.h - 6) / 2;
        draw_mini_text(slot_labels[i], label_x, label_y, slot_colors[i]);
    }
}

static void draw_tabs_overview(const BrowserLayout *layout, const BrowserState *state) {
    /* The overview background is limited to the content viewport. */
    int vy = layout->viewport.y;
    int vh = layout->viewport.h;

    int cols = 2;
    int gap_x = 8;
    int gap_y = 8;
    int limit = (int)state->tab_count;
    if (limit > MAX_TABS) limit = MAX_TABS;

    if (limit == 0) {
        const char *empty_title = "No tabs open";
        const char *empty_hint = "Press GRAPH or NEW to create one";
        int title_w = gfx_GetStringWidth(empty_title);
        int hint_w = gfx_GetStringWidth(empty_hint);
        int center_y = vy + (vh / 2);
        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_SetTextBGColor(COL_BG_OVERVIEW);
        gfx_PrintStringXY(empty_title, (SCREEN_WIDTH - title_w) / 2, center_y - 10);
        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        gfx_PrintStringXY(empty_hint, (SCREEN_WIDTH - hint_w) / 2, center_y + 3);
        return;
    }

    int right_margin = (limit > 4) ? 10 : gap_x;
    int card_w = (SCREEN_WIDTH - gap_x - gap_x - right_margin) / cols;
    int card_h = (vh - (gap_y * 3)) / 2;
    int header_h = 15;

    int total_rows = (limit + 1) / 2;
    int start_row = (int)state->tab_scroll_row;
    if (start_row < 0) start_row = 0;
    int end_row = start_row + 2;
    if (end_row > total_rows) end_row = total_rows;

    for (int r = start_row; r < end_row; r++) {
        int vis_row = r - start_row;
        int cy = vy + gap_y + vis_row * (card_h + gap_y);

        for (int col = 0; col < cols; col++) {
            int i = r * cols + col;
            if (i < 0 || i >= limit) break;

            int cx = gap_x + col * (card_w + gap_x);
            bool is_selected = (i == (int)state->tab_selected);

            uint8_t card_border = is_selected ? COL_ACCENT : COL_BORDER;
            uint8_t hdr_fill    = is_selected ? COL_ACCENT : COL_BG_SECONDARY;
            uint8_t hdr_text    = is_selected ? COL_ACCENT_TEXT : COL_TEXT_PRIMARY;

            ui_draw_rounded_card(cx, cy, card_w, card_h, UI_CORNER_RADIUS, COL_BG_PRIMARY, card_border);
            draw_rounded_box_internal(cx, cy, card_w, header_h, UI_CORNER_RADIUS, hdr_fill, card_border, false);

            if (!is_selected) {
                gfx_SetColor(COL_BORDER);
                gfx_HorizLine(cx + 1, cy + header_h - 1, card_w - 2);
            }

            char num_buf[4];
            int num_len = snprintf(num_buf, sizeof(num_buf), "%d", i + 1);
            int num_w = num_len * 5;

            char title_buf[22];
            int max_title_chars = (card_w - 16 - num_w) / 5;
            if (max_title_chars < 1) max_title_chars = 1;
            if (max_title_chars > 20) max_title_chars = 20;

            strncpy(title_buf, state->tabs[i].title, max_title_chars);
            title_buf[max_title_chars] = '\0';
            if ((int)strlen(state->tabs[i].title) > max_title_chars && max_title_chars > 3)
                strcpy(title_buf + max_title_chars - 3, "...");

            draw_mini_text(title_buf, cx + 6, cy + (header_h - 5) / 2, hdr_text);
            draw_mini_text(num_buf, cx + card_w - 5 - num_w, cy + (header_h - 5) / 2, hdr_text);

            draw_tab_card_url(state->tabs[i].url, cx + 6, cy + header_h + 6, card_w - 12);
        }
    }

    draw_vertical_scrollbar(SCREEN_WIDTH - 5, vy + gap_y, vh - (gap_y * 2),
                            2, total_rows, (int)state->tab_scroll_row);
}

static void draw_link_pill(int x, int y, int w, const char *label, const char *url, bool selected) {
    uint8_t fill   = selected ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    uint8_t border = selected ? COL_ACCENT : COL_BORDER;
    ui_draw_rounded_card(x, y, w, 24, UI_CORNER_RADIUS, fill, border);

    gfx_SetTextFGColor(selected ? COL_ACCENT : COL_TEXT_PRIMARY);
    gfx_SetTextBGColor(fill);
    print_fit(label, x + 8, y + 4, w - 16);

    gfx_SetTextFGColor(COL_TEXT_SECONDARY);
    print_fit(url, x + 8, y + 13, w - 16);
}

static void draw_viewport(const BrowserLayout *layout, BrowserState *state) {
    gfx_SetColor((state->focus == FOCUS_TABS || state->home_active) ? COL_BG_OVERVIEW : COL_BG_PRIMARY);
    gfx_FillRectangle(layout->viewport.x, layout->viewport.y, layout->viewport.w, layout->viewport.h);

    if (state->focus == FOCUS_TABS) {
        draw_tabs_overview(layout, state);
        return;
    }

    /* Keep the centered logo visible while the address bar is being edited. */
    if (state->focus == FOCUS_OMNIBAR) {
        if (state->home_active) {
            int center_y = layout->viewport.y + (layout->viewport.h / 2);
            logo_draw_wordmark(SCREEN_WIDTH / 2, center_y);
        }
        state->max_scroll_y = 0;
        return;
    }

    int vy = layout->viewport.y;
    int content_x = 10;
    int content_w = SCREEN_WIDTH - 24;
    int y = vy + 10 - state->scroll_y;
    int content_h = 0;

    if (state->home_active) {
        int center_y = vy + (layout->viewport.h / 2);
        logo_draw_wordmark(SCREEN_WIDTH / 2, center_y);
        const char *hint = "UP: address    MODE: menu";
        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        gfx_SetTextBGColor(COL_BG_OVERVIEW);
        gfx_PrintStringXY(hint, (SCREEN_WIDTH - (int)gfx_GetStringWidth(hint)) / 2, center_y + 28);
        state->max_scroll_y = 0;
    } else if (state->page_type == PAGE_NEW_TAB) {
        /* New tabs intentionally start as a blank page. */
        state->max_scroll_y = 0;
    } else if (state->page_type == PAGE_BOOKMARKS) {
        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_SetTextBGColor(COL_BG_PRIMARY);
        gfx_PrintStringXY("Bookmarks", content_x, y);
        gfx_SetColor(COL_BORDER);
        gfx_HorizLine(content_x, y + 12, content_w);

        if (state->bookmark_count == 0) {
            gfx_SetTextFGColor(COL_TEXT_SECONDARY);
            gfx_PrintStringXY("No bookmarks saved yet.", content_x, y + 22);
            content_h = 44;
        } else {
            for (int i = 0; i < (int)state->bookmark_count; i++) {
                int row_y = y + 18 + (i * 28);
                draw_link_pill(content_x, row_y, content_w,
                               state->bookmarks[i].title,
                               state->bookmarks[i].url,
                               i == (int)state->selected_link);
            }
            content_h = 24 + ((int)state->bookmark_count * 28);
        }
    } else if (state->page_type == PAGE_HISTORY) {
        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_SetTextBGColor(COL_BG_PRIMARY);
        gfx_PrintStringXY("History", content_x, y);
        gfx_SetColor(COL_BORDER);
        gfx_HorizLine(content_x, y + 12, content_w);

        int row = 0;
        for (int i = (int)state->history_count - 1; i >= 0; i--, row++) {
            int row_y = y + 18 + (row * 28);
            draw_link_pill(content_x, row_y, content_w,
                           (i == (int)state->history_index) ? "Current Session Page" : "Visited Page",
                           state->history[i],
                           row == (int)state->selected_link);
        }
        content_h = 24 + ((int)state->history_count * 28);
    } else if (state->page_type == PAGE_TIPLANET) {
        gfx_SetTextFGColor(COL_ACCENT);
        gfx_SetTextBGColor(COL_BG_PRIMARY);
        gfx_PrintStringXY("TI-Planet Community Portal", content_x, y);
        gfx_SetColor(COL_BORDER);
        gfx_HorizLine(content_x, y + 12, content_w);

        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_PrintStringXY("Welcome to TI-Planet on TI-84 Plus CE.", content_x, y + 20);
        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        gfx_PrintStringXY("Browse C/ASM programs, tutorials, and", content_x, y + 32);
        gfx_PrintStringXY("hardware specs optimized for 320x240.", content_x, y + 42);

        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_PrintStringXY("Featured Links (Left/Right + Enter):", content_x, y + 60);

        draw_link_pill(content_x, y + 74, content_w, "Cemetech Developer Hub", "https://cemetech.net", state->selected_link == 0);
        draw_link_pill(content_x, y + 102, content_w, "NETCE Browser Guide", "about:help", state->selected_link == 1);
        draw_link_pill(content_x, y + 130, content_w, "Saved Bookmarks", "chrome://bookmarks", state->selected_link == 2);

        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        gfx_PrintStringXY("End of page - Use Up/Down to scroll.", content_x, y + 164);
        content_h = 186;
    } else if (state->page_type == PAGE_CEMETECH) {
        gfx_SetTextFGColor(COL_ACCENT);
        gfx_SetTextBGColor(COL_BG_PRIMARY);
        gfx_PrintStringXY("Cemetech - TI-84 Plus CE", content_x, y);
        gfx_SetColor(COL_BORDER);
        gfx_HorizLine(content_x, y + 12, content_w);

        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_PrintStringXY("eZ80 Toolchain & GraphX Showcase", content_x, y + 20);
        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        gfx_PrintStringXY("Explore open-source CE libraries, tools,", content_x, y + 32);
        gfx_PrintStringXY("and community forum releases.", content_x, y + 42);

        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_PrintStringXY("Related Pages:", content_x, y + 60);

        draw_link_pill(content_x, y + 74, content_w, "TI-Planet Portal", "https://tiplanet.org", state->selected_link == 0);
        draw_link_pill(content_x, y + 102, content_w, "NETCE Controls & Help", "about:help", state->selected_link == 1);
        draw_link_pill(content_x, y + 130, content_w, "Browsing History", "chrome://history", state->selected_link == 2);
        content_h = 166;
    } else if (state->page_type == PAGE_HELP) {
        gfx_SetTextFGColor(COL_ACCENT);
        gfx_SetTextBGColor(COL_BG_PRIMARY);
        gfx_PrintStringXY("NETCE Browser Controls", content_x, y);
        gfx_SetColor(COL_BORDER);
        gfx_HorizLine(content_x, y + 12, content_w);

        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        static const char *const help_lines[] = {
            "[LINK]: Address Bar   [MODE]: Menu",
            "[F1..F5]: Back, Reload, Home, Tabs, Fwd",
            "[LEFT/RIGHT]: Select Page Links",
            "[UP/DOWN]: Scroll / Select Bookmarks",
            "[ALPHA]: Letters or Digits/Symbols",
            "[CLEAR]: Erase Text, Close or Quit",
            "[DEL]: Delete Text, Bookmark or Tab",
            "In Tabs: [F1] Close, [F2] Close All,",
            "[F5] New, [ENTER] Open"
        };
        for (int i = 0; i < (int)(sizeof(help_lines) / sizeof(help_lines[0])); i++)
            gfx_PrintStringXY(help_lines[i], content_x, y + 19 + i * 11);

        draw_link_pill(content_x, y + 122, content_w, "Try Sample Page: TI-Planet", "https://tiplanet.org", state->selected_link == 0);
        draw_link_pill(content_x, y + 150, content_w, "Try Sample Page: Cemetech", "https://cemetech.net", state->selected_link == 1);
        content_h = 184;
    } else {
        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_SetTextBGColor(COL_BG_PRIMARY);
        print_fit(state->title, content_x, y, content_w);

        gfx_SetColor(COL_BORDER);
        gfx_HorizLine(content_x, y + 12, content_w);

        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        gfx_PrintStringXY("Address:", content_x, y + 20);
        gfx_SetTextFGColor(COL_ACCENT);
        print_fit(state->url, content_x, y + 30, content_w);

        content_h = 48;
    }

    int overflow = content_h - layout->viewport.h;
    state->max_scroll_y = (int16_t)((overflow > 0) ? overflow : 0);
    if (state->scroll_y > state->max_scroll_y) {
        state->scroll_y = state->max_scroll_y;
    }

    if (state->max_scroll_y > 0) {
        draw_vertical_scrollbar(SCREEN_WIDTH - 4, layout->viewport.y + 3, layout->viewport.h - 6,
                                layout->viewport.h, layout->viewport.h + state->max_scroll_y,
                                state->scroll_y);
    }
}

static void draw_status_toast(const BrowserLayout *layout, const BrowserState *state) {
    if (state->status_timer > 0 && state->status_msg[0] != '\0') {
        int msg_w = gfx_GetStringWidth(state->status_msg) + 16;
        int toast_x = (SCREEN_WIDTH - msg_w) / 2;
        int toast_y = layout->navbar.y - 20;
        ui_draw_rounded_card(toast_x, toast_y, msg_w, 16, UI_CORNER_RADIUS, COL_BG_SECONDARY, COL_BORDER);
        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_SetTextBGColor(COL_BG_SECONDARY);
        gfx_PrintStringXY(state->status_msg, toast_x + 8, toast_y + 4);
    }
}

static void draw_menu_dropdown(const BrowserLayout *layout, const BrowserState *state) {
    if (state->focus != FOCUS_MENU) return;

    const int menu_w = 146;
    const int menu_x = SCREEN_WIDTH - UI_PADDING_X - menu_w;
    const int menu_y = layout->header.h + UI_PADDING_Y;
    const int cat_h = 9;
    const int item_h = 18;
    const int separator_h = 3;
    int count = state->home_active ? 4 : 5;
    int menu_h = 8 + (2 * cat_h) + separator_h + (count * item_h);
    ui_draw_rounded_card(menu_x, menu_y, menu_w, menu_h,
                         UI_CORNER_RADIUS, COL_BG_SECONDARY, COL_BORDER);

    bool is_bm = !state->home_active && browser_is_bookmarked(state, state->url);
    const char *labels[5];
    if (state->home_active) {
        labels[0] = state->sync_enabled ? "Autosave: ON" : "Autosave: OFF";
        labels[1] = "New tab";
        labels[2] = "Bookmarks";
        labels[3] = "History";
    } else {
        labels[0] = state->sync_enabled ? "Autosave: ON" : "Autosave: OFF";
        labels[1] = "New tab";
        labels[2] = "Bookmarks";
        labels[3] = is_bm ? "Remove bookmark" : "Bookmark page";
        labels[4] = "History";
    }

    int cur_y = menu_y + 4;
    for (int i = 0; i < count; i++) {
        if (i == 0 || i == 1) {
            if (i > 0) {
                gfx_SetColor(COL_BORDER);
                gfx_HorizLine(menu_x + 6, cur_y + 1, menu_w - 12);
                cur_y += separator_h;
            }
            const char *cat_title = (i == 0) ? "AUTOSAVE" : "BROWSER";
            draw_mini_text(cat_title, menu_x + 8, cur_y + 1, COL_TEXT_SECONDARY);
            cur_y += cat_h;
        }
        bool sel = (i == (int)state->menu_selected);
        if (sel) {
            ui_draw_rounded_card(menu_x + 4, cur_y, menu_w - 8, item_h - 1,
                                 UI_CORNER_RADIUS > 1 ? UI_CORNER_RADIUS - 1 : 1,
                                 COL_BG_ELEVATED, COL_ACCENT);
        }
        gfx_SetTextFGColor(sel ? COL_ACCENT : COL_TEXT_PRIMARY);
        gfx_SetTextBGColor(sel ? COL_BG_ELEVATED : COL_BG_SECONDARY);
        gfx_PrintStringXY(labels[i], menu_x + 9, cur_y + 5);
        cur_y += item_h;
    }
}

void browser_ui_draw(const BrowserLayout *layout, BrowserState *state) {
    draw_viewport(layout, state);
    draw_status_toast(layout, state);
    draw_header(layout, state);
    draw_navbar(layout, state);
    draw_menu_dropdown(layout, state);
}