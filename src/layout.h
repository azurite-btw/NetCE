#ifndef LAYOUT_H
#define LAYOUT_H

typedef struct {
    int x;
    int y;
    int w;
    int h;
} UIRect;

typedef struct {
    UIRect header;
    UIRect tab_badge;    /* Top-left active tab number indicator pill */
    UIRect omni_bar;     /* Center/left-to-right URL pill */
    UIRect menu_btn;     /* Top-right universal 3-dot menu button */
    UIRect viewport;
    UIRect navbar;
    UIRect nav_slots[5]; /* F1, F2, F3, F4, F5 */
} BrowserLayout;

void layout_init(BrowserLayout *layout);

#endif /* LAYOUT_H */