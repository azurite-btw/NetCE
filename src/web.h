#ifndef WEB_H
#define WEB_H

#include "browser_state.h"

/* Loads web pages through lwIP-CE, which is a separate app. NetCE also works without it. */
bool web_available(void);

/* Call after changing what is on screen. Loads the page of the active tab if it is not in memory. */
void web_show(BrowserState *state);
void web_hold(BrowserState *state); /* Asks the user before loading the page that web_show() started. */
bool web_held(void);
void web_reload(BrowserState *state);
void web_submit(BrowserState *state, int link); /* Sends the changed fields and the button or field that was
                                                  * used. -1 for none: the page is only updated. */
void web_open_image(BrowserState *state); /* Shows the selected image in FOCUS_IMAGE. */
void web_open_view(BrowserState *state); /* The same with a picture of the page as Chrome shows it. */
void web_move_view(BrowserState *state, const char *where); /* "up", "down", "left", "right", "top" or "bottom".
                                                             * Does nothing for an image. */
void web_stop(BrowserState *state); /* Keeps what has arrived. */
bool web_loading(void);
const char *web_error(void); /* NULL if there was none. */

/* Call once per pass of the main loop. Returns true if it already took a pass's time. */
bool web_update(BrowserState *state);
void web_screenshot(BrowserState *state); /* For debugging: sends the screen to tools/screenshot.py. Returns when it is there. */
void web_quit(void);

#endif
