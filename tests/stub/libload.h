/* Test stub: the test decides whether lwIP-CE is installed. */
#pragma once
#include <stdbool.h>
extern bool lwip_installed;
#define libload_IsLibLoaded(name) lwip_installed
