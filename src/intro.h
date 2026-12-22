#ifndef INTRO_H
#define INTRO_H

#include "browser_state.h"

/* Plays the startup animation and draws the first page, ready for themes_fade(). Any key skips it. */
void intro_play(BrowserState *state);

#endif
