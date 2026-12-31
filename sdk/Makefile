# SPDX-License-Identifier: MIT
# libzyper and its example for the computer you are at (macOS or Linux):
#
#     make                  build/libzyper.a, the shared library, build/hello-buttons
#                           and the other examples (build/examples/)
#     make BUILD=DIR        somewhere else
#
# It needs a C compiler and the development files of SDL2 and SDL2_ttf,
# found through pkg-config (or sdl2-config): `brew install pkg-config sdl2
# sdl2_ttf` on a Mac, `sudo apt install pkg-config libsdl2-dev
# libsdl2-ttf-dev` on Debian or Ubuntu.
#
# The handheld's build is the image's (mk/cross.mk, with the image's
# compiler, its SDL2 and its SDL2_ttf); an app is built for a handheld in
# the SDK's container, which is not here yet.
BUILD ?= build
CC ?= cc

SDL_CFLAGS := $(shell pkg-config --cflags sdl2 SDL2_ttf 2>/dev/null || sdl2-config --cflags 2>/dev/null)
SDL_LIBS := $(shell pkg-config --libs sdl2 SDL2_ttf 2>/dev/null || echo `sdl2-config --libs 2>/dev/null` -lSDL2_ttf)
ifeq ($(strip $(SDL_CFLAGS)),)
$(error SDL2 was not found: install the development files of SDL2 and SDL2_ttf, and pkg-config)
endif

# The system's typeface for a computer: the repository's own files, copied
# beside the program, where libzyper looks with no ZY_FONTS (src/text.c)
FONTS_FROM ?= ../design/fonts
FONTS := menu.ttf title.ttf zh-menu.otf zh-title.otf ja-menu.otf ja-title.otf ko-menu.ttf ko-title.ttf ru-menu.ttf ru-title.ttf

