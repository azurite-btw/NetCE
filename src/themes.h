#ifndef THEMES_H
#define THEMES_H

#include <stdint.h>

#define THEME_COUNT 8

extern const char *const theme_names[THEME_COUNT];

/* Loads the theme's colors, and the swatches of all themes, into the palette. */
void themes_apply(uint8_t theme);

#endif /* THEMES_H */
