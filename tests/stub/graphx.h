/* PC stand-in for the parts of graphx that themes.c uses. */
#ifndef GRAPHX_STUB_H
#define GRAPHX_STUB_H

#include <stdint.h>
#include <string.h>

extern uint16_t gfx_palette[256];
#define gfx_SetPalette(palette, size, offset) memcpy(gfx_palette + (offset), palette, size)

#endif
