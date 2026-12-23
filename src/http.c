#include "http.h"
#include <stdlib.h>
#include <string.h>

enum { STATUS_LINE, HEADER, BODY, CHUNK_SIZE, CHUNK_END, TRAILER };

void http_init(HttpResponse *http) {
    memset(http, 0, sizeof(*http));
}

static bool contains(const char *text, const char *word) {
    size_t len = strlen(word);
    for (; *text; text++)
        if (strncasecmp(text, word, len) == 0) return true;
    return false;
}

/* Returns the value if the line is this header. */
static const char *header_value(const char *line, const char *name) {
    size_t len = strlen(name);
    if (strncasecmp(line, name, len) != 0 || line[len] != ':') return NULL;
    line += len + 1;
    while (*line == ' ' || *line == '\t') line++;
    return line;
}

static void end_headers(HttpResponse *http) {
    if (http->status < 200) { /* The real response follows. */
        http->state = STATUS_LINE;
        return;
    }
    http->in_body = true;
    if (http->status == 204 || http->status == 304) http->done = true;
    if (http->chunked) {
        http->state = CHUNK_SIZE;
    } else {
        http->state = BODY;
        if (http->has_length && http->left == 0) http->done = true;
    }
}

static void take_header(HttpResponse *http) {
    const char *line = http->line;
    const char *value;
    if (line[0] == '\0') {
        end_headers(http);
    } else if ((value = header_value(line, "Content-Type"))) {
        http->is_html = contains(value, "html");
        http->is_text = http->is_html || strncasecmp(value, "text/", 5) == 0 || contains(value, "json") || contains(value, "xml");
    } else if ((value = header_value(line, "Content-Encoding"))) {
        http->is_packed = strcmp(value, "netce") == 0;
        http->is_encoded = value[0] && !http->is_packed && !contains(value, "identity");
    } else if ((value = header_value(line, "Transfer-Encoding"))) {
        http->chunked = contains(value, "chunked");
    } else if ((value = header_value(line, "Content-Length"))) {
        http->has_length = true;
        http->left = strtoul(value, NULL, 10);
    } else if ((value = header_value(line, "Location")) || (value = header_value(line, "X-NetCE-Address"))) {
        /* A cut-off address would open another page. */
        if (strlcpy(http->location, value, MAX_URL_LEN) >= MAX_URL_LEN) http->location[0] = '\0';
    }
}

static void take_line(HttpResponse *http) {
    const char *line = http->line;
    switch (http->state) {
        case STATUS_LINE:
            if (strncmp(line, "HTTP/1.", 7) != 0 || strlen(line) < 12) {
                http->failed = true;
                break;
            }
            http->status = (int)strtoul(line + 9, NULL, 10);
            http->state = HEADER;
            break;
        case HEADER:
            take_header(http);
            break;
        case CHUNK_SIZE: {
            char *end;
            http->left = strtoul(line, &end, 16);
            if (end == line) http->failed = true;
            http->state = http->left ? BODY : TRAILER;
            break;
        }
        case CHUNK_END:
            http->state = CHUNK_SIZE;
            break;
        case TRAILER:
            if (line[0] == '\0') http->done = true;
            break;
    }
}

size_t http_take(HttpResponse *http, char *data, size_t len) {
    size_t body_len = 0;
    for (size_t i = 0; i < len && !http->done && !http->failed;) {
        if (http->state == BODY) {
            size_t n = len - i;
            if (http->chunked || http->has_length) {
                if (n > http->left) n = (size_t)http->left;
                http->left -= n;
                if (http->left == 0) {
                    if (http->chunked) http->state = CHUNK_END;
                    else http->done = true;
                }
            }
            memmove(data + body_len, data + i, n);
            body_len += n;
            i += n;
            continue;
        }
        char c = data[i++];
        if (c == '\n') {
            http->line[http->line_len] = '\0';
            http->line_len = 0;
            take_line(http);
        } else if (c != '\r' && http->line_len < sizeof(http->line) - 1) {
            http->line[http->line_len++] = c;
        }
    }
    return body_len;
}

bool http_closed(HttpResponse *http) {
    if (http->in_body && !http->chunked && !http->has_length) http->done = true;
    return http->done;
}
