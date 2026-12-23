#include "html.h"
#include "config.h"
#include "page.h"
#include "url.h"
#include <stdlib.h>
#include <string.h>

enum {
    TEXT, ENTITY, TAG_START, TAG_NAME, ATTR_START, ATTR_NAME, VALUE_START, VALUE, DECLARATION, COMMENT, SKIP
};

static const char *base;
static size_t site_len; /* Of its part before the path. */
static uint8_t state;
static bool plain, in_title, closing;
static char quote;            /* Of the attribute value. 0 if it has none. */
static char tag[13], attr[8]; /* Longer names are cut off, and match nothing. */
static enum { OTHER, HREF, ALT, WIDTH, HEIGHT, COLUMN_POS } value; /* What the attribute value is for. */
static char entity[10];
IN_PROGRAM static char href[1024]; /* Before "&amp;" is decoded. Or the parts of a field, as in page.h. */
static bool in_field; /* The tag is a field or button of tools/page.js. */
static char part;     /* The part whose text arrives. 0 for none. */
static char alt[48];
static char title[64];
static uint8_t tag_len, attr_len, entity_len, title_len, alt_len, matched;
static uint16_t href_len;
static int image_w, image_h, column;
static uint32_t code; /* UTF-8 character so far. */
static uint8_t code_left, first_byte;

void html_begin(const char *page_url, bool is_plain) {
    base = page_url;
    const char *host = url_host(base);
    site_len = (size_t)(host - base) + strcspn(host, "/?#");
    plain = is_plain;
    state = TEXT;
    in_title = in_field = false;
    part = 0;
    title_len = code_left = 0;
    title[0] = '\0';
    page_clear();
    page_set_pre(plain);
}

static void add_to_field(char c) {
    if (href_len < sizeof(href) - 1) href[href_len++] = c;
}

static void put(char c) {
    if (part) {
        add_to_field((uint8_t)c < ' ' ? ' ' : c);
        return;
    }
    if (!in_title) {
        page_put(c);
        return;
    }
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    if (c == ' ' && (title_len == 0 || title[title_len - 1] == ' ')) return;
    if (title_len < sizeof(title) - 1) {
        title[title_len++] = c;
        title[title_len] = '\0';
    }
}

static void put_text(const char *s) {
    while (*s) put(*s++);
}

/* The font has only ASCII, so use the closest text. */
static void put_code(uint32_t c) {
    static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"; /* From U+00C0 */
    static const struct { uint16_t code; char text[4]; } others[] = {
        { 0xA0, " " }, { 0xA9, "(c)" }, { 0xAB, "\"" }, { 0xAD, "" }, { 0xAE, "(R)" }, { 0xB0, "deg" }, { 0xB7, "-" },
        { 0xBB, "\"" }, { 0x152, "OE" }, { 0x153, "oe" }, { 0x2009, " " }, { 0x200B, "" }, { 0x200C, "" },
        { 0x200D, "" }, { 0x200E, "" }, { 0x2010, "-" }, { 0x2011, "-" }, { 0x2012, "-" }, { 0x2013, "-" },
        { 0x2014, "-" }, { 0x2018, "'" }, { 0x2019, "'" }, { 0x201C, "\"" }, { 0x201D, "\"" }, { 0x2022, "-" },
        { 0x2026, "..." }, { 0x202F, " " }, { 0x2039, "<" }, { 0x203A, ">" }, { 0x20AC, "EUR" }, { 0x2122, "TM" },
        { 0x2190, "<-" }, { 0x2192, "->" }, { 0x2212, "-" }, { 0xFE0F, "" }, { 0xFEFF, "" }
    };
    if (c < 0x80) {
        put((char)c);
    } else if (c >= 0xC0 && c <= 0xFF) {
        put(latin[c - 0xC0]);
    } else if (c < 0xE000 || (c > 0xF8FF && c <= 0xFFFF)) { /* Leaves out icon fonts and emoji. */
        for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
            if (others[i].code == c) {
                put_text(others[i].text);
                return;
            }
        }
        put('?');
    }
}

