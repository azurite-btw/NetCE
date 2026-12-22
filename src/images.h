#ifndef IMAGES_H
#define IMAGES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The images of the page in memory. tools/images.py describes the data, and tools/page.js uses these limits too. */
#define MAX_IMAGES 13 /* Each needs 16 palette entries. */
#define MAX_IMAGE_W 280
#define MAX_IMAGE_H 120

void images_clear(void);
int images_room(void);               /* Bytes available for the images of a new page. */
int images_add(int w, int h);        /* Returns the image's number, or -1 if it can't be shown. */
void images_set_line(int image, int line);
int images_count(void);
int images_line(int image);          /* Line of the page. */

bool images_begin(void);             /* Before the data. Returns false if there is not enough memory. */
int images_take(const uint8_t *data, size_t len); /* Returns how many images are complete, or -1 for bad data. */
void images_draw(int image, int x, int y, int top, int bottom); /* A box until the image is complete. */
void images_fade(uint16_t color);    /* One step towards a color, which it reaches. */
bool images_delete(void);            /* Frees the memory. Returns false if there was nothing to free. */

#endif
