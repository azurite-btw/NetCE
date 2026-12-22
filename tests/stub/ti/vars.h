/* PC stand-in for the part of the toolchain's ti/vars.h that images.c uses. */
#pragma once
#include <stddef.h>

size_t os_MemChk(void **free);
