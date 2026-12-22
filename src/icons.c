#include "icons.h"
#include <graphx.h>

void icons_draw(IconType type, int x, int y, int w, int h, uint8_t color) {
    /* Center a 12x12 logical grid inside the target box */
    int cx = x + (w / 2);
    int cy = y + (h / 2);
    int ox = cx - 6;
    int oy = cy - 6;

    gfx_SetColor(color);

    switch (type) {
        case ICON_MENU:
            /* Three thicker 2x2 dots, centered as a vertical column. */
            gfx_FillRectangle(cx - 1, cy - 5, 2, 2);
            gfx_FillRectangle(cx - 1, cy - 1, 2, 2);
            gfx_FillRectangle(cx - 1, cy + 3, 2, 2);
            break;

        case ICON_ACCOUNT:
            /* Smooth outer circle + head + rounded shoulders */
            gfx_Circle(cx, cy, 5);
            gfx_FillCircle(cx, cy - 1, 1);
            gfx_HorizLine(cx - 2, cy + 2, 5);
            gfx_HorizLine(cx - 3, cy + 3, 7);
            break;

        case ICON_BACK:
            /* Clean 1px horizontal shaft + crisp 45-degree left chevron */
            gfx_HorizLine(ox + 2, cy, 8);
            gfx_Line(ox + 2, cy, ox + 6, cy - 4);
            gfx_Line(ox + 2, cy, ox + 6, cy + 4);
            break;

        case ICON_FORWARD:
            /* Clean 1px horizontal shaft + crisp 45-degree right chevron */
            gfx_HorizLine(ox + 2, cy, 8);
            gfx_Line(ox + 9, cy, ox + 5, cy - 4);
            gfx_Line(ox + 9, cy, ox + 5, cy + 4);
            break;

        case ICON_REFRESH:
            /* Rounded circular loop + clean arrowhead at top right */
            gfx_HorizLine(ox + 4, oy + 2, 5);
            gfx_SetPixel(ox + 3, oy + 3);
            gfx_VertLine(ox + 2, oy + 4, 4);
            gfx_SetPixel(ox + 3, oy + 8);
            gfx_HorizLine(ox + 4, oy + 9, 4);
            gfx_SetPixel(ox + 8, oy + 8);
            gfx_VertLine(ox + 9, oy + 6, 2);
            /* Arrowhead */
            gfx_Line(ox + 9, oy + 2, ox + 7, oy + 0);
            gfx_Line(ox + 9, oy + 2, ox + 7, oy + 4);
            break;

        case ICON_HOME:
            /* Crisp single-pixel pitched roof + vertical walls + open doorway */
            gfx_Line(cx,     oy + 1, ox + 1,  oy + 6);
            gfx_Line(cx + 1, oy + 1, ox + 10, oy + 6);
            gfx_VertLine(ox + 3, oy + 5, 6);
            gfx_VertLine(ox + 8, oy + 5, 6);
            gfx_HorizLine(ox + 3, oy + 10, 2);
            gfx_HorizLine(ox + 7, oy + 10, 2);
            gfx_VertLine(ox + 5, oy + 7, 3);
            gfx_VertLine(ox + 6, oy + 7, 3);
            break;

        case ICON_TABS:
            /* Two overlapping rounded-corner squares */
            gfx_HorizLine(ox + 2, oy + 3, 5);
            gfx_HorizLine(ox + 2, oy + 9, 5);
            gfx_VertLine(ox + 1, oy + 4, 5);
            gfx_VertLine(ox + 7, oy + 4, 5);

            gfx_HorizLine(ox + 4, oy + 1, 5);
            gfx_VertLine(ox + 9, oy + 2, 5);
            gfx_SetPixel(ox + 3, oy + 2);
            gfx_SetPixel(ox + 8, oy + 7);
            break;

        case ICON_TAB_MINUS:
            /* Single rounded square with '-' symbol in top-right corner */
            gfx_HorizLine(ox + 2, oy + 3, 4);
            gfx_HorizLine(ox + 2, oy + 9, 5);
            gfx_VertLine(ox + 1, oy + 4, 5);
            gfx_VertLine(ox + 7, oy + 5, 4);
            /* Corner '-' badge */
            gfx_HorizLine(ox + 7, oy + 2, 3);
            break;

        case ICON_TAB_PLUS:
            /* Single rounded square with '+' symbol in top-right corner */
            gfx_HorizLine(ox + 2, oy + 3, 4);
            gfx_HorizLine(ox + 2, oy + 9, 5);
            gfx_VertLine(ox + 1, oy + 4, 5);
            gfx_VertLine(ox + 7, oy + 6, 3);
            /* Corner '+' badge */
            gfx_HorizLine(ox + 7, oy + 2, 3);
            gfx_VertLine(ox + 8, oy + 1, 3);
            break;
    }
}