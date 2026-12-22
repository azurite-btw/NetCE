#ifndef BROWSER_UI_H
#define BROWSER_UI_H

#include <stdint.h>
#include "layout.h"
#include "browser_state.h"

void ui_draw_rounded_card(int x, int y, int w, int h, int radius, uint8_t fill_col, uint8_t border_col);
void browser_ui_draw(const BrowserLayout *layout, BrowserState *state);

#endif /* BROWSER_UI_H */