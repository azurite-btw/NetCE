#include "images.h"
#include "unpack.h"
#include "config.h"
#include "page.h"
#include <graphx.h>
#include <stdlib.h>
#include <string.h>

/* The pixels are in the heap, which lwIP-CE shares. It needs most of it only for secure connections, and pages
 * with images come through the helper. Only images near the screen are loaded. */
#define NEAR 400      /* The largest distance_of() at which an image is loaded: up to a screen ahead. */
#define COLORS 16
#define SLOTS (IMAGES_COLORS / COLORS) /* Loaded images */

enum { NOT_LOADED = SLOTS, NO_MEMORY, FAILED }; /* NO_MEMORY is tried again after scrolling. */
static struct { uint16_t line, w; uint8_t h, slot, half_x; } images[MAX_IMAGES];
static uint8_t count;
static uint8_t *slots[SLOTS]; /* Pixels, or NULL if the slot is free. */
static int used;          /* Bytes of all slots. */
#define LARGE MAX_IMAGES
static int arriving = -1; /* It has a slot, but is not complete. LARGE for the large view. */
static int selected = -1;
static uint16_t *page_colors; /* What the large view replaced, or NULL while it is closed. */
static bool settled;      /* Nothing more to load until something changes. */

/* Of the image that is arriving */
static int filled;        /* Bytes of pixels */
static int color_bytes;
static uint8_t literals;  /* Still to copy */
static uint8_t repeat;    /* Length of the repeated part whose distance arrives */
static bool have_low;
static uint8_t low;

void image_draw(uint8_t *dst, const uint8_t *src, uint8_t pairs, uint8_t rows, uint8_t color, int skip);

static int size_of(int image) {
    return images[image].w / 2 * images[image].h;
}

static bool has_slot(int image) {
    return images[image].slot < SLOTS;
}

static void unload(int image) {
    if (has_slot(image)) {
        free(slots[images[image].slot]);
        slots[images[image].slot] = NULL;
        used -= size_of(image);
    }
    images[image].slot = NOT_LOADED;
    if (arriving == image) arriving = -1;
    settled = false;
}

void images_clear(void) {
    while (count) unload(--count);
    selected = -1;
}

int images_add(int w, int h) {
    if (count == MAX_IMAGES || w < 2 || w > MAX_IMAGE_W || w % 2 || h < 1 || h > MAX_IMAGE_H) return -1;
    images[count].w = (uint16_t)w;
    images[count].h = (uint8_t)h;
    images[count].slot = NOT_LOADED;
    settled = false;
    return count++;
}

void images_place(int image, int line, int x) {
    images[image].line = (uint16_t)line;
    images[image].half_x = (uint8_t)(x + images[image].w <= CONTENT_W ? x / 2 : 0);
}

int images_count(void) {
    return count;
}

int images_line(int image) {
    return images[image].line;
}

int images_x(int image) {
    return images[image].half_x * 2;
}

static int scroll;

static int top_of(int image) {
    return 8 + images[image].line * PAGE_LINE_H - scroll;
}

bool images_is_visible(int image) {
    return top_of(image) < VIEWPORT_H && top_of(image) + images[image].h > 0;
}

/* How far the image reaches out of the screen, in pixels. 0 if all of it is visible. */
static int distance_of(int image) {
    int above = -top_of(image), below = top_of(image) + images[image].h - VIEWPORT_H;
    int distance = (above > 0 ? above : 0) + (below > 0 ? below : 0);
    return images_is_visible(image) ? distance : distance + MAX_IMAGE_H;
}

int images_selected(void) {
    return selected;
}

void images_select(int image) {
    selected = image;
}

int images_next(int scroll_y) {
    if (count == 0) return -1;
    if (selected >= 0) return (selected + 1) % count;
    int image = 0;
    while (image < count && 8 + images[image].line * PAGE_LINE_H + images[image].h <= scroll_y) image++;
    return image % count;
}

int images_middle(int image) {
    return 8 + images[image].line * PAGE_LINE_H - (VIEWPORT_H - images[image].h) / 2;
}

static int free_slot(void) {
    int slot = 0;
    while (slot < SLOTS && slots[slot]) slot++;
    return slot;
}

/* Frees images that are farther away, the farthest first, but only if that is enough. */
static bool make_room(int image, int distance, bool *redraw) {
    const int allowed = IMAGES_ROOM - size_of(image);
    int least = used;
    for (int i = 0; i < count; i++)
        if (has_slot(i) && distance_of(i) > distance) least -= size_of(i);
    if (least > allowed) return false;
    while (used > allowed || free_slot() == SLOTS) {
        int farthest = -1, most = distance;
        for (int i = 0; i < count; i++) {
            if (!has_slot(i) || distance_of(i) <= most) continue;
            farthest = i;
            most = distance_of(i);
        }
        if (farthest < 0) return false;
        if (images_is_visible(farthest)) *redraw = true;
        unload(farthest);
    }
    return true;
}

void images_scroll_to(int scroll_y) {
    if (scroll_y == scroll) return;
    scroll = scroll_y;
    settled = false;
    for (int i = 0; i < count; i++)
        if (images[i].slot == NO_MEMORY) images[i].slot = NOT_LOADED;
}

