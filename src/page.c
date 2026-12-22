#include "page.h"
#include "config.h"
#include "font.h"
#include "images.h"
#include <string.h>

#define TEXT_SIZE 10240
#define MAX_LINKS 160
#define MAX_LINES 2500 /* Keeps scroll positions within 16 bits. */

IN_PROGRAM static char text[TEXT_SIZE]; /* Lines from the start, link addresses from the end. */
static struct { uint16_t line, href; } links[MAX_LINKS];
static uint8_t link_count;
static int pos, line_start, line_w, lines, hrefs;
static bool full, bold, pre, gap, bullet, space, last_blank;
static bool in_link, link_has_text;
static uint8_t indent;

static void set_style(bool continues_link) {
    int level = indent > 3 ? 3 : indent;
    text[line_start] = (char)(LINE_STYLE | (bold ? LINE_BOLD : 0) | (continues_link ? LINE_IN_LINK : 0) | level << 2);
}

void page_clear(void) {
    pos = 1;
    line_start = line_w = lines = 0;
    hrefs = TEXT_SIZE;
    link_count = indent = 0;
    full = bold = pre = gap = bullet = space = in_link = link_has_text = false;
    last_blank = true;
    set_style(false);
    text[pos] = '\0';
}

static void check_full(void) {
    if (pos + 8 > hrefs || lines >= MAX_LINES) full = true;
}

static void new_line(void) {
    /* A link starts on the line of its first text. */
    bool move_link = in_link && !link_has_text && text[pos - 1] == LINK_START;
    if (move_link) text[--pos] = '\0';
    last_blank = line_w == 0;
    line_start = ++pos;
    lines++;
    line_w = 0;
    space = false;
    set_style(in_link && !move_link);
    pos++;
    if (move_link) {
        links[link_count - 1].line = (uint16_t)lines;
        text[pos++] = LINK_START;
    }
    text[pos] = '\0';
    check_full();
}

/* Moves the last word to a new line. */
static void wrap(void) {
    int at = pos;
    while (--at > line_start && (text[at] != ' ' || text[at - 1] == LINK_START)) {}
    if (at <= line_start) {
        new_line();
        return;
    }
    bool continues = (text[line_start] & LINE_IN_LINK) != 0;
    for (int i = line_start + 1; i < at; i++) {
        if (text[i] == LINK_START) continues = true;
        else if (text[i] == LINK_END) continues = false;
    }
    text[at++] = '\0';
    memmove(text + at + 1, text + at, (size_t)(pos - at + 1));
    pos++;
    lines++;
    line_start = at;
    last_blank = false;
    set_style(continues);
    line_w = 0;
    int moved = link_count;
    for (int i = at + 1; i < pos; i++) {
        if (text[i] == LINK_START) links[--moved].line = (uint16_t)lines;
        else if (text[i] != LINK_END) line_w += font_char_width(text[i], bold);
    }
    check_full();
}

static int max_line_w(void) {
    return CONTENT_W - LINE_INDENT(text[line_start]) * PAGE_INDENT;
}

/* Returns false if the page is full. */
static bool emit(char c) {
    int w = font_char_width(c, bold);
    while (line_w + w > max_line_w() && !full) wrap();
    if (full) return false;
    text[pos++] = c;
    text[pos] = '\0';
    line_w += w;
    check_full();
    return true;
}

/* Adds what was waiting for the next text. */
static void before_text(void) {
    if (line_w == 0) {
        if (gap && !last_blank) new_line();
        gap = space = false;
        if (bullet) {
            emit(GLYPH_DOT[0]);
            emit(' ');
        }
        bullet = false;
    } else if (space) {
        space = false;
        bool link_starts = page_link_is_empty() && text[pos - 1] == LINK_START;
        if (!link_starts) {
            emit(' ');
        } else if (line_w + font_char_width(' ', bold) > max_line_w()) {
            new_line();
        } else { /* The space goes before the link. */
            text[--pos] = '\0';
            emit(' ');
            text[pos++] = LINK_START;
            text[pos] = '\0';
        }
    }
}

void page_put(char c) {
    if (full) return;
    if (pre && c == '\n') {
        new_line();
    } else if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
        if (!pre) {
            space = line_w > 0 && text[pos - 1] != ' ';
        } else if (c != '\r') {
            before_text();
            emit(' ');
        }
    } else if ((uint8_t)c > ' ' && (uint8_t)c < 127) {
        before_text();
        if (emit(c)) link_has_text = true;
    }
}

void page_break(bool want_gap) {
    if (full) return;
    if (line_w > 0) new_line();
    if (want_gap) gap = true;
    space = false;
}

void page_br(void) {
    page_break(line_w == 0);
}

void page_bullet(void) {
    page_break(false);
    bullet = true;
}

static void update_style(void) {
    if (line_w == 0) set_style((text[line_start] & LINE_IN_LINK) != 0);
}

void page_set_bold(bool value) {
    bold = value;
    update_style();
}

void page_set_pre(bool value) {
    pre = value;
}

int page_indent(int change) {
    if (change < 0 && indent == 0) return 0;
    indent = (uint8_t)(indent + change);
    update_style();
    return indent;
}

void page_image(int w, int h) {
    if (full) return;
    int image = images_add(w, h);
    if (image < 0) return;
    bool move_link = page_link_is_empty() && text[pos - 1] == LINK_START; /* Below the image. */
    if (move_link) {
        text[--pos] = '\0';
        in_link = false;
    }
    page_break(false);
    if (gap && !last_blank) new_line();
    gap = false;
    images_set_line(image, lines);
    for (h += 4; h > 0 && !full; h -= PAGE_LINE_H) new_line(); /* With a margin. */
    if (!move_link) return;
    if (full) {
        link_count--;
        return;
    }
    links[link_count - 1].line = (uint16_t)lines;
    text[pos++] = LINK_START;
    text[pos] = '\0';
    in_link = true;
}

void page_link(const char *href) {
    size_t size = strlen(href) + 1;
    page_link_end();
    if (full) return;
    before_text();
    if (full || link_count == MAX_LINKS || pos + (int)size + 16 > hrefs) return;
    hrefs -= (int)size;
    memcpy(text + hrefs, href, size);
    links[link_count].line = (uint16_t)lines;
    links[link_count++].href = (uint16_t)hrefs;
    text[pos++] = LINK_START;
    text[pos] = '\0';
    in_link = true;
    link_has_text = false;
}

void page_link_end(void) {
    if (!in_link) return;
    in_link = false;
    if (!link_has_text && text[pos - 1] == LINK_START) {
        hrefs += (int)strlen(text + hrefs) + 1;
        link_count--;
        text[--pos] = '\0';
    } else if (pos == line_start + 1) {
        set_style(false);
    } else {
        text[pos++] = LINK_END; /* check_full() leaves room for this. */
        text[pos] = '\0';
    }
}

bool page_link_is_empty(void) {
    return in_link && !link_has_text;
}

bool page_full(void) {
    return full;
}

int page_lines(void) {
    return line_w > 0 ? lines + 1 : lines;
}

const char *page_line(int line) {
    const char *p = text;
    while (line-- > 0) p += strlen(p) + 1;
    return p;
}

int page_links(void) {
    return link_count;
}

int page_link_line(int link) {
    return links[link].line;
}

const char *page_link_href(int link) {
    return text + links[link].href;
}
