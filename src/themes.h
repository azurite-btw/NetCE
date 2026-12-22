#ifndef THEMES_H
#define THEMES_H

#include <stdbool.h>
#include <stdint.h>

#define THEME_COUNT 8
#define THEME_BLACK THEME_COUNT /* Only for themes_fade(), before exiting. */

extern const char *const theme_names[THEME_COUNT];

/* Loads the theme's colors, and the swatches of all themes, into the palette. */
void themes_apply(uint8_t theme);

/* Call often: blends to the theme over 24 screen refreshes, and from black the first time.
 * Returns true if it waited for a refresh. */
bool themes_fade(uint8_t theme);

#endif /* THEMES_H */
