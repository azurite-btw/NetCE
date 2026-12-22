#ifndef THEMES_H
#define THEMES_H

#include <stdint.h>

#define THEME_COUNT 8

extern const char *const theme_names[THEME_COUNT];

/* Loads the theme's colors, and the swatches of all themes, into the palette. */
void themes_apply(uint8_t theme);

/* Call often: blends to the theme over 8 calls, and from black the first time. */
void themes_fade(uint8_t theme);

#endif /* THEMES_H */
