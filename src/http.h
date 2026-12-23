#ifndef HTTP_H
#define HTTP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "browser_state.h"

typedef struct {
    /* Valid once in_body is set. */
    int status;
    bool in_body;
    bool is_html, is_text;
    bool is_packed;  /* In the format of unpack.h. */
    bool is_encoded; /* In another one, although the request did not allow it. */
    char location[MAX_URL_LEN]; /* Also the page's address after a form, from tools/web_helper.py. */

    bool done;   /* The body is complete. */
    bool failed; /* Not an HTTP response. */

    uint8_t state;
    bool chunked, has_length;
    uint32_t left; /* In the chunk or the body. */
    uint8_t line_len;
    char line[MAX_URL_LEN + 20];
} HttpResponse;

void http_init(HttpResponse *http);

/* Reads received data. Leaves only the body in data and returns its length. */
size_t http_take(HttpResponse *http, char *data, size_t len);

/* Call when the connection closes. Returns true if the body is complete. */
bool http_closed(HttpResponse *http);

#endif
