# ----------------------------
# Program Options
# ----------------------------

NAME         ?= NETCE
ICON         ?= icon.png
DESCRIPTION  ?= "Browser-style interface"
COMPRESSED   ?= YES
COMPRESSED_MODE ?= auto
LTO          ?= YES
ARCHIVED     ?= YES

# lwIP-CE keeps its own data in the memory below this address.
BSSHEAP_LOW  ?= 0xD06AC6
EXTRA_LIBLOAD_LIBS ?= lwip/lwip.lib
LIBLOAD_OPTIONAL ?= LWIP

ifeq ($(wildcard lwip/lwip.lib),)
$(error Unpack lwip.zip of lwIP-CE 4.0.4 here first. See "Internet access" in README.md)
endif

# ----------------------------
# Compile Options
# ----------------------------

CFLAGS   ?= -Oz -W -Wall -Wwrite-strings -Wno-unknown-pragmas -Wno-incompatible-library-redeclaration -Wno-main-return-type -isystem lwip

# ----------------------------

include $(shell cedev-config --makefile)
