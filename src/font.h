#ifndef FONT_H
#define FONT_H

#include <stdbool.h>
#include <stdint.h>

/* Icons are characters of the font, so they can be used inside strings. */
#define GLYPH_LETTERS      "\x05"
#define GLYPH_DIGITS       "\x06"
#define GLYPH_CHECK_OFF    "\x07"
#define GLYPH_CHECK_ON     "\x08"
#define GLYPH_BACK         "\x10"
#define GLYPH_RELOAD       "\x11"
#define GLYPH_HOME         "\x12"
#define GLYPH_TABS         "\x13"
#define GLYPH_FORWARD      "\x14"
#define GLYPH_GLOBE        "\x15"
#define GLYPH_STAR         "\x16"
#define GLYPH_STAR_FILLED  "\x17"
#define GLYPH_CLOCK        "\x18"
#define GLYPH_HELP         "\x19"
#define GLYPH_DOT          "\x1a"
#define GLYPH_PAGE         "\x1b"
#define GLYPH_CLOSE        "\x1c"
#define GLYPH_TRASH        "\x1d"
#define GLYPH_PLUS         "\x1e"
#define GLYPH_RADIO_OFF    "\x1f"
#define GLYPH_RADIO_ON     "\x7f"

/* Rows outside top to bottom - 1 are not drawn. Applies to GraphX shapes too. */
void font_set_clip(uint8_t top, uint8_t bottom);

/* Draws only the characters, so fill the background first. Text is not clipped at the left and
 * right edges. Both return the x after the text. */
int font_print(const char *text, int count, int x, int y, uint8_t color);
int font_print_bold(const char *text, int count, int x, int y, uint8_t color);

/* Width in pixels of the first count characters, or fewer if the text ends. */
int font_width(const char *text, int count);

/* Width of one character as font_print() or font_print_bold() draws it. */
int font_char_width(char c, bool bold);

/* How many characters fit in max_w pixels. */
int font_fit(const char *text, int max_w);

#endif
