#ifndef FONT_H
#define FONT_H

/* Icons are characters of the font, so they can be used inside strings. */
#define GLYPH_LETTERS      "\x05"
#define GLYPH_DIGITS       "\x06"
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

/* Letters with their own bold form, which are characters 1 to 4 in this order. */
#define BOLD_LETTERS "mwMW"

void font_init(void);

#endif /* FONT_H */
