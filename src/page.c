#include "page.h"
#include "browser_state.h"
#include "config.h"
#include "font.h"
#include "images.h"
#include <string.h>

#define TEXT_SIZE 10048
#define MAX_LINKS 160
#define TYPING_ROOM 256 /* Kept free on pages with text fields, even if the page is too long. */
#define SAME_LINKS 8 /* How far apart links can be to share their address. */
#define MAX_LINES 2500 /* Keeps scroll positions within 16 bits. */

/* Lines from the start, link addresses from the end. */
#ifdef NETCE_APP
static char *text;

bool page_init(void) {
    text = user_memory_take(TEXT_SIZE);
    return text != NULL;
}
#else
IN_PROGRAM static char text[TEXT_SIZE];
#endif
static struct { uint16_t line, href; } links[MAX_LINKS];
static uint8_t link_count;
static int pos, line_start, line_w, lines, hrefs, typing_room;
static int column, column_start; /* Its x, or 0 for none, and where its text starts in the current line. */
static bool full, heading, bold, dim, quote, pre, gap, bullet, space, last_blank;
static bool in_link, link_has_text, in_button, shared_href;
static uint8_t indent;

static void set_style(bool continues_link) {
    int level = indent > 3 ? 3 : indent;
    text[line_start] = (char)((heading ? 0 : LINE_STYLE) | (bold ? LINE_BOLD : 0) | (continues_link ? LINE_IN_LINK : 0) | level << 2 |
                              (dim ? LINE_DIM : 0) | (quote ? LINE_QUOTE : 0));
}

static void start_column(int at) {
    text[at] = COLUMN;
    text[at + 1] = (char)(column / 4 + 33);
    column_start = at + 2;
    line_w = column;
}

void page_clear(void) {
    pos = 1;
    line_start = line_w = lines = typing_room = 0;
    hrefs = TEXT_SIZE;
    link_count = indent = 0;
    column = 0;
    full = heading = bold = dim = quote = pre = gap = bullet = space = in_link = link_has_text = false;
    last_blank = true;
    set_style(false);
    text[pos] = '\0';
}

static void check_full(void) {
    if (pos + 12 + typing_room > hrefs || lines >= MAX_LINES) full = true;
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
    if (column) {
        start_column(pos);
        pos += 2;
    }
    if (move_link) {
        links[link_count - 1].line = (uint16_t)lines;
        text[pos++] = LINK_START;
    }
    text[pos] = '\0';
    check_full();
}

/* Moves the last word to a new line. */
static void wrap(void) {
    const int first = column ? column_start - 1 : line_start;
    const int added = column ? 3 : 1;
    int at = pos;
    while (--at > first && (text[at] != ' ' || text[at - 1] == LINK_START)) {}
    if (at <= first) {
        new_line();
        return;
    }
    bool continues = (text[line_start] & LINE_IN_LINK) != 0;
    for (int i = line_start + 1; i < at; i++) {
        if (text[i] == LINK_START) continues = true;
        else if (text[i] == LINK_END) continues = false;
    }
    text[at++] = '\0';
    memmove(text + at + added, text + at, (size_t)(pos - at + 1));
    pos += added;
    lines++;
    line_start = at;
    last_blank = false;
    set_style(continues);
    line_w = 0;
    if (column) start_column(at + 1);
    int moved = link_count;
    for (int i = at + added; i < pos; i++) {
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
        if (line_w + font_char_width(' ', bold) > max_line_w()) {
            new_line(); /* emit() would move the last word too. */
        } else if (page_link_is_empty() && text[pos - 1] == LINK_START) { /* The space goes before the link. */
            text[--pos] = '\0';
            emit(' ');
            text[pos++] = LINK_START;
            text[pos] = '\0';
        } else {
            emit(' ');
        }
    }
}

void page_put(char c) {
    if (full) return;
    if (pre && c == '\n') {
        new_line();
    } else if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
        if (!pre) {
            space = line_w > 0 && text[pos - 1] != ' ' && !(column && pos == column_start);
        } else if (c != '\r') {
            before_text();
            emit(' ');
        }
    } else if ((uint8_t)c > ' ' && (uint8_t)c < 127) {
        before_text();
        if (in_button && page_link_is_empty()) emit(BUTTON_PAD);
        if (emit(c)) link_has_text = true;
    }
}

