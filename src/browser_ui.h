#ifndef BROWSER_UI_H
#define BROWSER_UI_H

#include "browser_state.h"

/* Draws what changed to the back buffer. Call gfx_SwapDraw() after each call. */
void browser_ui_draw(BrowserState *state);
void browser_ui_draw_message(const char *message, uint8_t color); /* Below the wordmark. */
void browser_ui_draw_wordmark(int letters, uint8_t net_color, uint8_t ce_color); /* The first letters of "NetCE". */

#endif
