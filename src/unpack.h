#ifndef UNPACK_H
#define UNPACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Unpacks a page from tools/web_helper.py. The format is that of compress() in tools/images.py, but the bytes
 * repeat only what is at most UNPACK_REACH back, so that is all that has to stay in memory. */
#define UNPACK_REACH 4096

bool unpack_begin(void); /* Returns false if there is not enough memory. */
void unpack_end(void);   /* Frees it. */

/* Data may arrive in any pieces. Calls put with the result. Returns false for bad data. */
bool unpack_take(const uint8_t *data, size_t len, void (*put)(const char *data, size_t len));

/* In copy.s. Copies at least one byte, always from the first to the last, also if the parts overlap. */
void copy_forward(void *dst, const void *src, size_t n);

#endif
