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
$(error Unpack lwip.zip of lwIP-CE 4.0.4 here first. See "Build" in DEVELOPING.md)
endif

# ----------------------------
# Compile Options
# ----------------------------

CFLAGS   ?= -Oz -W -Wall -Wwrite-strings -Wno-unknown-pragmas -Wno-incompatible-library-redeclaration -Wno-main-return-type -isystem lwip

# "make app" builds NetCE as an app instead, which runs from the archive, and its installer.
ifeq ($(APPLICATION),YES)
CFLAGS += -DNETCE_APP
OBJDIR = obj/app
BINDIR = obj/app/bin
APPLICATION_DESCRIPTION = "NetCE"
endif

# ----------------------------

include $(shell cedev-config --makefile)

# With less free RAM than this plus about 16 KB, the OS shows "ERROR: MEMORY" at launch.
MAX_PROGRAM_RAM ?= 86000

.DEFAULT_GOAL := check-ram
check-ram: build
	@python3 tools/check_ram.py bin/$(NAME).map $(MAX_PROGRAM_RAM)

# The installer copies the app from the AppVars into the archive.
app:
	$(MAKE) APPLICATION=YES build
	python3 tools/fix_app.py obj/app/bin/$(NAME).8ek
	$(MAKE) -C installer build
	mkdir -p bin/app
	convbin --iformat 8ek --input obj/app/bin/$(NAME).8ek --oformat 8xv-split --maxvarsize 65200 --archive --output bin/app/$(NAME).8xv --name $(NAME)
	cp installer/bin/NETCEINS.8xp bin/app/

# Everything a calculator needs, in one file. The libraries come first.
bundle: app clibs
	convbin --oformat b84 --output bin/$(NAME).b84 --name $(NAME) $(foreach f,$(sort $(wildcard obj/clibs/*.8xv)) lwip/lwip.8xv lwip/lwIPCERT.8xv \
		$(wildcard lwip/appinst/LWIP.*.8xv) lwip/appinst/lwIPINST.8xp $(sort $(wildcard bin/app/*)),--iformat bin --input $(f))

# Apart from the bundle, because make lists the files in obj/clibs before it runs the first line there.
clibs:
	python3 tools/split_group.py lib/clibs.8xg obj/clibs
.PHONY: check-ram app bundle clibs
