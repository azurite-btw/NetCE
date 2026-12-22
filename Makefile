# Exported from https://tiplanet.org/pb/ on Tue Dec 22 13:48:14 2026 (UTC)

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

# ----------------------------
# Compile Options
# ----------------------------

CFLAGS   ?= -Oz -W -Wall -Wwrite-strings -Wno-unknown-pragmas -Wno-incompatible-library-redeclaration -Wno-main-return-type
CXXFLAGS ?= -Oz -W -Wall -Wwrite-strings -Wno-unknown-pragmas -Wno-incompatible-library-redeclaration -Wno-main-return-type

# ----------------------------

include $(shell cedev-config --makefile)
