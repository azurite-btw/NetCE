#include <graphx.h>
#include <keypadc.h>
#include <ti/getcsc.h>
#include <ti/screen.h>
#include <sys/timers.h>
#include "config.h"
#include "browser_state.h"
#include "browser_ui.h"
#include "input.h"
#include "page.h"
#include "intro.h"
#include "themes.h"
#include "web.h"

int main(void) {
    IN_PROGRAM static BrowserState state; /* Too large for the stack. */

#ifdef NETCE_APP
    if (!page_init()) {
        os_ClrHome();
        os_PutStrFull("NetCE needs more free RAM.");
        while (!os_GetCSC()) {}
        return 1;
    }
#endif
    gfx_Begin();
    gfx_SetDrawBuffer();
    browser_state_init(&state);
    intro_play(&state);
    input_init();

    do {
        bool waited = themes_fade(state.theme);
        if (state.needs_redraw) {
            browser_ui_draw(&state);
            gfx_SwapDraw();
        }
        /* Keep input polling and frame-based UI timers on a stable cadence. */
        if (!web_update(&state) && !waited) delay(16);
    } while (input_update(&state));

    /* The question whether to close folds up before the work below, which takes a moment. */
    state.focus = FOCUS_VIEWPORT;
    do {
        browser_redraw_page(&state);
        browser_ui_draw(&state);
        gfx_SwapDraw();
    } while (state.page_changed);

    web_quit();
    const char *message = "NetCE is closing...";
    if (!state.sync_enabled) browser_delete_save();
    else if (!browser_save(&state)) message = "Session not saved: Low RAM";
    outro_play(&state, message);

    /* Do not pass the key that quit on to the OS. */
    for (int wait = 0; wait < 50 && kb_AnyKey(); wait++) delay(10);
    kb_SetMode(MODE_0_IDLE);
    while (os_GetCSC()) {}
    gfx_End();
    return 0;
}
