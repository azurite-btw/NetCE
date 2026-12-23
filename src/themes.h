#ifndef THEMES_H
#define THEMES_H

#include <stdbool.h>
#include <stdint.h>

#define THEME_COUNT 8
#define THEMES_FADE_STEPS 24 /* The largest weight when mixing colors. */
#define THEME_BLACK THEME_COUNT /* Only for themes_fade(), before exiting. */

extern const char *const theme_names[THEME_COUNT];

/* Loads the theme's colors, and the swatches of all themes, into the palette. */
void themes_apply(uint8_t theme);

/* Mixes two colors, with a weight of 0 to THEMES_FADE_STEPS for the first one. */
uint16_t themes_mix(uint16_t a, uint16_t b, int weight);

/* A color of the theme, mixed with its page color. A weight of 0 gives the page color. */
uint16_t themes_blend(uint8_t theme, uint8_t color, int weight);

/* Mixes the accent color into the scroll bar. A weight of 0 gives its normal color. */
void themes_light_scrollbar(uint8_t theme, int weight);

/* Colors changed while the screen refreshes show as a line across it, so call this first. */
void themes_wait_for_refresh(void);

/* Call often: blends from the colors on screen to the theme, one step per screen refresh.
 * Returns true if it waited for a refresh. */
bool themes_fade(uint8_t theme);

#endif /* THEMES_H */