# The system's art for a computer: the repository's own stills, copied
# beside the program with the notice that says whose they are, where
# libzyper looks with no ZY_ART (src/art.c). They are ZyperOS's pictures and
# no part of this folder's MIT code: on a handheld the system has them, and
# an app carries none.
ART_FROM ?= ../design/systems/system-icons
ART := $(sort $(wildcard $(ART_FROM)/*-still.png))

WARN := -Wall -Wextra -Werror
# -fwrapv: signed arithmetic wraps. The picture decoder does arithmetic on
# numbers a damaged file chooses (src/decode.c says where), and no such
# file is to make any of it undefined
CFLAGS := -std=gnu11 -O2 -g $(WARN) -fwrapv -fPIC -fvisibility=hidden -Iinclude $(SDL_CFLAGS)

SRC := $(filter-out src/sheet-compat.c,$(sort $(wildcard src/*.c)))
OBJ := $(patsubst src/%.c,$(BUILD)/obj/%.o,$(SRC))
HDR := include/zyper/zyper.h include/zyper/tokens.h src/internal.h src/looks.h src/words.h src/cardnames.h \
       src/third_party/stb_image.h

# The shared library by its name on each system. On Linux it is the
# handheld's: the soname libzyper.so.1 and a version for each API level
# (src/zyper.map). A Mac's linker has no such versions, and exports what the
# header marks ZY_PUBLIC.
ifeq ($(shell uname -s),Darwin)
SHARED := $(BUILD)/libzyper.1.dylib
SHARED_FLAGS = -dynamiclib -install_name @rpath/libzyper.1.dylib
else
SHARED := $(BUILD)/libzyper.so.1
SHEET_COMPAT := $(BUILD)/obj/sheet-compat.o
SHARED_FLAGS = -shared -Wl,-soname,libzyper.so.1 -Wl,--version-script=src/zyper.map -Wl,-z,defs
endif

EXAMPLES := list-and-details saves network

# libzyvideo (include/zyper/video.h, video/): on a handheld a library of the
# system's; here it is built where FFmpeg's development files are (`brew
# install ffmpeg`, `sudo apt install libavcodec-dev libswscale-dev`), and an
# app that shows no video needs neither
VIDEO_SRC := $(sort $(wildcard video/*.c))
VIDEO_OBJ := $(patsubst video/%.c,$(BUILD)/obj-video/%.o,$(VIDEO_SRC))
VIDEO_HERE := $(shell pkg-config --exists libavcodec libavutil libswscale 2>/dev/null && echo yes)
ifeq ($(VIDEO_HERE),yes)
AV_CFLAGS := $(shell pkg-config --cflags libavcodec libavutil libswscale)
AV_LIBS := $(shell pkg-config --libs libavcodec libavutil libswscale)
VIDEO := $(BUILD)/libzyvideo.a $(BUILD)/examples/video
ifeq ($(shell uname -s),Darwin)
VIDEO += $(BUILD)/libzyvideo.1.dylib
else
VIDEO += $(BUILD)/libzyvideo.so.1
endif
endif

.PHONY: all clean
all: $(BUILD)/libzyper.a $(SHARED) $(BUILD)/hello-buttons $(BUILD)/fonts/menu.ttf $(BUILD)/i18n/en.txt \
     $(BUILD)/icon.png $(BUILD)/art/NOTICE.txt $(addprefix $(BUILD)/examples/,$(EXAMPLES)) $(VIDEO)

$(BUILD)/obj/%.o: src/%.c $(HDR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/libzyper.a: $(OBJ)
	@rm -f $@
	$(AR) rcs $@ $(OBJ)

$(SHARED): $(OBJ) $(SHEET_COMPAT) src/zyper.map
	$(CC) $(SHARED_FLAGS) -o $@ $(OBJ) $(SHEET_COMPAT) $(SDL_LIBS) -lm

$(BUILD)/obj-video/%.o: video/%.c video/internal.h include/zyper/video.h include/zyper/zyper.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(AV_CFLAGS) -c -o $@ $<

$(BUILD)/libzyvideo.a: $(VIDEO_OBJ)
	@rm -f $@
	$(AR) rcs $@ $(VIDEO_OBJ)

$(BUILD)/libzyvideo.1.dylib: $(VIDEO_OBJ) $(SHARED)
	$(CC) -dynamiclib -install_name @rpath/libzyvideo.1.dylib -o $@ $(VIDEO_OBJ) $(SHARED) $(AV_LIBS) $(SDL_LIBS)

$(BUILD)/libzyvideo.so.1: $(VIDEO_OBJ) $(SHARED) video/zyvideo.map
	$(CC) -shared -Wl,-soname,libzyvideo.so.1 -Wl,--version-script=video/zyvideo.map -Wl,-z,defs \
	      -o $@ $(VIDEO_OBJ) $(SHARED) $(AV_LIBS) $(SDL_LIBS) -lpthread

# The example, linked with the static library so it runs from where it is
HELLO := examples/hello-buttons
$(BUILD)/hello-buttons: $(HELLO)/main.c include/zyper/zyper.h include/zyper/tokens.h $(BUILD)/libzyper.a
	$(CC) -std=gnu11 -O2 -g $(WARN) -Iinclude $(SDL_CFLAGS) -o $@ $(HELLO)/main.c \
	      $(BUILD)/libzyper.a $(SDL_LIBS) -lm

# The other examples, each one main.c, built the same way. They are run
# from their own folders, as an app is (`zyper run`, from inside one), so
# nothing of theirs is copied here.
$(BUILD)/examples/%: examples/%/main.c include/zyper/zyper.h include/zyper/tokens.h $(BUILD)/libzyper.a
	@mkdir -p $(@D)
	$(CC) -std=gnu11 -O2 -g $(WARN) -Iinclude $(SDL_CFLAGS) -o $@ $< $(BUILD)/libzyper.a $(SDL_LIBS) -lm

# ...and the one with video, where libzyvideo is built
$(BUILD)/examples/video: examples/video/main.c include/zyper/video.h include/zyper/zyper.h include/zyper/tokens.h \
                         $(BUILD)/libzyvideo.a $(BUILD)/libzyper.a
	@mkdir -p $(@D)
	$(CC) -std=gnu11 -O2 -g $(WARN) -Iinclude $(SDL_CFLAGS) -o $@ $< $(BUILD)/libzyvideo.a $(BUILD)/libzyper.a \
	      $(AV_LIBS) $(SDL_LIBS) -lpthread -lm

# What it reads beside itself on a computer: the faces, its own words in
# each language (on a handheld the first are the system's and the second
# are in its pack)
$(BUILD)/fonts/menu.ttf: $(addprefix $(FONTS_FROM)/,$(FONTS))
	@mkdir -p $(@D)
	cp $^ $(@D)/

# ...the system's art, each design's still, and whose it is
$(BUILD)/art/NOTICE.txt: art-notice.txt $(ART)
	@mkdir -p $(@D)
	cp $(ART) $(@D)/
	cp art-notice.txt $@

$(BUILD)/i18n/en.txt: $(wildcard $(HELLO)/i18n/*.txt)
	@mkdir -p $(@D)
	cp $^ $(@D)/

# ...and its picture, which is its pack's icon
$(BUILD)/icon.png: $(HELLO)/icon.png
	@mkdir -p $(@D)
	cp $< $@

clean:
	rm -rf $(BUILD)
