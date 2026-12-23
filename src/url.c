#include "url.h"
#include <string.h>

#define SEARCH_URL "https://www.bing.com/search?q=" /* tools/page.js shortens the links of its results. */

const char *url_host(const char *address) {
    const char *host = strstr(address, "://");
    return host ? host + 3 : address;
}

bool url_split(Url *url, const char *text) {
    url->secure = strncasecmp(text, "https://", 8) == 0;
    if (url->secure) text += 8;
    else if (strncasecmp(text, "http://", 7) == 0) text += 7;
    url->port = url->secure ? 443 : 80;

    size_t len = strcspn(text, ":/?#");
    if (len == 0 || len >= MAX_HOST_LEN) return false;
    for (size_t i = 0; i < len; i++) {
        char c = text[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_';
        if (!ok) return false;
        url->host[i] = c;
    }
    url->host[len] = '\0';
    text += len;

    if (*text == ':') {
        uint24_t port = 0;
        for (text++; *text >= '0' && *text <= '9'; text++) {
            port = port * 10 + (uint24_t)(*text - '0');
            if (port > 65535 || port == 0) return false;
        }
        if (port == 0 || (*text && !strchr("/?#", *text))) return false;
        url->port = (uint16_t)port;
    } else if (!strchr(url->host, '.') && strcmp(url->host, "localhost") != 0) {
        return false; /* A word, not an address. */
    }
    url->path = text;
    return true;
}

typedef struct {
    char *start, *pos, *end;
    bool full;
} Output;

static char *put_escaped(char *out, uint8_t byte) {
    static const char hex[] = "0123456789ABCDEF";
    *out++ = '%';
    *out++ = hex[byte >> 4];
    *out++ = hex[byte & 15];
    return out;
}

/* Only characters that are safe in a request and in the font. */
static void put(Output *out, char c) {
    uint8_t byte = (uint8_t)c;
    if (byte < ' ' || byte == 127) return;
    bool encode = byte > 127 || strchr(" \"<>\\^`{|}", c) != NULL;
    if (out->end - out->pos < (encode ? 3 : 1)) {
        out->full = true;
    } else if (encode) {
        out->pos = put_escaped(out->pos, byte);
    } else {
        *out->pos++ = c;
    }
}

static void put_text(Output *out, const char *text, size_t len) {
    for (; len-- && *text; text++) {
        char c = *text;
        /* Lowercase letters, digits, "-", "." and "/", without the slow check of put(). */
        if (((c >= 'a' && c <= 'z') || (c >= '-' && c <= '9')) && out->pos != out->end) *out->pos++ = c;
        else put(out, c);
    }
}

bool url_resolve(char *out, const char *base, const char *link) {
    Url url;
    char buffer[MAX_URL_LEN]; /* base may be the same as out. */
    Output o = { buffer, buffer, buffer + MAX_URL_LEN - 1, false };

    while (*link == ' ' || *link == '\n' || *link == '\r' || *link == '\t') link++;
    size_t link_len = strcspn(link, "#");
    while (link_len && link[link_len - 1] == ' ') link_len--;
    if (link_len == 0) return false;

    size_t scheme = strcspn(link, ":/?#");
    bool absolute = link[scheme] == ':';
    if (absolute) {
        if (strncasecmp(link, "http://", 7) != 0 && strncasecmp(link, "https://", 8) != 0) return false;
        put_text(&o, scheme == 5 ? "https" : "http", scheme);
        link += scheme;
        link_len -= scheme;
    } else {
        if (!url_split(&url, base)) return false;
        put_text(&o, url.secure ? "https:" : "http:", 6);
    }

    if (!absolute && strncmp(link, "//", 2) != 0) {
        const char *host = url_host(base);
        put_text(&o, "//", 2);
        put_text(&o, host, (size_t)(url.path - host));

        char *root = o.pos;
        if (*link != '/') { /* Start from the folder of the base. */
            size_t path_len = strcspn(url.path, "?#");
            if (*link != '?')
                while (path_len && url.path[path_len - 1] != '/') path_len--;
            put_text(&o, url.path, path_len);
            if (path_len == 0) put(&o, '/');
        }
        /* Handle "." and ".." folders. */
        while (link_len && *link != '?' && !o.full) {
            size_t part = strcspn(link, "/?");
            if (part > link_len) part = link_len;
            bool slash = part < link_len && link[part] == '/';
            if (part == 1 && link[0] == '.') {
            } else if (part == 2 && link[0] == '.' && link[1] == '.') {
                if (o.pos > root + 1) o.pos--;
                while (o.pos > root + 1 && o.pos[-1] != '/') o.pos--;
            } else {
                put_text(&o, link, part);
                if (slash) put(&o, '/');
            }
            part += slash;
            link += part;
            link_len -= part;
        }
    }
    put_text(&o, link, link_len);
    if (o.full) return false;
    *o.pos = '\0';
    if (!url_split(&url, buffer)) return false;
    strcpy(out, buffer);
    return true;
}

char *url_form_encode(char *out, const char *end, const char *text) {
    for (; *text; text++) {
        if (out >= end) return NULL;
        char c = *text;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-_.", c)) {
            *out++ = c;
        } else if (c == ' ') {
            *out++ = '+';
        } else {
            out = put_escaped(out, (uint8_t)c);
        }
    }
    return out;
}

bool url_from_typed(char *out, const char *text) {
    Url url;
    while (*text == ' ') text++;
    /* "a.com/b" is an address, "word" and "is a.com down" are not. */
    if (*text == '\0' || strstr(text, "://") || browser_page_type(text) == PAGE_HELP || url_split(&url, text)) {
        strcpy(out, text);
        return true;
    }
    strcpy(out, SEARCH_URL);
    char *end = url_form_encode(out + sizeof(SEARCH_URL) - 1, out + MAX_URL_LEN - 3, text);
    if (!end) return false;
    *end = '\0';
    return true;
}
