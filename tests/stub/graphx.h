/* PC stand-in for the parts of graphx that themes.c and images.c use. */
#ifndef GRAPHX_STUB_H
#define GRAPHX_STUB_H

#include <stdint.h>
#include <string.h>

extern uint16_t gfx_palette[256];
#define gfx_SetPalette(palette, size, offset) memcpy(gfx_palette + (offset), palette, size)

extern uint8_t gfx_vbuffer[240][320];
void gfx_BlitScreen(void);
void gfx_SetDrawScreen(void);
void gfx_SetDrawBuffer(void);
void gfx_SetColor(uint8_t color);
void gfx_FillRectangle(int x, int y, int w, int h);

#endif