/* The same as page_put() for each character, but much faster. Ends before any text that it leaves to page_put(). */
HOT size_t page_put_run(const char *data, size_t len) {
    if (full || line_w == 0 || space || bold || in_button || pre || (column && pos == column_start)) return 0;
    if ((uint8_t)text[pos - 1] <= ' ' || (uint8_t)text[pos - 1] >= 127) return 0;
    const int room = hrefs - typing_room - 12 - pos;
    if (room <= 0) return 0;
    if (len > (size_t)room) len = (size_t)room;
    const char *from = data, *end = data + len;
    char *to = text + pos;
    int left = max_line_w() - line_w;
    while (from < end) {
        char c = *from;
        const bool gap = c == ' ';
        if (gap) { /* Only with the character after it, because the line may end here. */
            if (from + 1 == end) break;
            c = from[1];
        }
        if (c <= ' ' || c >= 127 || c == '<' || c == '&') break;
        int w = font_char_width(c, false);
        if (gap) w += font_char_width(' ', false);
        if (w > left) break;
        left -= w;
        if (gap) *to++ = *from++;
        *to++ = c;
        from++;
    }
    if (from == data) return 0;
    *to = '\0';
    pos = (int)(to - text);
    line_w = max_line_w() - left;
    link_has_text = true;
    return (size_t)(from - data);
}

void page_break(bool want_gap) {
    if (full) return;
    column = 0;
    if (line_w > 0) new_line();
    if (want_gap) gap = true;
    space = false;
}

void page_br(void) {
    if (full) return;
    if (column) new_line();
    else page_break(line_w == 0);
}

void page_rule(void) {
    if (full) return;
    column = 0;
    if (gap && !last_blank && line_w == 0) new_line();
    text[line_start] |= LINE_RULE;
    new_line();
    gap = false;
}

void page_column(int x) {
    if (full) return;
    if (x < 4 || x + 8 > max_line_w()) {
        page_put(' ');
        return;
    }
    column = 0;
    if (line_w == 0 && gap && !last_blank) new_line();
    gap = space = false;
    if (line_w > x - 2) new_line(); /* The text before it was too long. */
    if (full) return;
    column = x;
    bool move_link = page_link_is_empty() && text[pos - 1] == LINK_START;
    if (move_link) pos--;
    start_column(pos);
    pos += 2;
    if (move_link) text[pos++] = LINK_START;
    text[pos] = '\0';
    check_full();
}

void page_row(void) {
    if (full) return;
    column = 0;
    gap = bullet = false;
    new_line();
    page_set_heading(false);
}

void page_bullet(void) {
    page_break(false);
    bullet = true;
}

static void update_style(void) {
    if (line_w == 0) set_style((text[line_start] & LINE_IN_LINK) != 0);
}

void page_set_bold(bool value) {
    if (line_w > 0) return; /* As in a table with a heading in the middle of a row. */
    bold = value;
    heading = false;
    update_style();
}

void page_set_heading(bool value) {
    if (line_w > 0) return;
    heading = bold = value;
    update_style();
}

void page_set_dim(bool value) {
    dim = value;
    update_style();
}

