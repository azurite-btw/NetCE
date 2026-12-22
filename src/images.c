#include "images.h"
#include "config.h"
#include <fileioc.h>
#include <graphx.h>
#include <string.h>
#include <ti/vars.h>

/* The pixels are in an AppVar, because the heap belongs to lwIP-CE. The OS moves AppVars when others change,
 * so never keep a pointer into it. */
#define APPVAR_NAME "NETCEIMG"
#define MAX_ROOM 48000
#define FREE_RAM 4096 /* If saving the session needs more, browser_save() deletes the images. */
#define FIRST_COLOR 48
#define COLORS 16

static struct { uint16_t start, line; uint16_t w; uint8_t h; } images[MAX_IMAGES];
static uint8_t count, done; /* done: how many are complete. */
static int used;
static bool stored; /* The AppVar exists. */

/* Of the image that is arriving */
static int filled;        /* Bytes of pixels */
static uint8_t color_bytes;
static uint8_t literals;  /* Still to copy */
static uint8_t repeat;    /* Length of the repeated part whose distance arrives */
static bool have_low;
static uint8_t low;

void image_draw(uint8_t *dst, const uint8_t *src, uint8_t pairs, uint8_t rows, uint8_t color, int skip);

bool images_delete(void) {
    const bool existed = stored;
    ti_Delete(APPVAR_NAME);
    stored = false;
    done = 0;
    return existed;
}

void images_clear(void) {
    if (stored) images_delete();
    count = done = 0;
    used = 0;
}

int images_room(void) {
    if (!stored) ti_Delete(APPVAR_NAME); /* Left over if the program was interrupted. */
    size_t available = os_MemChk(NULL) + (stored ? (size_t)used : 0);
    if (available < FREE_RAM) return 0;
    available -= FREE_RAM;
    return available > MAX_ROOM ? MAX_ROOM : (int)available;
}

static int size_of(int image) {
    return images[image].w / 2 * images[image].h;
}

int images_add(int w, int h) {
    if (count == MAX_IMAGES || w < 2 || w > MAX_IMAGE_W || w % 2 || h < 1 || h > MAX_IMAGE_H) return -1;
    if (used + w / 2 * h > MAX_ROOM) return -1;
    images[count].start = (uint16_t)used;
    images[count].w = (uint16_t)w;
    images[count].h = (uint8_t)h;
    used += w / 2 * h;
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

static uint8_t *open_pixels(uint8_t *handle) {
    *handle = ti_Open(APPVAR_NAME, "r+");
    return *handle ? ti_GetDataPtr(*handle) : NULL;
}

bool images_begin(void) {
    images_delete();
    filled = color_bytes = literals = repeat = 0;
    have_low = false;
    if (!count || used > images_room()) return false;
    uint8_t handle = ti_Open(APPVAR_NAME, "w");
    if (!handle) return false;
    stored = true;
    bool ok = ti_Resize((size_t)used, handle) == used;
    ti_Close(handle);
    if (!ok) images_delete();
    return ok;
}

/* Returns the next position in the data, or NULL if it is bad. */
static const uint8_t *take_part(uint8_t *pixels, const uint8_t *data, size_t len) {
    const int size = size_of(done);
    if (color_bytes < COLORS * 2) {
        uint8_t *colors = (uint8_t *)&gfx_palette[FIRST_COLOR + done * COLORS];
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
        done++;
        filled = color_bytes = 0;
    }
    return data;
}

int images_take(const uint8_t *data, size_t len) {
    uint8_t handle;
    uint8_t *pixels = stored ? open_pixels(&handle) : NULL;
    if (!pixels) return -1;
    const uint8_t *end = data + len;
    while (data && data < end && done < count) data = take_part(pixels + images[done].start, data, (size_t)(end - data));
    ti_Close(handle);
    return data ? done : -1;
}

void images_draw(int image, int x, int y, int top, int bottom) {
    int w = images[image].w, h = images[image].h;
    if (y >= bottom || y + h <= top) return;
    if (image >= done) {
        gfx_SetColor(COL_BG_SECONDARY);
        gfx_FillRectangle(x, y, w, h); /* Clipped by GraphX. */
        return;
    }
    int first = y < top ? top - y : 0;
    int rows = (y + h > bottom ? bottom - y : h) - first;
    uint8_t handle;
    const uint8_t *pixels = open_pixels(&handle);
    if (!pixels) return;
    image_draw(&gfx_vbuffer[y + first][x], pixels + images[image].start + first * (w / 2), (uint8_t)(w / 2),
               (uint8_t)rows, (uint8_t)(FIRST_COLOR + image * COLORS), SCREEN_WIDTH - w);
    ti_Close(handle);
}

void images_fade(uint16_t color) {
    for (int i = FIRST_COLOR; i < FIRST_COLOR + done * COLORS; i++) {
        uint16_t from = gfx_palette[i], to = color & 0x8000; /* The lowest green bit. */
        for (int shift = 0; shift <= 10; shift += 5) {
            int a = from >> shift & 31, b = color >> shift & 31;
            to |= (uint16_t)((a + (b - a + (b > a ? 3 : -3)) / 4) << shift);
        }
        gfx_palette[i] = to;
    }
}
