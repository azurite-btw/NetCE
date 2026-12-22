#ifndef LOGO_H
#define LOGO_H

#include <stdint.h>

/* Draws the full "NetCE" wordmark with swooping accent and wireframe globe on the bottom-right */
void logo_draw_wordmark(int cx, int cy);

/* Draws the 16x16 rounded-square "CE" globe badge icon */
void logo_draw_icon16(int x, int y);

#endif /* LOGO_H */