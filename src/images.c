#include "images.h"
#include "config.h"
#include "page.h"
#include <fileioc.h>
#include <graphx.h>
#include <string.h>
#include <ti/vars.h>

/* The pixels are in one AppVar per image, because the heap belongs to lwIP-CE. The OS moves AppVars when others
 * change, so never keep a pointer into them. Only images near the screen are loaded. */
#define MAX_ROOM 48000
#define FREE_RAM 4096 /* If saving the session needs more, browser_save() deletes the images. */
#define NEAR 400      /* The largest distance_of() at which an image is loaded: up to a screen ahead. */
#define FIRST_COLOR 48
#define COLORS 16
#define SLOTS 13      /* Loaded images. Each needs 16 palette entries. */

enum { NOT_LOADED = SLOTS, FAILED };
static struct { uint16_t line, w; uint8_t h, slot; } images[MAX_IMAGES];
static uint8_t count;
static int arriving = -1; /* It has a slot, but is not complete. */
static bool settled;      /* Nothing more to load until something changes. */

/* Of the image that is arriving */
static int filled;        /* Bytes of pixels */
static uint8_t color_bytes;
static uint8_t literals;  /* Still to copy */
static uint8_t repeat;    /* Length of the repeated part whose distance arrives */
static bool have_low;
static uint8_t low;

void image_draw(uint8_t *dst, const uint8_t *src, uint8_t pairs, uint8_t rows, uint8_t color, int skip);

static const char *slot_name(int slot) {
    static char name[] = "NETCEIM0";
    name[7] = (char)('A' + slot);
    return name;
}

static int size_of(int image) {
    return images[image].w / 2 * images[image].h;
}

static bool has_slot(int image) {
    return images[image].slot < SLOTS;
}

static void unload(int image) {
    if (has_slot(image)) ti_Delete(slot_name(images[image].slot));
    images[image].slot = NOT_LOADED;
    if (arriving == image) arriving = -1;
    settled = false;
}

bool images_delete(void) {
    bool existed = false;
    for (int i = 0; i < count; i++) {
        if (!has_slot(i)) continue;
        unload(i);
        existed = true;
    }
    return existed;
}

void images_clear(void) {
    images_delete();
    count = 0;
    settled = false;
}

int images_room(void) {
    size_t available = os_MemChk(NULL);
    bool loaded = false;
    for (int i = 0; i < count; i++) {
        if (!has_slot(i)) continue;
        available += (size_t)size_of(i);
        loaded = true;
    }
    if (!loaded) { /* Left over if the program was interrupted. */
        for (int i = 0; i < SLOTS; i++) ti_Delete(slot_name(i));
        available = os_MemChk(NULL);
    }
    if (available < FREE_RAM) return 0;
    available -= FREE_RAM;
    return available > MAX_ROOM ? MAX_ROOM : (int)available;
}

int images_add(int w, int h) {
    if (count == MAX_IMAGES || w < 2 || w > MAX_IMAGE_W || w % 2 || h < 1 || h > MAX_IMAGE_H) return -1;
    images[count].w = (uint16_t)w;
    images[count].h = (uint8_t)h;
    images[count].slot = NOT_LOADED;
    settled = false;
    return count++;
}

void images_set_line(int image, int line) {
    images[image].line = (uint16_t)line;
}

int images_count(void) {
    return count;
}

