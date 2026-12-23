#ifndef URL_H
#define URL_H

#include <stdbool.h>
#include <stdint.h>
#include "browser_state.h"

#define MAX_HOST_LEN 64

typedef struct {
    bool secure;
    uint16_t port;
    char host[MAX_HOST_LEN];
    const char *path; /* Inside the address. May be empty or lack the leading slash. */
} Url;

/* Accepts http and https, and no scheme as http. */
bool url_split(Url *url, const char *text);

/* Returns what follows the scheme, or all of an address without one. */
const char *url_host(const char *address);

/* Makes the full address of a link. Fails if it is not a web page or does not fit in MAX_URL_LEN. */
bool url_resolve(char *out, const char *base, const char *link);

/* Adds text as a form sends it. Returns the new end, or NULL at the end of the space. It can use 2 bytes after that. */
char *url_form_encode(char *out, const char *end, const char *text);

/* Makes the address for what was typed in the address bar: words become a search. Fails if they are too long. */
bool url_from_typed(char *out, const char *text);

#endif
