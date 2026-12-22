#ifndef HTML_H
#define HTML_H

#include <stdbool.h>
#include <stddef.h>
#include "browser_state.h"

/* Turns HTML, or plain text, into the lines and links of page.h. Data may arrive in any pieces.
 * base is the page's address. It is not copied, so it must stay valid. */
void html_begin(const char *base, bool plain);
void html_take(const char *data, size_t len);
void html_end(void);
const char *html_title(void); /* Empty if the page has none. */

#endif