/* Decodes UTF-8. Bytes that are not valid UTF-8 count as Latin-1. */
static void put_byte(uint8_t c) {
    if (code_left && (c & 0xC0) == 0x80) {
        code = code << 6 | (c & 0x3F);
        if (--code_left == 0) put_code(code);
        return;
    }
    if (code_left) put_code(first_byte);
    code_left = 0;
    first_byte = c;
    if (c < 0x80) {
        put((char)c);
    } else if (c >= 0xC2 && c < 0xF5) {
        code_left = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        code = c & (0x3F >> code_left);
    } else {
        put_code(c);
    }
}

static void put_entity(void) {
    static const struct { char name[7]; uint16_t code; } names[] = {
        { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", 0xA0 },
        { "copy", 0xA9 }, { "reg", 0xAE }, { "trade", 0x2122 }, { "laquo", 0xAB }, { "raquo", 0xBB }, { "shy", 0xAD },
        { "middot", 0xB7 }, { "bull", 0x2022 }, { "hellip", 0x2026 }, { "ndash", 0x2013 }, { "mdash", 0x2014 },
        { "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201C }, { "rdquo", 0x201D }, { "euro", 0x20AC },
        { "deg", 0xB0 }, { "times", 0xD7 }, { "larr", 0x2190 }, { "rarr", 0x2192 }, { "szlig", 0xDF }
    };
    entity[entity_len] = '\0';
    if (entity[0] == '#') {
        bool hex = entity[1] == 'x' || entity[1] == 'X';
        uint32_t value = strtoul(entity + (hex ? 2 : 1), NULL, hex ? 16 : 10);
        if (value) put_code(value);
        return;
    }
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strcmp(names[i].name, entity) == 0) {
            put_code(names[i].code);
            return;
        }
    }
    /* Letters with accents, such as "eacute". */
    if (entity_len > 3 && strstr(" acute grave circ uml tilde cedil ring slash ", entity + 1)) {
        put(entity[0]);
        return;
    }
    put('&');
    put_text(entity);
    put(';');
}

static bool is_one_of(const char *names) {
    if (!tag_len) return false;
    for (const char *p = names; (p = strchr(p, tag[0])); p++)
        if (p[-1] == ' ' && strncmp(p, tag, tag_len) == 0 && p[tag_len] == ' ') return true;
    return false;
}

static void open_link(void) {
    static char address[MAX_URL_LEN];
    if (href_len >= sizeof(href)) return; /* Cut off, so it would open another page. */
    href[href_len] = '\0';
    for (char *p = href; (p = strchr(p, '&'));) {
        p++;
        if (strncmp(p, "amp;", 4) == 0) memmove(p, p + 4, strlen(p + 4) + 1);
    }
    const char *start = href;
    while (*start && (uint8_t)*start <= ' ') start++; /* It must not look like a field. */
    /* Most links are paths. They are only checked here, which takes longer than the rest of the link. Up to
     * this length, a path fits even if every character is encoded. */
    bool is_short_path = start[0] == '/' && start[1] != '/' && site_len + 3 * strlen(start) < MAX_URL_LEN;
    if (is_short_path || url_resolve(address, base, start)) page_link(start);
}

static void end_field(void) {
    href[href_len] = '\0';
    page_link_end();
    if (closing || !strchr(href, PART_NUMBER)) return;
    if (tag[5] == 'b') page_link(href);
    else if (strchr(href, PART_VALUE)) page_field(href);
}

