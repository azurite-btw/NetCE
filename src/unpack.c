#include "unpack.h"
#include <stdlib.h>
#include <string.h>

static char *recent; /* The last UNPACK_REACH bytes of the page, in a circle. */
static size_t pos;   /* Where the next one goes. */
static bool filled;  /* All of it holds data. */
static uint8_t literals; /* Still to copy */
static uint8_t repeat;   /* Length of the repeated part whose distance arrives */
static bool have_low;
static uint8_t low;

bool unpack_begin(void) {
    if (!recent) recent = malloc(UNPACK_REACH);
    pos = literals = repeat = 0;
    filled = have_low = false;
    return recent != NULL;
}

void unpack_end(void) {
    free(recent);
    recent = NULL;
}

bool unpack_take(const uint8_t *data, size_t len, void (*put)(const char *data, size_t len)) {
    const uint8_t *end = data + len;
    size_t given = pos; /* Up to here, put() has it. */
    size_t from = 0;
    if (!recent) return false;
    while (data < end || (repeat && from)) {
        size_t n = UNPACK_REACH - pos;
        if (repeat && from) {
            size_t at = pos >= from ? pos - from : pos + UNPACK_REACH - from;
            if (n > repeat) n = repeat;
            if (n > UNPACK_REACH - at) n = UNPACK_REACH - at;
            repeat = (uint8_t)(repeat - n);
            if (at > pos || from >= n) {
                memmove(recent + pos, recent + at, n);
                pos += n;
            } else { /* Byte by byte, because this repeats what it writes. */
                for (; n; n--) recent[pos++] = recent[at++];
            }
            if (!repeat) from = 0;
        } else if (repeat && !have_low) {
            low = *data++;
            have_low = true;
        } else if (repeat) {
            from = low | (size_t)*data++ << 8;
            have_low = false;
            if (from == 0 || from > (filled ? UNPACK_REACH : pos)) return false;
        } else if (literals) {
            if (n > literals) n = literals;
            if (n > (size_t)(end - data)) n = (size_t)(end - data);
            memcpy(recent + pos, data, n);
            data += n;
            pos += n;
            literals = (uint8_t)(literals - n);
        } else {
            uint8_t first = *data++;
            if (first < 128) literals = (uint8_t)(first + 1);
            else repeat = (uint8_t)(first - 125);
        }
        if (pos == UNPACK_REACH) {
            put(recent + given, pos - given);
            pos = given = 0;
            filled = true;
        }
    }
    if (pos > given) put(recent + given, pos - given);
    return true;
}
