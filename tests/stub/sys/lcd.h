/* PC stand-in for the display registers that themes.c uses. A refresh is always just starting. */
#ifndef LCD_STUB_H
#define LCD_STUB_H

#include <stdint.h>

static uint8_t lcd_IntAcknowledge;
#define lcd_IntStatus 0xFF

#endif
