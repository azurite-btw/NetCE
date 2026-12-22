#include <graphx.h>
#include <keypadc.h>
#include <ti/getcsc.h>
#include <sys/timers.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include "config.h"
#include "themes.h"
#include "font.h"
#include "layout.h"
#include "browser_state.h"
#include "input.h"
#include "browser_ui.h"
#include "logo.h"

static void draw_fullscreen_exit(const char *message) {
    /* Minimal full-screen closing view: one centered message, no progress UI. */
    gfx_FillScreen(COL_BG_PRIMARY);

    const int base_font_height = 8; /* Font height in pixels. */

    /* Keep the default 1x text scale. gfx_GetStringWidth() is used directly
     * so the centering calculation matches the dimensions actually drawn. */
    gfx_SetTextScale(1, 1);
    gfx_SetTextFGColor(COL_TEXT_PRIMARY);
    gfx_SetTextBGColor(COL_BG_PRIMARY);

    int text_width = (int)gfx_GetStringWidth(message);
    int text_height = base_font_height;
    int text_x = (SCREEN_WIDTH - text_width) / 2;
    int text_y = (SCREEN_HEIGHT - text_height) / 2;

    gfx_PrintStringXY(message, text_x, text_y);
}

int main(void) {
    BrowserLayout *layout = malloc(sizeof(BrowserLayout));
    BrowserState *state = malloc(sizeof(BrowserState));
    InputEvents events;

    if (!layout || !state) {
        free(layout);
        free(state);
        return 1;
    }

    gfx_Begin();
    gfx_SetDrawBuffer();
    /* Text is unclipped by default: long URLs and scrolled rows would write outside the buffer. */
    gfx_SetTextConfig(gfx_text_clip);

    themes_init();
    font_init();
    layout_init(layout);
    browser_state_init(state);

    browser_ui_draw(layout, state);
    gfx_SwapDraw();
    state->needs_redraw = false;

    for (int wait = 0; wait < 25; wait++) {
        kb_Scan();
        if ((kb_Data[6] & kb_Enter) == 0 && (kb_Data[1] & kb_2nd) == 0) break;
        delay(10);
    }
    while (os_GetCSC() != 0) {}
    input_init();

    while (1) {
        input_update(state, &events);
        if (events.quit_requested) {
            break;
        }

        if (state->needs_redraw) {
            browser_ui_draw(layout, state);
            gfx_SwapDraw();
            state->needs_redraw = false;
        }

        /* Keep input polling and frame-based UI timers on a stable cadence. */
        delay(16);
    }

    /* Save or clear the session, then show the closing message. */
    const char *message = "NetCE is closing...";
    if (state->sync_enabled) {
        if (!browser_save_to_ram(state)) message = "Session not saved: Low RAM";
    } else {
        (void)browser_delete_ram_save();
    }

    draw_fullscreen_exit(message);
    gfx_SwapDraw();

    /* Release runtime state while the closing message remains on screen. */
    memset(state, 0, sizeof(BrowserState));
    memset(layout, 0, sizeof(BrowserLayout));
    free(state);
    free(layout);
    state = NULL;
    layout = NULL;
    delay(2000);

    /* Wipe GraphX buffers & restore TI-OS keypad mode */
    gfx_ZeroScreen();
    gfx_SwapDraw();
    gfx_ZeroScreen();

    for (int wait = 0; wait < 50; wait++) {
        kb_Scan();
        if ((kb_Data[6] & kb_Clear) == 0) break;
        delay(10);
    }
    kb_SetMode(MODE_0_IDLE);
    while (os_GetCSC() != 0) {}

    gfx_End();
    return 0;
}