#include "layout.h"
#include "config.h"

void layout_init(BrowserLayout *layout) {
    /* Top Header Bar */
    layout->header = (UIRect){ 0, 0, SCREEN_WIDTH, HEADER_HEIGHT };

    /* Top-right universal 3-dot menu button */
    layout->menu_btn = (UIRect){
        SCREEN_WIDTH - UI_PADDING_X - ICON_BOX_SIZE,
        (HEADER_HEIGHT - ICON_BOX_SIZE) / 2,
        ICON_BOX_SIZE,
        ICON_BOX_SIZE
    };

    /* Top-left active tab number pill (separated from Omni Bar) */
    layout->tab_badge = (UIRect){
        UI_PADDING_X,
        UI_PADDING_Y,
        ICON_BOX_SIZE,
        HEADER_HEIGHT - (UI_PADDING_Y * 2)
    };

    /* Omni Bar starts after tab_badge + gap and stretches to the 3-dot menu button */
    int omni_x = layout->tab_badge.x + layout->tab_badge.w + UI_PADDING_X;
    int omni_w = layout->menu_btn.x - UI_PADDING_X - omni_x;
    layout->omni_bar = (UIRect){
        omni_x,
        UI_PADDING_Y,
        omni_w,
        HEADER_HEIGHT - (UI_PADDING_Y * 2)
    };

    /* Main Webpage Viewport */
    layout->viewport = (UIRect){
        0,
        VIEWPORT_Y,
        SCREEN_WIDTH,
        VIEWPORT_H
    };

    /* Bottom Navigation Bar (5 equal 64px zones aligned to F1-F5) */
    int nav_y = SCREEN_HEIGHT - NAVBAR_HEIGHT;
    layout->navbar = (UIRect){ 0, nav_y, SCREEN_WIDTH, NAVBAR_HEIGHT };

    int slot_w = SCREEN_WIDTH / 5;
    for (int i = 0; i < 5; i++) {
        layout->nav_slots[i] = (UIRect){
            i * slot_w,
            nav_y,
            slot_w,
            NAVBAR_HEIGHT
        };
    }
}