int images_line(int image) {
    return images[image].line;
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

static int free_slot(void) {
    for (int slot = 0; slot < SLOTS; slot++) {
        int i = 0;
        while (i < count && images[i].slot != slot) i++;
        if (i == count) return slot;
    }
    return SLOTS;
}

/* Frees images that are farther away, the farthest first, but only if that is enough. */
static bool make_room(int image, int distance, bool *redraw) {
    const int needed = size_of(image) + FREE_RAM / 2; /* The session may have grown since images_room(). */
    int possible = (int)os_MemChk(NULL);
    for (int i = 0; i < count; i++)
        if (has_slot(i) && distance_of(i) > distance) possible += size_of(i);
    if (possible < needed) return false;
    while ((int)os_MemChk(NULL) < needed || free_slot() == SLOTS) {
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

int images_want(int scroll_y, bool *redraw) {
    if (scroll_y != scroll) settled = false;
    scroll = scroll_y;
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

static uint8_t *open_pixels(int image, uint8_t *handle) {
    *handle = ti_Open(slot_name(images[image].slot), "r+");
    return *handle ? ti_GetDataPtr(*handle) : NULL;
}

bool images_begin(int image) {
    filled = color_bytes = literals = repeat = 0;
    have_low = false;
    images[image].slot = (uint8_t)free_slot();
    arriving = image;
    uint8_t handle = has_slot(image) ? ti_Open(slot_name(images[image].slot), "w") : 0;
    bool ok = handle && ti_Resize((size_t)size_of(image), handle) == size_of(image);
    if (handle) ti_Close(handle);
    if (!ok) images_stop(true);
    return ok;
}

void images_stop(bool failed) {
    int image = arriving;
    if (image < 0) return;
    unload(image);
    if (failed) images[image].slot = FAILED;
}

/* Returns the next position in the data, or NULL if it is bad. */
static const uint8_t *take_part(uint8_t *pixels, const uint8_t *data, size_t len) {
    const int size = size_of(arriving);
    if (color_bytes < COLORS * 2) {
        uint8_t *colors = (uint8_t *)&gfx_palette[FIRST_COLOR + images[arriving].slot * COLORS];
        colors[color_bytes++] = *data++;
    } else if (literals) {
        int n = literals < len ? literals : (int)len;
        memcpy(pixels + filled, data, (size_t)n);
        data += n;
        filled += n;
        literals = (uint8_t)(literals - n);
    } else if (repeat && !have_low) {
        low = *data++;
        have_low = true;
    } else if (repeat) {
        int distance = low | *data++ << 8;
        if (distance == 0 || distance > filled) return NULL;
        /* Byte by byte, because the parts may overlap. */
        for (uint8_t *out = pixels + filled; repeat; repeat--, out++, filled++) *out = out[-distance];
        have_low = false;
    } else {
        uint8_t n = *data++;
        if (n < 128) literals = (uint8_t)(n + 1);
        else repeat = (uint8_t)(n - 125);
        if (filled + literals + repeat > size) return NULL;
    }
    if (filled == size && !literals && !repeat) {
        arriving = -1;
        settled = false;
    }
    return data;
}

int images_take(const uint8_t *data, size_t len) {
    uint8_t handle;
    uint8_t *pixels = arriving >= 0 ? open_pixels(arriving, &handle) : NULL;
    if (!pixels) return -1;
    const uint8_t *end = data + len;
    while (data && data < end && arriving >= 0) data = take_part(pixels, data, (size_t)(end - data));
    ti_Close(handle);
    return data ? arriving < 0 : -1;
}

void images_draw(int image, int x, int y, int top, int bottom) {
    int w = images[image].w, h = images[image].h;
    if (y >= bottom || y + h <= top) return;
    if (!has_slot(image) || image == arriving) {
        gfx_SetColor(COL_BG_SECONDARY);
        gfx_FillRectangle(x, y, w, h); /* Clipped by GraphX. */
        return;
    }
    int first = y < top ? top - y : 0;
    int rows = (y + h > bottom ? bottom - y : h) - first;
    uint8_t handle;
    const uint8_t *pixels = open_pixels(image, &handle);
    if (!pixels) return;
    image_draw(&gfx_vbuffer[y + first][x], pixels + first * (w / 2), (uint8_t)(w / 2),
               (uint8_t)rows, (uint8_t)(FIRST_COLOR + images[image].slot * COLORS), SCREEN_WIDTH - w);
    ti_Close(handle);
}

void images_fade(uint16_t color) {
    int slots = 0;
    for (int i = 0; i < count; i++)
        if (has_slot(i) && images[i].slot >= slots) slots = images[i].slot + 1;
    for (int i = FIRST_COLOR; i < FIRST_COLOR + slots * COLORS; i++) {
        uint16_t from = gfx_palette[i], to = color & 0x8000; /* The lowest green bit. */
        for (int shift = 0; shift <= 10; shift += 5) {
            int a = from >> shift & 31, b = color >> shift & 31;
            to |= (uint16_t)((a + (b - a + (b > a ? 3 : -3)) / 4) << shift);
        }
        gfx_palette[i] = to;
    }
}
