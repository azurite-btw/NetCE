#include "browser_ui.h"
#include "config.h"
#include "themes.h"
#include "font.h"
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

void ui_draw_rounded_card(int x, int y, int w, int h, int radius, uint8_t fill_col, uint8_t border_col) {
    if (w <= 0 || h <= 0) return;

    int r = radius;
    if (r < 0) r = 0;
    if (r > 4) r = 4;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;

    int prev_inset = r + 1;
    for (int dy = 0; dy < h; dy++) {
        int inset = 0;
        if (dy < r) {
            inset = get_corner_inset(r, dy);
        } else if (dy >= h - r) {
            inset = get_corner_inset(r, h - 1 - dy);
        }

        int row_x = x + inset;
        int row_w = w - (inset * 2);
        if (row_w <= 0) continue;

        bool is_top = (dy == 0);
        bool is_bottom = (dy == h - 1);

        if (is_top || is_bottom) {
            gfx_SetColor(border_col);
            gfx_HorizLine(row_x, y + dy, row_w);
        } else {
            gfx_SetColor(fill_col);
            gfx_HorizLine(row_x, y + dy, row_w);

            gfx_SetColor(border_col);
            /* Not gfx_SetPixel(): its 8-bit y wraps, so rows below the screen would show at the top. */
            gfx_HorizLine(row_x, y + dy, 1);
            gfx_HorizLine(row_x + row_w - 1, y + dy, 1);

            if (dy < r && prev_inset > inset + 1) {
                int step = prev_inset - inset - 1;
                gfx_HorizLine(row_x + 1, y + dy, step);
                gfx_HorizLine(row_x + row_w - 1 - step, y + dy, step);
            } else if (dy >= h - r) {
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

/* A card, row or button. The one selection style: raised fill plus an accent bar. */
static void draw_surface(int x, int y, int w, int h, bool selected) {
    uint8_t fill = selected ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    ui_draw_rounded_card(x, y, w, h, UI_CORNER_RADIUS, fill, fill);
    if (selected) {
        gfx_SetColor(COL_ACCENT);
        gfx_FillRectangle(x + 2, y + 4, 2, h - 8);
    }
}

static void print_color(const char *text, int x, int y, uint8_t fg, uint8_t bg) {
    gfx_SetTextFGColor(fg);
    gfx_SetTextBGColor(bg);
    gfx_PrintStringXY(text, x, y);
}

/* Bold: each character drawn twice, 1 px apart, with 1 px more spacing. Only for the
 * COL_BG_PRIMARY background: on others, the second pass leaves boxes of that color. */
static void print_heading(const char *text, int x, int y) {
    char c[2] = { 0 };
    gfx_SetTextFGColor(COL_TEXT_PRIMARY);
    for (; *text; text++) {
        const char *bold = strchr(BOLD_LETTERS, *text);
        c[0] = bold ? (char)(bold - BOLD_LETTERS + 1) : *text;
        gfx_SetTextBGColor(COL_BG_PRIMARY);
        gfx_PrintStringXY(c, x, y);
        if (!bold) {
            gfx_SetTextBGColor(255); /* GraphX's transparent text color. */
            gfx_PrintStringXY(c, x + 1, y);
        }
        x += (int)gfx_GetCharWidth(c[0]) + 1;
    }
}

static const char *page_glyph(const char *url) {
    switch (browser_page_type(url)) {
        case PAGE_NEW_TAB:   return GLYPH_PAGE;
        case PAGE_BOOKMARKS: return GLYPH_STAR_FILLED;
        case PAGE_HISTORY:   return GLYPH_CLOCK;
        case PAGE_HELP:      return GLYPH_HELP;
        default:             return GLYPH_GLOBE;
    }
}

/* Some icons are narrower than 8 px; center them so they line up in lists. */
static void print_page_icon(const char *url, int x, int y, uint8_t fg, uint8_t bg) {
    const char *glyph = page_glyph(url);
    print_color(glyph, x + (8 - (int)gfx_GetCharWidth(*glyph)) / 2, y, fg, bg);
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

/* Wraps the URL. The card has room for 6 lines; a full-length URL needs about that many. */
static void draw_tab_card_url(const char *url, int x, int y, int w) {
    char line[48];
    for (int row = 0; row < 6 && *url; row++, y += 9) {
        size_t n = 0;
        int line_w = 0;
        while (url[n] && n < sizeof(line) - 1) {
            line_w += (int)gfx_GetCharWidth(url[n]);
            if (line_w > w) break;
            line[n] = url[n];
            n++;
        }
        line[n] = '\0';
        print_color(line, x, y, COL_TEXT_SECONDARY, COL_BG_PRIMARY);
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

    gfx_SetColor(COL_ICON_MUTED);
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

/* A 3x6 arrow with its tip at tip_x, pointing left (dir 1) or right (dir -1). */
static void draw_scroll_arrow(int tip_x, int y, int dir) {
    gfx_SetColor(COL_ACCENT);
    for (int i = 0; i < 3; i++) gfx_VertLine(tip_x + i * dir, y + 2 - i, 2 + i * 2);
}

static int text_width(const char *text, int count) {
    int w = 0;
    for (int i = 0; i < count && text[i]; i++) w += (int)gfx_GetCharWidth(text[i]);
    return w;
}

/* Scrolls only when the cursor gets within 3 characters of hidden text, so it moves freely
 * in between and the fade never dims the character being edited. */
static void update_edit_scroll(BrowserState *state, int max_w) {
    const char *text = state->edit_url;
    int first = state->edit_scroll;
    int cursor = state->cursor_pos;
    if (first > cursor - 3) first = cursor > 3 ? cursor - 3 : 0;
    while (text_width(text + first, cursor + 3 - first) > max_w) first++;
    /* After deleting, use the free space at the end. */
    while (first > 0 && text_width(text + first - 1, MAX_URL_LEN) <= max_w) first--;
    state->edit_scroll = (uint8_t)first;
}

static void draw_header(const BrowserLayout *layout, BrowserState *state) {
    gfx_SetColor(COL_BG_CHROME);
    gfx_FillRectangle(layout->header.x, layout->header.y, layout->header.w, layout->header.h);

    /* The overview keeps the header as a compact, intentional status bar. */
    if (state->focus == FOCUS_TABS) {
        char count_buf[16];
        snprintf(count_buf, sizeof(count_buf), "%u open", (unsigned)state->tab_count);
        int text_y = layout->header.y + (layout->header.h - 8) / 2;
        print_color(GLYPH_TABS " Tabs", CONTENT_X, text_y, COL_TEXT_PRIMARY, COL_BG_CHROME);
        print_color(count_buf, SCREEN_WIDTH - CONTENT_X - (int)gfx_GetStringWidth(count_buf) + 1, text_y,
                    COL_TEXT_SECONDARY, COL_BG_CHROME);
        return;
    }

    draw_surface(layout->tab_badge.x, layout->tab_badge.y,
                 layout->tab_badge.w, layout->tab_badge.h, false);

    char tab_num_str[4];
    if (state->home_active) {
        strcpy(tab_num_str, GLYPH_HOME);
    } else {
        int active_num = state->tab_count == 0 ? 0 : (int)state->active_tab + 1;
        if (active_num > MAX_TABS) active_num = MAX_TABS;
        snprintf(tab_num_str, sizeof(tab_num_str), "%d", active_num);
    }
    int num_w = (int)gfx_GetStringWidth(tab_num_str) - 1;
    print_color(tab_num_str,
                layout->tab_badge.x + (layout->tab_badge.w - num_w) / 2,
                layout->tab_badge.y + (layout->tab_badge.h - 7) / 2,
                COL_TEXT_PRIMARY, COL_BG_SECONDARY);

    bool menu_focused = (state->focus == FOCUS_MENU || state->focus == FOCUS_THEMES);
    uint8_t menu_fill = menu_focused ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    ui_draw_rounded_card(layout->menu_btn.x, layout->menu_btn.y,
                         layout->menu_btn.w, layout->menu_btn.h,
                         UI_CORNER_RADIUS, menu_fill, menu_fill);

    /* Three 2x2 dots, centered as a vertical column. */
    int dot_x = layout->menu_btn.x + layout->menu_btn.w / 2 - 1;
    int dot_y = layout->menu_btn.y + layout->menu_btn.h / 2 - 5;
    gfx_SetColor(menu_focused ? COL_ACCENT : COL_ICON_DEFAULT);
    for (int i = 0; i < 3; i++) gfx_FillRectangle(dot_x, dot_y + i * 4, 2, 2);

    bool omni_focused = (state->focus == FOCUS_OMNIBAR);
    const uint8_t omni_fill = COL_BG_SECONDARY;
    ui_draw_rounded_card(layout->omni_bar.x, layout->omni_bar.y,
                         layout->omni_bar.w, layout->omni_bar.h,
                         UI_CORNER_RADIUS, omni_fill, omni_focused ? COL_ACCENT : omni_fill);

    int text_start_x = layout->omni_bar.x + 8;
    int text_end_x = layout->omni_bar.x + layout->omni_bar.w - 6;
    int text_y = layout->omni_bar.y + (layout->omni_bar.h - 8) / 2;

    if (state->focus == FOCUS_OMNIBAR) {
        /* Input mode badge, 2 px inside the address bar on three sides. */
        const int badge_w = 14;
        const int badge_h = layout->omni_bar.h - 4;
        const int badge_x = layout->omni_bar.x + layout->omni_bar.w - badge_w - 2;
        const int badge_y = layout->omni_bar.y + 2;
        ui_draw_rounded_card(badge_x, badge_y, badge_w, badge_h, 1, COL_BG_ELEVATED, COL_BG_ELEVATED);
        print_color(state->alpha_lock ? GLYPH_LETTERS : GLYPH_DIGITS,
                    badge_x + (badge_w - 6) / 2, badge_y + (badge_h - 8) / 2,
                    COL_TEXT_PRIMARY, COL_BG_ELEVATED);

        text_end_x = badge_x - 8; /* Leaves room for the scroll arrow. */
    }

    gfx_SetTextBGColor(omni_fill);
    if (!omni_focused) {
        if (!state->home_active) {
            bool saved = browser_is_bookmarked(state, state->url);
            text_end_x -= 12;
            print_color(saved ? GLYPH_STAR_FILLED : GLYPH_STAR, text_end_x + 3, text_y,
                        saved ? COL_ACCENT : COL_ICON_MUTED, omni_fill);
        }
        char location_buf[MAX_URL_LEN + 16];
        format_location(state, location_buf, sizeof(location_buf));
        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        print_fit(location_buf, text_start_x, text_y, text_end_x - text_start_x);
        return;
    }

    const int max_w = text_end_x - text_start_x;
    update_edit_scroll(state, max_w);
    const char *text = state->edit_url + state->edit_scroll;
    int cursor_x = text_width(text, state->cursor_pos - state->edit_scroll);

    int n = 0;
    for (int w = 0; text[n]; n++) {
        w += (int)gfx_GetCharWidth(text[n]);
        if (w > max_w) break;
    }

    if (state->edit_url[0] == '\0')
        print_color("Search or type URL", text_start_x, text_y, COL_TEXT_SECONDARY, omni_fill);
    /* Position bar: which part of the text is visible. */
    int total_w = text_width(state->edit_url, MAX_URL_LEN);
    if (total_w > max_w) {
        gfx_SetColor(COL_ICON_MUTED);
        gfx_HorizLine(text_start_x + text_width(state->edit_url, state->edit_scroll) * max_w / total_w,
                      layout->omni_bar.y + layout->omni_bar.h - 3,
                      text_width(text, n) * max_w / total_w);
    }

    /* Arrows point to hidden text, and the two characters next to it fade out. */
    const int arrow_y = layout->omni_bar.y + (layout->omni_bar.h - 6) / 2;
    if (text != state->edit_url) draw_scroll_arrow(layout->omni_bar.x + 3, arrow_y, 1);
    if (text[n]) draw_scroll_arrow(text_end_x + 5, arrow_y, -1);
    char c[2] = { 0 };
    for (int i = 0, x = text_start_x; i < n; i++) {
        int edge = 2;
        if (text != state->edit_url && i < edge) edge = i;
        if (text[n] && n - 1 - i < edge) edge = n - 1 - i;
        c[0] = text[i];
        print_color(c, x, text_y, edge == 0 ? COL_FADE_FAR : edge == 1 ? COL_FADE_NEAR : COL_TEXT_PRIMARY, omni_fill);
        x += (int)gfx_GetCharWidth(text[i]);
    }
    gfx_SetColor(COL_ACCENT);
    gfx_VertLine(text_start_x + cursor_x - 1, layout->omni_bar.y + 3, layout->omni_bar.h - 6);
}

static void draw_navbar(const BrowserLayout *layout, const BrowserState *state) {
    bool in_tabs = (state->focus == FOCUS_TABS);
    gfx_SetColor(COL_BG_CHROME);
    gfx_FillRectangle(layout->navbar.x, layout->navbar.y, layout->navbar.w, layout->navbar.h);

    char tabs_label[14];
    snprintf(tabs_label, sizeof(tabs_label), GLYPH_TABS " Tabs (%u)", (unsigned)state->tab_count);

    const char *labels[5] = {
        in_tabs ? GLYPH_CLOSE " Close" : GLYPH_BACK " Back",
        in_tabs ? GLYPH_TRASH " Clear" : GLYPH_RELOAD " Reload",
        GLYPH_HOME " Home",
        tabs_label,
        in_tabs ? GLYPH_PLUS " New" : "Forward " GLYPH_FORWARD
    };
    /* Buttons that would do nothing are greyed out. */
    const bool enabled[5] = {
        in_tabs ? state->tab_count > 0 : browser_can_go_back(state),
        in_tabs ? state->tab_count > 0 : !state->home_active,
        in_tabs || !state->home_active,
        true,
        in_tabs ? state->tab_count < MAX_TABS : browser_can_go_forward(state)
    };

    for (int i = 0; i < 5; i++) {
        const UIRect *slot = &layout->nav_slots[i];
        int label_w = (int)gfx_GetStringWidth(labels[i]) - 1;
        uint8_t color = !enabled[i] ? COL_BORDER : (in_tabs && i == 3) ? COL_ACCENT : COL_ICON_DEFAULT;
        print_color(labels[i], slot->x + (slot->w - label_w) / 2, slot->y + (slot->h - 8) / 2,
                    color, COL_BG_CHROME);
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
        const char *empty_hint = "Press GRAPH to open one";
        int title_w = gfx_GetStringWidth(empty_title);
        int hint_w = gfx_GetStringWidth(empty_hint);
        int center_y = vy + (vh / 2);
        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        gfx_SetTextBGColor(COL_BG_PRIMARY);
        gfx_PrintStringXY(empty_title, (SCREEN_WIDTH - title_w) / 2, center_y - 10);
        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        gfx_PrintStringXY(empty_hint, (SCREEN_WIDTH - hint_w) / 2, center_y + 3);
        return;
    }

    int right_margin = gap_x;
    int card_w = (SCREEN_WIDTH - gap_x - gap_x - right_margin) / cols;
    int card_h = (vh - (gap_y * 3)) / 2;
    const int header_h = 15;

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

            uint8_t border   = is_selected ? COL_ACCENT : COL_BORDER;
            uint8_t hdr_fill = is_selected ? COL_ACCENT : COL_BG_SECONDARY;
            uint8_t hdr_text = is_selected ? COL_BG_PRIMARY : COL_TEXT_PRIMARY;

            /* A title strip on a page-colored card. The strip's rounded bottom is painted over. */
            ui_draw_rounded_card(cx, cy, card_w, card_h, UI_CORNER_RADIUS, COL_BG_PRIMARY, border);
            ui_draw_rounded_card(cx, cy, card_w, header_h + UI_CORNER_RADIUS, UI_CORNER_RADIUS, hdr_fill, border);
            gfx_SetColor(COL_BG_PRIMARY);
            gfx_FillRectangle(cx + 1, cy + header_h, card_w - 2, UI_CORNER_RADIUS);
            gfx_SetColor(border);
            gfx_HorizLine(cx + 1, cy + header_h - 1, card_w - 2);

            char num_buf[4];
            snprintf(num_buf, sizeof(num_buf), "%d", i + 1);
            int num_w = (int)gfx_GetStringWidth(num_buf);

            int hdr_y = cy + (header_h - 7) / 2;
            print_page_icon(state->tabs[i].url, cx + 6, hdr_y, hdr_text, hdr_fill);
            print_fit(state->tabs[i].title, cx + 17, hdr_y, card_w - 28 - num_w);
            gfx_PrintStringXY(num_buf, cx + card_w - 5 - num_w, hdr_y);

            draw_tab_card_url(state->tabs[i].url, cx + 6, cy + header_h + 6, card_w - 11);
        }
    }

    draw_vertical_scrollbar(SCREEN_WIDTH - 5, vy + gap_y, vh - (gap_y * 2),
                            2, total_rows, (int)state->tab_scroll_row);
}

static void draw_link_row(int y, const char *label, const char *url, bool selected) {
    const int text_x = CONTENT_X + 24;
    const int text_w = CONTENT_W - 44;
    uint8_t fill = selected ? COL_BG_ELEVATED : COL_BG_SECONDARY;
    draw_surface(CONTENT_X, y, CONTENT_W, ROW_H, selected);

    print_page_icon(url, CONTENT_X + 10, y + 8, selected ? COL_ACCENT : COL_TEXT_SECONDARY, fill);
    gfx_SetTextFGColor(COL_TEXT_PRIMARY);
    print_fit(label, text_x, y + 4, text_w);
    /* Secondary text is too faint on the raised fill. */
    if (!selected) gfx_SetTextFGColor(COL_TEXT_SECONDARY);
    print_fit(url, text_x, y + 13, text_w);
}

static void print_lines(const char *const *lines, int count, int y) {
    for (int i = 0; i < count; i++)
        print_color(lines[i], CONTENT_X, y + i * 10, COL_TEXT_SECONDARY, COL_BG_PRIMARY);
}

static void draw_viewport(const BrowserLayout *layout, BrowserState *state) {
    gfx_SetColor(COL_BG_PRIMARY);
    gfx_FillRectangle(layout->viewport.x, layout->viewport.y, layout->viewport.w, layout->viewport.h);

    if (state->focus == FOCUS_TABS) {
        draw_tabs_overview(layout, state);
        return;
    }

    int vy = layout->viewport.y;
    int y = vy + 8 - state->scroll_y;
    int list_y = vy + LIST_TOP - state->scroll_y;
    int content_h = 0; /* From the viewport top, including the bottom margin. */

    if (state->home_active) {
        int center_y = vy + (layout->viewport.h / 2);
        logo_draw_wordmark(SCREEN_WIDTH / 2, center_y);
        const char *hint = "UP: address    MODE: menu";
        gfx_SetTextFGColor(COL_TEXT_SECONDARY);
        gfx_SetTextBGColor(COL_BG_PRIMARY);
        gfx_PrintStringXY(hint, (SCREEN_WIDTH - (int)gfx_GetStringWidth(hint)) / 2, center_y + 28);
        state->max_scroll_y = 0;
    } else if (state->page_type == PAGE_NEW_TAB) {
        /* New tabs intentionally start as a blank page. */
        state->max_scroll_y = 0;
    } else if (state->page_type == PAGE_BOOKMARKS) {
        print_heading("Bookmarks", CONTENT_X, y);
        for (int i = 0; i < (int)state->bookmark_count; i++)
            draw_link_row(list_y + i * ROW_PITCH, state->bookmarks[i].title, state->bookmarks[i].url,
                          i == (int)state->selected_link);
        if (state->bookmark_count == 0)
            print_color("Open a page, then press MODE to bookmark it.", CONTENT_X, list_y,
                        COL_TEXT_SECONDARY, COL_BG_PRIMARY);
        content_h = LIST_TOP + (int)state->bookmark_count * ROW_PITCH + 4;
    } else if (state->page_type == PAGE_HISTORY) {
        print_heading("History", CONTENT_X, y);
        int row = 0;
        for (int i = (int)state->history_count - 1; i >= 0; i--, row++) {
            int row_y = list_y + row * ROW_PITCH;
            bool selected = (row == (int)state->selected_link);
            char title[MAX_TITLE_LEN];
            browser_title_from_url(title, state->history[i]);
            draw_link_row(row_y, title, state->history[i], selected);
            if (i == (int)state->history_index)
                print_color(GLYPH_DOT, CONTENT_X + CONTENT_W - 12, row_y + 8, COL_ACCENT,
                            selected ? COL_BG_ELEVATED : COL_BG_SECONDARY);
        }
        content_h = LIST_TOP + (int)state->history_count * ROW_PITCH + 4;
    } else if (state->page_type == PAGE_TIPLANET) {
        static const char *const intro[] = {
            "Welcome to TI-Planet on TI-84 Plus CE. Browse",
            "C/ASM programs, tutorials and hardware specs."
        };
        print_heading("TI-Planet Community Portal", CONTENT_X, y);
        print_lines(intro, 2, y + 16);
        print_color("Featured links", CONTENT_X, y + 44, COL_TEXT_PRIMARY, COL_BG_PRIMARY);
        draw_link_row(y + 56, "Cemetech Developer Hub", "https://cemetech.net", state->selected_link == 0);
        draw_link_row(y + 84, "NetCE Browser Guide", "about:help", state->selected_link == 1);
        draw_link_row(y + 112, "Saved Bookmarks", "chrome://bookmarks", state->selected_link == 2);
        content_h = 152;
    } else if (state->page_type == PAGE_CEMETECH) {
        static const char *const intro[] = {
            "eZ80 toolchain and GraphX showcase. Explore open-",
            "source CE libraries, tools and forum releases."
        };
        print_heading("Cemetech - TI-84 Plus CE", CONTENT_X, y);
        print_lines(intro, 2, y + 16);
        print_color("Related pages", CONTENT_X, y + 44, COL_TEXT_PRIMARY, COL_BG_PRIMARY);
        draw_link_row(y + 56, "TI-Planet Portal", "https://tiplanet.org", state->selected_link == 0);
        draw_link_row(y + 84, "NetCE Controls & Help", "about:help", state->selected_link == 1);
        draw_link_row(y + 112, "Browsing History", "chrome://history", state->selected_link == 2);
        content_h = 152;
    } else if (state->page_type == PAGE_HELP) {
        static const char *const keys[] = {
            "LINK", "MODE", "F1 to F5", "UP/DOWN", "ENTER", "ALPHA", "CLEAR", "DEL", "In Tabs"
        };
        static const char *const actions[] = {
            "Address bar",
            "Menu",
            "Bottom bar buttons",
            "Select links or scroll",
            "Open link or address",
            "Letters or digits/symbols",
            "Erase text, close or quit",
            "Delete text, bookmark or tab",
            "F1 close, F2 twice close all, F5 new"
        };
        print_heading("NetCE Browser Controls", CONTENT_X, y);
        for (int i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); i++) {
            print_color(keys[i], CONTENT_X, y + 16 + i * 11, COL_TEXT_PRIMARY, COL_BG_PRIMARY);
            print_color(actions[i], CONTENT_X + 64, y + 16 + i * 11, COL_TEXT_SECONDARY, COL_BG_PRIMARY);
        }
        draw_link_row(y + 120, "Try Sample Page: TI-Planet", "https://tiplanet.org", state->selected_link == 0);
        draw_link_row(y + 148, "Try Sample Page: Cemetech", "https://cemetech.net", state->selected_link == 1);
        content_h = 188;
    } else {
        print_heading(state->title, CONTENT_X, y);
        print_color("Address", CONTENT_X, y + 16, COL_TEXT_SECONDARY, COL_BG_PRIMARY);
        gfx_SetTextFGColor(COL_TEXT_PRIMARY);
        print_fit(state->url, CONTENT_X, y + 26, CONTENT_W);
        content_h = 48;
    }

    int overflow = content_h - layout->viewport.h;
    state->max_scroll_y = (int16_t)((overflow > 0) ? overflow : 0);
    if (state->scroll_y > state->max_scroll_y) {
        state->scroll_y = state->max_scroll_y;
    }

    if (state->max_scroll_y > 0) {
        draw_vertical_scrollbar(SCREEN_WIDTH - 5, layout->viewport.y + 4, layout->viewport.h - 8,
                                layout->viewport.h, layout->viewport.h + state->max_scroll_y,
                                state->scroll_y);
    }
}

/* Replaces the address bar for a moment, so it never covers the page and no menu covers it. */
static void draw_status_toast(const BrowserLayout *layout, const BrowserState *state) {
    if (state->status_timer == 0) return;
    const UIRect *bar = &layout->omni_bar;
    int text_w = (int)gfx_GetStringWidth(state->status_msg) - 1;
    int w = state->focus == FOCUS_TABS ? text_w + 16 : bar->w; /* The overview has no address bar. */
    int x = state->focus == FOCUS_TABS ? (SCREEN_WIDTH - w) / 2 : bar->x;
    ui_draw_rounded_card(x, bar->y, w, bar->h, UI_CORNER_RADIUS, COL_BG_ELEVATED, COL_BORDER);
    print_color(state->status_msg, x + (w - text_w) / 2, bar->y + 4, COL_TEXT_PRIMARY, COL_BG_ELEVATED);
}

static void draw_menu_dropdown(const BrowserLayout *layout, const BrowserState *state) {
    if (state->focus != FOCUS_MENU) return;

    const int menu_w = DROPDOWN_W;
    const int menu_x = SCREEN_WIDTH - UI_PADDING_X - menu_w;
    const int menu_y = layout->header.h + UI_PADDING_Y;
    const int cat_h = 12;
    const int item_h = 16;
    const int separator_h = 4;
    int count = state->home_active ? 5 : 6;
    int menu_h = 8 + (2 * cat_h) + separator_h + (count * item_h);
    ui_draw_rounded_card(menu_x, menu_y, menu_w, menu_h,
                         UI_CORNER_RADIUS, COL_BG_SECONDARY, COL_BORDER);

    const char *labels[6];
    int n = 0;
    labels[n++] = state->sync_enabled ? "Autosave: ON" : "Autosave: OFF";
    labels[n++] = "Theme";
    labels[n++] = "New tab";
    labels[n++] = "Bookmarks";
    if (!state->home_active)
        labels[n++] = browser_is_bookmarked(state, state->url) ? "Remove bookmark" : "Bookmark page";
    labels[n++] = "History";

    int cur_y = menu_y + 4;
    for (int i = 0; i < count; i++) {
        if (i == 0 || i == 2) {
            if (i > 0) cur_y += separator_h;
            const char *cat_title = (i == 0) ? "Settings" : "Browser";
            print_color(cat_title, menu_x + 12, cur_y + 2, COL_TEXT_SECONDARY, COL_BG_SECONDARY);
            cur_y += cat_h;
        }
        bool sel = (i == (int)state->menu_selected);
        draw_surface(menu_x + 4, cur_y, menu_w - 8, item_h, sel);
        print_color(labels[i], menu_x + 12, cur_y + 4, COL_TEXT_PRIMARY,
                    sel ? COL_BG_ELEVATED : COL_BG_SECONDARY);
        cur_y += item_h;
    }
}

static void draw_theme_selector(const BrowserLayout *layout, const BrowserState *state) {
    if (state->focus != FOCUS_THEMES) return;

    const int w = DROPDOWN_W;
    const int x = SCREEN_WIDTH - UI_PADDING_X - w;
    int y = layout->header.h + UI_PADDING_Y;
    ui_draw_rounded_card(x, y, w, 8 + 12 + THEME_COUNT * 16, UI_CORNER_RADIUS, COL_BG_SECONDARY, COL_BORDER);
    print_color("Theme", x + 12, y + 6, COL_TEXT_SECONDARY, COL_BG_SECONDARY);

    y += 16;
    for (int i = 0; i < THEME_COUNT; i++, y += 16) {
        bool sel = (i == (int)state->theme);
        draw_surface(x + 4, y, w - 8, 16, sel);
        print_color(theme_names[i], x + 12, y + 4, COL_TEXT_PRIMARY, sel ? COL_BG_ELEVATED : COL_BG_SECONDARY);

        /* Page color with a text and an accent square on it. */
        gfx_SetColor(COL_SWATCHES + i * 3);
        gfx_FillRectangle(x + w - 28, y + 4, 16, 8);
        gfx_SetColor(COL_SWATCHES + i * 3 + 1);
        gfx_FillRectangle(x + w - 25, y + 6, 4, 4);
        gfx_SetColor(COL_SWATCHES + i * 3 + 2);
        gfx_FillRectangle(x + w - 19, y + 6, 4, 4);
    }
}

void browser_ui_draw(const BrowserLayout *layout, BrowserState *state) {
    /* Typing changes only the header, so redraw just that and keep the page. */
    static uint8_t header_draws;
    if (state->focus == FOCUS_OMNIBAR) {
        if (header_draws == 1) gfx_BlitScreen(); /* The back buffer still holds an older page. */
        if (header_draws < 2) header_draws++;
        if (header_draws > 1) {
            draw_header(layout, state);
            draw_status_toast(layout, state);
            return;
        }
    } else {
        header_draws = 0;
    }

    themes_apply(state->theme);
    draw_viewport(layout, state);
    draw_header(layout, state);
    draw_navbar(layout, state);
    draw_status_toast(layout, state);
    draw_menu_dropdown(layout, state);
    draw_theme_selector(layout, state);
}