int images_want(int scroll_y, bool *redraw) {
    images_scroll_to(scroll_y);
    int last = -1, last_distance = -1;
    while (!settled) {
        int best = -1, least = NEAR + 1;
        for (int i = 0; i < count; i++) {
            int distance = distance_of(i);
            if (images[i].slot != NOT_LOADED || distance >= least) continue;
            if (distance < last_distance || (distance == last_distance && i <= last)) continue; /* Did not fit. */
            best = i;
            least = distance;
        }
        if (best < 0) settled = true;
        else if (make_room(best, least, redraw)) return best;
        last = best;
        last_distance = least;
    }
    return -1;
}

static void begin(int image) {
    filled = color_bytes = literals = repeat = 0;
    have_low = false;
    arriving = image;
}

bool images_begin(int image) {
    int slot = free_slot();
    uint8_t *pixels = slot < SLOTS ? malloc((size_t)size_of(image)) : NULL;
    if (!pixels) {
        images[image].slot = NO_MEMORY;
        return false;
    }
    slots[slot] = pixels;
    used += size_of(image);
    images[image].slot = (uint8_t)slot;
    begin(image);
    return true;
}

void images_stop(bool failed) {
    int image = arriving;
    if (image == LARGE) arriving = -1;
    if (arriving < 0) return;
    unload(image);
    if (failed) images[image].slot = FAILED;
}

/* Of the screen, not of the buffer for drawing. */
static uint8_t *page_area(void) {
    gfx_SetDrawScreen();
    uint8_t *area = gfx_vbuffer[VIEWPORT_Y];
    gfx_SetDrawBuffer();
    return area;
}

bool images_begin_large(void) {
    images_stop(false);
    if (!page_colors) {
        page_colors = malloc(IMAGES_COLORS * 2);
        if (!page_colors) return false;
        memcpy(page_colors, &gfx_palette[IMAGES_FIRST_COLOR], IMAGES_COLORS * 2);
    }
    begin(LARGE);
    return true;
}

void images_close_large(void) {
    if (!page_colors) return;
    if (arriving == LARGE) arriving = -1;
    memset(page_area(), COL_BG_PRIMARY, SCREEN_WIDTH * VIEWPORT_H); /* Before its colors change. */
    memcpy(&gfx_palette[IMAGES_FIRST_COLOR], page_colors, IMAGES_COLORS * 2);
    free(page_colors);
    page_colors = NULL;
}

HOT int images_take(const uint8_t *data, size_t len) {
    if (arriving < 0) return -1;
    const bool large = arriving == LARGE;
    const uint8_t *end = data + len;
    const int size = large ? SCREEN_WIDTH * VIEWPORT_H : size_of(arriving);
    uint8_t *pixels = large ? page_area() : slots[images[arriving].slot];
    uint8_t *colors = (uint8_t *)&gfx_palette[IMAGES_FIRST_COLOR + (large ? 0 : images[arriving].slot * COLORS)];
    while (data < end && color_bytes < (large ? IMAGES_COLORS : COLORS) * 2) colors[color_bytes++] = *data++;
    while (data < end) {
        if (literals) {
            int n = literals < end - data ? literals : (int)(end - data);
            copy_forward(pixels + filled, data, (size_t)n);
            data += n;
            filled += n;
            literals = (uint8_t)(literals - n);
        } else if (repeat && !have_low) {
            low = *data++;
            have_low = true;
            continue;
        } else if (repeat) {
            int distance = low | *data++ << 8;
            if (distance == 0 || distance > filled) return -1;
            copy_forward(pixels + filled, pixels + filled - distance, repeat); /* This may repeat what it writes. */
            filled += repeat;
            repeat = 0;
            have_low = false;
        } else {
            uint8_t n = *data++;
            if (n < 128) literals = (uint8_t)(n + 1);
            else repeat = (uint8_t)(n - 125);
            if (filled + literals + repeat > size) return -1;
        }
        if (filled == size && !literals && !repeat) {
            arriving = -1;
            settled = false;
            return 1;
        }
    }
    return 0;
}

static void draw_pixels(int image, int x, int y, int top, int bottom) {
    int w = images[image].w, h = images[image].h;
    if (!has_slot(image) || image == arriving) {
        gfx_SetColor(COL_BG_SECONDARY);
        gfx_FillRectangle(x, y, w, h); /* Clipped by GraphX. */
        return;
    }
    int first = y < top ? top - y : 0;
    int rows = (y + h > bottom ? bottom - y : h) - first;
    const uint8_t *pixels = slots[images[image].slot];
    image_draw(&gfx_vbuffer[y + first][x], pixels + first * (w / 2), (uint8_t)(w / 2),
               (uint8_t)rows, (uint8_t)(IMAGES_FIRST_COLOR + images[image].slot * COLORS), SCREEN_WIDTH - w);
}

void images_draw(int image, int x, int y, int top, int bottom) {
    int w = images[image].w, h = images[image].h;
    if (y >= bottom || y + h <= top) return;
    draw_pixels(image, x, y, top, bottom);
    if (image != selected) return;
    /* The line in the page color keeps the frame visible on any image. */
    for (int i = 0; i < 4; i++) {
        gfx_SetColor(i < 3 ? COL_ACCENT : COL_BG_PRIMARY);
        gfx_FillRectangle(x + i, y + i, w - 2 * i, 1);
        gfx_FillRectangle(x + i, y + h - 1 - i, w - 2 * i, 1);
        gfx_FillRectangle(x + i, y + i, 1, h - 2 * i);
        gfx_FillRectangle(x + w - 1 - i, y + i, 1, h - 2 * i);
    }
}

int images_colors(void) {
    int end = SLOTS;
    while (end && !slots[end - 1]) end--;
    return end * COLORS;
}
