#ifndef INTRO_H
#define INTRO_H

#include "browser_state.h"

/* The startup and closing animations. Any key skips them. */

/* Ends with the first page on screen. Call themes_fade() afterwards. */
void intro_play(BrowserState *state);

/* Shows the message below the title and ends with a black screen. */
void outro_play(BrowserState *state, const char *message);

#endif
