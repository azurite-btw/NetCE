#ifndef IMAGES_H
#define IMAGES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The images of the page in memory, of which only those near the screen are loaded. tools/images.py describes the
 * data, and tools/page.js uses these limits too. */
#define MAX_IMAGES 40
#define MAX_IMAGE_W 280
#define MAX_IMAGE_H 120
#define IMAGES_FIRST_COLOR 48 /* In the palette, 16 for each loaded image */
#define IMAGES_COLORS 208
#define IMAGES_ROOM 24000 /* Bytes for all loaded images. lwIP-CE leaves about 36 KB, and needs some for connections. */

void images_clear(void);             /* Also selects none. */
int images_add(int w, int h);        /* Returns the image's number, or -1 if it can't be shown. */
void images_place(int image, int line, int x);
int images_count(void);
int images_line(int image);          /* Line of the page. */
int images_x(int image);

/* Returns the next image to load, or -1. Frees images that are farther away. Sets redraw if one of them was still
 * partly visible: its colors are about to change. */
int images_want(int scroll_y, bool *redraw);
void images_scroll_to(int scroll_y); /* images_want() does this too. */
bool images_is_visible(int image);   /* At that position. */
bool images_begin(int image);        /* Before the data. Returns false if there is not enough memory. */
int images_take(const uint8_t *data, size_t len); /* Returns 1 if the image is complete, or -1 for bad data. */
void images_stop(bool failed);       /* Forgets an incomplete image. A failed one is not wanted again. */
void images_draw(int image, int x, int y, int top, int bottom); /* A box if it is not loaded. */
int images_colors(void);             /* Palette entries in use, from the first one on. */

/* One image is selected for the large view, or -1. */
int images_selected(void);
void images_select(int image);
int images_next(int scroll_y);       /* After the selected one, or the first on screen or below. -1 without images. */
int images_middle(int image);        /* scroll_y that shows it in the middle. */

/* The large view fills the page area of the screen while images_take() gets its data. It uses the colors of the
 * other images until it is closed. */
bool images_begin_large(void);       /* Returns false if there is not enough memory. */
void images_close_large(void);       /* Clears the page area if it was open. */

#endif
