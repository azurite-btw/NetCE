#ifndef ICONS_H
#define ICONS_H

#include <stdint.h>

typedef enum {
    ICON_MENU = 0,   /* Three vertical dots */
    ICON_ACCOUNT,    /* User silhouette */
    ICON_BACK,       /* Left arrow */
    ICON_REFRESH,    /* Circular refresh arrow */
    ICON_HOME,       /* House */
    ICON_TABS,       /* Overlapping rectangles */
    ICON_FORWARD,    /* Right arrow */
    ICON_TAB_MINUS,  /* Single square with '-' badge in corner */
    ICON_TAB_PLUS    /* Single square with '+' badge in corner */
} IconType;

/* Draws a 12x12 icon centered inside the bounding box (x, y, w, h) */
void icons_draw(IconType type, int x, int y, int w, int h, uint8_t color);

#endif /* ICONS_H */