void page_set_quote(bool value) {
    if (value && gap && !last_blank) { /* The empty line is not part of the quote. */
        new_line();
        gap = false;
    }
    quote = value;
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

void page_image(int w, int h, int x) {
    if (full) return;
    int image = images_add(w, h);
    if (image < 0) return;
    if (x) {
        images_place(image, lines, x - 1);
        return;
    }
    bool move_link = page_link_is_empty() && text[pos - 1] == LINK_START; /* Below the image. */
    if (move_link) {
        text[--pos] = '\0';
        in_link = false;
    }
    page_break(false);
    if (gap && !last_blank) new_line();
    gap = false;
    images_place(image, lines, 0);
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
    if (full || link_count == MAX_LINKS || pos + (int)size + 16 + typing_room > hrefs) return;
    int same = (uint8_t)href[0] >= PART_END ? link_count : 0; /* Fields have their own. */
    while (--same >= 0 && link_count - same <= SAME_LINKS && strcmp(page_link_href(same), href) != 0) {}
    shared_href = same >= 0 && link_count - same <= SAME_LINKS;
    if (!shared_href) {
        hrefs -= (int)size;
        memcpy(text + hrefs, href, size);
    }
    links[link_count].line = (uint16_t)lines;
    links[link_count].href = shared_href ? links[same].href : (uint16_t)hrefs;
    link_count++;
    text[pos++] = LINK_START;
    text[pos] = '\0';
    in_link = true;
    link_has_text = false;
    in_button = page_field_type(link_count - 1) == FIELD_BUTTON;
}

void page_link_end(void) {
    if (!in_link) return;
    if (in_button && link_has_text && line_w > 0) emit(BUTTON_PAD);
    in_link = false;
    if (!link_has_text && text[pos - 1] == LINK_START) {
        if (!shared_href) hrefs += (int)strlen(text + hrefs) + 1;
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

bool page_line_is_empty(void) {
    return line_w == 0;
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

int page_heading(int line, int dir) {
    int found = -1;
    bool in_heading = false; /* It can have several lines. */
    const char *p = text;
    for (int i = 0; i < page_lines(); i++, p += strlen(p) + 1) {
        bool is_heading = !(*p & LINE_STYLE) && p[1];
        if (is_heading && !in_heading) {
            if (dir > 0 ? i > line : i < line) found = i;
            if (dir > 0 && found >= 0) break;
        }
        in_heading = is_heading;
    }
    return found;
}

char lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

/* Returns how many bytes of the page match all words, or 0. */
static int match_length(const char *start, const char *words) {
    const char *p = start;
    for (; *words; p++) {
        char c = *p;
        if (c == LINK_START || c == LINK_END) continue;
        if (c == '\0' || c == COLUMN) { /* One more byte belongs to each of these. */
            if (++p >= text + pos) return 0;
            c = ' ';
        }
        if (lower(c) != lower(*words++)) return 0;
    }
    return (int)(p - start);
}

void page_find(const char *words, int dir, PageMatch *match) {
    const int old_line = match->line, old_start = match->start;
    const char first = lower(words[0]);
    const char *p = text;
    bool wrapped = true; /* The match is not on the wanted side of the old one. */
    int count = 0;
    for (int line = 0; line < page_lines(); line++, p += strlen(p) + 1) {
        for (int i = 1; p[i]; i++) {
            if (p[i] == COLUMN) {
                i++;
                continue;
            }
            if (lower(p[i]) != first) continue;
            int length = match_length(p + i, words);
            if (!length) continue;
            count++;
            bool after = line > old_line || (line == old_line && i > old_start);
            bool before = line < old_line || (line == old_line && i < old_start);
            bool wanted = dir > 0 ? after && wrapped : before;
            if (wanted || (dir > 0 ? count == 1 : wrapped)) {
                *match = (PageMatch){ line, i, length, count, 0 };
                if (wanted) wrapped = false;
            }
        }
    }
    if (!count) match->number = 0;
    match->count = count;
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

bool page_link_same(int a, int b) {
    return a < link_count && b < link_count && links[a].href == links[b].href;
}

bool page_link_repeats(int link) {
    for (int i = link - 1; i >= 0 && link - i <= SAME_LINKS; i--)
        if (page_link_same(i, link)) return true;
    return false;
}

/* Returns NULL if there is no such part. */
static char *find_part(int link, char part) {
    char *p = text + links[link].href;
    if ((uint8_t)*p >= PART_END) return NULL;
    while (*p && *p != part && !(part == PART_VALUE && *p == PART_CHANGED)) p++;
    return *p ? p + 1 : NULL;
}

static int part_length(const char *part) {
    int len = 0;
    while ((uint8_t)part[len] >= PART_END) len++;
    return len;
}

char page_field_type(int link) {
    const char *type = find_part(link, PART_TYPE);
    if (type && strchr("crsb", *type)) return *type;
    return (uint8_t)text[links[link].href] < PART_END ? FIELD_TEXT : 0;
}

bool page_has_fields(void) {
    for (int i = 0; i < link_count; i++)
        if (page_field_type(i)) return true;
    return false;
}

int page_field_get(int link, char part, char *out) {
    const char *p = find_part(link, part);
    int len = p ? part_length(p) : 0;
    int n = len < MAX_URL_LEN ? len : MAX_URL_LEN - 1;
    if (n) memcpy(out, p, (size_t)n);
    out[n] = '\0';
    return p ? len : -1;
}

bool page_field_set(int link, const char *value) {
    char *old = find_part(link, PART_VALUE);
    int old_len = part_length(old), len = (int)strlen(value);
    int more = len - old_len;
    if (old_len == len && memcmp(old, value, (size_t)len) == 0) return true;
    if (pos + 12 + more > hrefs) return false;
    /* This link's address and all later ones are stored before the end of the value. */
    const uint16_t last = links[link].href;
    memmove(text + hrefs - more, text + hrefs, (size_t)(old - (text + hrefs)));
    hrefs -= more;
    for (int i = 0; i < link_count; i++)
        if (links[i].href <= last) links[i].href = (uint16_t)(links[i].href - more);
    old -= more;
    old[-1] = PART_CHANGED;
    memcpy(old, value, (size_t)len);
    return true;
}

/* Returns NULL if there is no such option. */
static const char *find_option(int link, int index, int *len) {
    const char *p = find_part(link, PART_OPTIONS);
    if (!p || index < 0) return NULL;
    for (;; p++) {
        *len = 0;
        while ((uint8_t)p[*len] >= PART_END && p[*len] != '|') ++*len;
        if (index-- == 0) return p;
        p += *len;
        if (*p != '|') return NULL;
    }
}

/* The option of a select that is chosen, or -1. */
static int chosen_option(int link) {
    const char *value = find_part(link, PART_VALUE), *option;
    if (value[-1] == PART_CHANGED) return (uint8_t)*value - '0';
    int size = part_length(value), len;
    for (int i = 0; (option = find_option(link, i, &len)); i++)
        if (len == size && memcmp(option, value, (size_t)len) == 0) return i;
    return -1;
}

void page_field_text(int link, char *out) {
    int len;
    const char *option = page_field_type(link) == FIELD_SELECT ? find_option(link, chosen_option(link), &len) : NULL;
    if (!option) {
        page_field_get(link, PART_VALUE, out);
        return;
    }
    if (len > MAX_URL_LEN - 1) len = MAX_URL_LEN - 1;
    memcpy(out, option, (size_t)len);
    out[len] = '\0';
}

void page_field_choose(int link, int step) {
    int len, index = chosen_option(link) + step;
    char value[2] = { (char)('0' + index), '\0' };
    if (index <= 255 - '0' && find_option(link, index, &len)) page_field_set(link, value);
}

bool page_field_is_on(int link) {
    return *find_part(link, PART_VALUE) == '1';
}

static bool same_group(int a, int b) {
    const char *p = find_part(a, PART_GROUP), *q = find_part(b, PART_GROUP);
    if (!p || !q) return p == q;
    int len = part_length(p);
    return len == part_length(q) && memcmp(p, q, (size_t)len) == 0;
}

void page_field_toggle(int link) {
    if (page_field_type(link) == FIELD_CHECK) {
        page_field_set(link, page_field_is_on(link) ? "0" : "1");
        return;
    }
    for (int i = 0; i < link_count; i++)
        if (page_field_type(i) == FIELD_RADIO && same_group(i, link)) page_field_set(i, i == link ? "1" : "0");
}

void page_field(const char *parts) {
    page_link_end();
    const char *type = strchr(parts, PART_TYPE);
    const char *label = strchr(parts, PART_LABEL);
    if (type && (type[1] == FIELD_CHECK || type[1] == FIELD_RADIO)) {
        page_link(parts);
        if (!in_link) return;
        link_has_text = emit(GLYPH_CHECK_OFF[0]); /* Drawn as what it is. */
        if (label) page_put(' ');
        while (label && (uint8_t)*++label >= PART_END) page_put(*label);
        page_link_end();
        /* A wider space, so that the next box does not seem to belong to this label. */
        if (line_w > 0 && line_w + font_char_width(BUTTON_PAD, bold) <= max_line_w()) emit(BUTTON_PAD);
        space = line_w > 0;
        return;
    }
    const bool placed = strchr(parts, PART_WIDTH) != NULL;
    if (!placed) page_break(false);
    bullet = false;
    if (!type || type[1] != FIELD_SELECT) typing_room = TYPING_ROOM;
    page_link(parts);
    if (!in_link) return;
    text[pos++] = FIELD_BOX;
    text[pos] = '\0';
    link_has_text = true;
    page_link_end();
    if (placed) return;
    new_line();
    if (!full) new_line();
}