static void start_part(void) {
    static const char names[][6] = { "value", "n", "type", "label", "opts", "group", "wide" }; /* In the order of page.h. */
    part = 0;
    code_left = 0;
    for (uint8_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (strcmp(names[i], attr) == 0) part = (char)(i + 1);
    if (part) add_to_field(part);
}

static void end_tag(void) {
    tag[tag_len] = '\0';
    state = TEXT;
    part = 0;
    if (tag_len >= sizeof(tag) - 1) return;

    if (strcmp(tag, "a") == 0) {
        page_link_end();
        if (!closing && href_len) open_link();
    } else if (strcmp(tag, "div") == 0) { /* Early, because it is the most common one after links. */
        page_break(false);
    } else if (strcmp(tag, "title") == 0) {
        in_title = !closing && title_len == 0;
    } else if (strcmp(tag, "img") == 0) {
        alt[alt_len] = '\0';
        if (page_link_is_empty()) put_text(alt);
    } else if (strcmp(tag, "netceimg") == 0) { /* From tools/page.js */
        page_image(image_w, image_h, column);
    } else if (strcmp(tag, "netcerow") == 0) { /* So is this, after each line of a page as Chrome lays it out. */
        page_row();
    } else if (strcmp(tag, "netceh") == 0) {
        page_set_heading(true);
    } else if (strcmp(tag, "netcefield") == 0 || strcmp(tag, "netcebutton") == 0) {
        end_field();
    } else if (strcmp(tag, "br") == 0) {
        page_br();
    } else if (is_one_of(" td th ")) {
        if (column) page_column(column); /* From tools/page.js */
        else page_put(' ');
    } else if (strcmp(tag, "netcehead") == 0) {
        page_set_bold(true); /* Until the end of the row. */
    } else if (strcmp(tag, "tr") == 0) {
        page_break(false);
        page_set_bold(false);
    } else if (strcmp(tag, "hr") == 0) {
        page_break(false);
        page_rule();
    } else if (strcmp(tag, "figcaption") == 0 || strcmp(tag, "caption") == 0) {
        page_break(closing);
        page_set_dim(!closing);
    } else if (is_one_of(" script style svg template select textarea iframe ")) {
        if (!closing) {
            state = SKIP;
            matched = 0;
        }
    } else if (tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6' && tag_len == 2) {
        if (closing && tag[1] <= '2' && !page_line_is_empty()) page_rule();
        else page_break(true);
        page_set_heading(!closing);
    } else if (strcmp(tag, "pre") == 0) {
        page_break(true);
        page_set_pre(!closing);
    } else if (is_one_of(" ul ol blockquote dd ")) {
        page_break(false);
        /* No empty lines around a list inside another. */
        if (page_indent(closing ? -1 : 1) == !closing && tag[0] != 'd') page_break(true);
        if (tag[0] == 'b') page_set_quote(!closing);
    } else if (strcmp(tag, "li") == 0) {
        if (closing) page_break(false);
        else page_bullet();
    } else if (is_one_of(" p dl table form figure ")) {
        page_break(true);
    } else if (is_one_of(" dt section article header footer nav main aside address center body ")) {
        page_break(false);
    }
}

static bool is_space(char c) {
    return c == ' ' || c == '\n' || c == '\r' || c == '\t';
}

static void take_digit(int *number, char c) {
    if (c >= '0' && c <= '9' && *number < 1000) *number = *number * 10 + c - '0';
}

static void take_value(char c) {
    if (in_field) {
        if (part) put_byte((uint8_t)c);
    } else if (value == HREF) {
        if (href_len < sizeof(href)) href[href_len++] = c;
    } else if (value == ALT) {
        if (alt_len < sizeof(alt) - 1) alt[alt_len++] = c;
    } else if (value == WIDTH) {
        take_digit(&image_w, c);
    } else if (value == HEIGHT) {
        take_digit(&image_h, c);
    } else if (value == COLUMN_POS) {
        take_digit(&column, c);
    }
}

static void take(char c) {
    switch (state) {
        case TEXT:
            if (c == '<' && !plain) state = TAG_START;
            else if (c == '&' && !plain) {
                state = ENTITY;
                entity_len = 0;
            } else put_byte((uint8_t)c);
            break;
        case ENTITY:
            if (c == ';' && entity_len) {
                state = part ? VALUE : TEXT;
                put_entity();
            } else if (((lower(c) >= 'a' && lower(c) <= 'z') || (c >= '0' && c <= '9') || c == '#') &&
                       entity_len < sizeof(entity) - 1) {
                entity[entity_len++] = c;
            } else { /* Only a "&". */
                entity[entity_len] = '\0';
                state = part ? VALUE : TEXT;
                put('&');
                put_text(entity);
                take(c);
            }
            break;
        case TAG_START:
            tag_len = 0;
            href_len = alt_len = 0;
            image_w = image_h = column = 0;
            in_field = false;
            closing = c == '/';
            if (closing || (lower(c) >= 'a' && lower(c) <= 'z')) {
                state = TAG_NAME;
                if (!closing) take(c);
            } else if (c == '!' || c == '?') {
                state = DECLARATION;
                matched = 0;
            } else {
                state = TEXT;
                put('<');
                take(c);
            }
            break;
        case TAG_NAME:
            if (c == '>') end_tag();
            else if (is_space(c) || c == '/') {
                state = ATTR_START;
                tag[tag_len] = '\0';
                in_field = !closing && (strcmp(tag, "netcefield") == 0 || strcmp(tag, "netcebutton") == 0);
                if (in_field && tag[5] == 'b') {
                    add_to_field(PART_TYPE);
                    add_to_field(FIELD_BUTTON);
                }
            } else if (tag_len < sizeof(tag) - 1) tag[tag_len++] = lower(c);
            break;
        case ATTR_START:
            if (c == '>') end_tag();
            else if (!is_space(c) && c != '/') {
                attr_len = 0;
                state = ATTR_NAME;
                take(c);
            }
            break;
        case ATTR_NAME:
            if (c == '>') end_tag();
            else if (c == '=') {
                attr[attr_len] = '\0';
                value = strcmp(attr, "href") == 0 ? HREF : strcmp(attr, "alt") == 0 ? ALT :
                        strcmp(attr, "w") == 0 ? WIDTH : strcmp(attr, "h") == 0 ? HEIGHT :
                        strcmp(attr, "x") == 0 ? COLUMN_POS : OTHER;
                state = VALUE_START;
            } else if (is_space(c)) state = ATTR_START;
            else if (attr_len < sizeof(attr) - 1) attr[attr_len++] = lower(c);
            break;
        case VALUE_START:
            if (is_space(c)) break;
            state = VALUE;
            quote = c == '"' || c == '\'' ? c : 0;
            if (in_field) start_part();
            if (!quote) take(c);
            break;
        case VALUE:
            if (quote ? c == quote : is_space(c)) state = ATTR_START;
            else if (!quote && c == '>') end_tag();
            else if (c == '&' && part) {
                state = ENTITY;
                entity_len = 0;
            } else take_value(c);
            break;
        case DECLARATION:
            if (c == '>') state = TEXT;
            else if (c == '-' && matched < 2) {
                if (++matched == 2) {
                    state = COMMENT;
                    matched = 0;
                }
            } else matched = 3; /* Not a comment. */
            break;
        case COMMENT:
            if (c == '-') matched += matched < 2;
            else if (c == '>' && matched == 2) state = TEXT;
            else matched = 0;
            break;
        case SKIP: /* Until the closing tag. What is inside is not HTML. */
            if (matched == 0) matched = c == '<';
            else if (matched == 1) matched = c == '/' ? 2 : c == '<';
            else if (tag[matched - 2]) matched = lower(c) == tag[matched - 2] ? (uint8_t)(matched + 1) : c == '<';
            else {
                closing = true;
                state = ATTR_START;
                take(c);
            }
            break;
    }
}

HOT void html_take(const char *data, size_t len) {
    while (len) {
        if (state == VALUE && value == HREF && quote && !in_field) { /* All of it at once: links are half of many pages. */
            const char *end = memchr(data, quote, len);
            size_t n = end ? (size_t)(end - data) : len, room = sizeof(href) - href_len;
            memcpy(href + href_len, data, n < room ? n : room);
            href_len = (uint16_t)(href_len + (n < room ? n : room));
            data += n;
            len -= n;
            if (!end) return;
        }
        if (state == TEXT && !plain && !in_title && !code_left) {
            size_t n = page_put_run(data, len);
            data += n;
            len -= n;
            if (!len) return;
        }
        take(*data++);
        len--;
    }
}

void html_end(void) {
    if (state == ENTITY) take(' ');
    page_link_end();
}

const char *html_title(void) {
    return title;
}
