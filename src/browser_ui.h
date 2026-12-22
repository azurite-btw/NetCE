#ifndef BROWSER_UI_H
#define BROWSER_UI_H

#include "browser_state.h"

/* Draws what changed to the back buffer. Call gfx_SwapDraw() after each call. */
void browser_ui_draw(BrowserState *state);
void browser_ui_draw_message(const char *message); /* On an otherwise empty screen. */
void browser_ui_draw_wordmark(const uint8_t colors[5]); /* "NetCE", one color per letter. */

#endif
