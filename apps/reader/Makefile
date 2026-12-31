# SPDX-License-Identifier: MIT
# Books, the ebook reader (a ZyperOS app on libzyper): its checks for the
# computer you are at.
#
#     make check            every check of the reader's own code
#     make BUILD=DIR check  somewhere else
#
# The checks are built with the address and undefined-behavior sanitizers:
# the reader opens files that anybody made, so a read past an end must fail
# a check and never pass by luck. They need a C compiler and python3 (the
# fixtures are made here, the same bytes every time; no book is downloaded).
BUILD ?= build
CC ?= cc
PYTHON ?= python3

WARN := -Wall -Wextra -Werror
CHECK_CFLAGS := -std=gnu11 -O1 -g $(WARN) -fsanitize=address,undefined -fno-sanitize-recover=undefined

.PHONY: check check-unzip check-markup check-epub check-css check-doc check-layout check-hyphen check-starter check-store check-kept check-find check-other check-words check-popups check-real clean
check: check-unzip check-markup check-epub check-css check-doc check-layout check-hyphen check-starter check-store check-kept check-find check-other check-words check-popups

$(BUILD)/unzip-check: check/unzip-check.c src/unzip.c src/unzip.h src/err.h
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/unzip-check.c src/unzip.c

check-unzip: $(BUILD)/unzip-check check/zip-fixtures.py
	@rm -rf $(BUILD)/fix/zip
	$(PYTHON) -I check/zip-fixtures.py $(BUILD)/fix/zip
	./$(BUILD)/unzip-check $(BUILD)/fix/zip

$(BUILD)/markup-check: check/markup-check.c src/markup.c src/markup.h
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/markup-check.c src/markup.c

check-markup: $(BUILD)/markup-check
	./$(BUILD)/markup-check

$(BUILD)/epub-check: check/epub-check.c src/epub.c src/epub.h src/markup.c src/markup.h src/unzip.c src/unzip.h src/err.h
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/epub-check.c src/epub.c src/markup.c src/unzip.c

check-epub: $(BUILD)/epub-check check/epub-fixtures.py
	@rm -rf $(BUILD)/fix/epub
	$(PYTHON) -I check/epub-fixtures.py $(BUILD)/fix/epub
	./$(BUILD)/epub-check $(BUILD)/fix/epub

$(BUILD)/css-check: check/css-check.c src/css.c src/css.h
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/css-check.c src/css.c

check-css: $(BUILD)/css-check
	./$(BUILD)/css-check

DOC_SRC := src/doc.c src/css.c src/epub.c src/other.c src/markup.c src/unzip.c
$(BUILD)/doc-check: check/doc-check.c $(DOC_SRC) $(wildcard src/*.h)
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/doc-check.c $(DOC_SRC)

check-doc: $(BUILD)/doc-check check/doc-cases.txt
	./$(BUILD)/doc-check check/doc-cases.txt

$(BUILD)/layout-check: check/layout-check.c src/layout.c $(DOC_SRC) $(wildcard src/*.h)
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/layout-check.c src/layout.c $(DOC_SRC)

check-layout: $(BUILD)/layout-check
	./$(BUILD)/layout-check

$(BUILD)/hyphen-check: check/hyphen-check.c src/hyphen.c src/hyphen.h
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/hyphen-check.c src/hyphen.c

check-hyphen: $(BUILD)/hyphen-check $(wildcard data/hyph/*.txt)
	./$(BUILD)/hyphen-check data/hyph

$(BUILD)/starter-check: check/starter-check.c src/starter.c src/starter.h
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/starter-check.c src/starter.c

check-starter: $(BUILD)/starter-check
	@chmod -R u+w $(BUILD)/fix/starter 2>/dev/null; rm -rf $(BUILD)/fix/starter; mkdir -p $(BUILD)/fix
	./$(BUILD)/starter-check $(BUILD)/fix/starter

# What the reader keeps, with the SDK's two save calls stood in by the
# check: it needs the SDK's and SDL's headers, and links neither
$(BUILD)/store-check: check/store-check.c src/store.c src/app.h
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -I../../sdk/include $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags 2>/dev/null) -o $@ check/store-check.c src/store.c

check-store: $(BUILD)/store-check
	./$(BUILD)/store-check

# What the shelf knows of its books between starts: the list and the covers
$(BUILD)/kept-check: check/kept-check.c src/kept.c src/kept.h src/err.h
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/kept-check.c src/kept.c

check-kept: $(BUILD)/kept-check
	./$(BUILD)/kept-check

# Looking for words in a book's text
$(BUILD)/find-check: check/find-check.c src/find.c src/find.h
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/find-check.c src/find.c

check-find: $(BUILD)/find-check
	./$(BUILD)/find-check

# A book that is one file and no EPUB: plain text, a web page
$(BUILD)/other-check: check/other-check.c $(DOC_SRC) $(wildcard src/*.h)
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/other-check.c $(DOC_SRC)

check-other: $(BUILD)/other-check
	./$(BUILD)/other-check

# Its words in the other ten languages, held to the source's keys
check-words: tools/words.py $(wildcard i18n/*.txt) $(wildcard src/*.c)
	$(PYTHON) tools/words.py --check

# Its pop-up texts, held to a pop-up's two lines on every handheld
check-popups: ../../sdk/bin/zyper-popups.py $(wildcard i18n/*.txt) $(wildcard src/*.c)
	$(PYTHON) ../../sdk/bin/zyper-popups.py .

# Real books, which are not in the repository: a folder of them, a book a
# folder (BOOKS). With none there the check says so and passes.
BOOKS ?= $(HOME)/Documents/ZyperOS/reader-books
$(BUILD)/real-check: check/real-check.c $(DOC_SRC) $(wildcard src/*.h)
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -o $@ check/real-check.c src/layout.c $(DOC_SRC)

check-real: $(BUILD)/real-check
	@if ls $(BOOKS)/*/*.epub > /dev/null 2>&1; then ./$(BUILD)/real-check $(BOOKS)/*/*.epub; \
	else echo "check-real: skipped, no books in $(BOOKS)"; fi

# The same with no sanitizers and the compiler's best: for its times
$(BUILD)/real-fast: check/real-check.c src/layout.c $(DOC_SRC) $(wildcard src/*.h)
	@mkdir -p $(BUILD)
	$(CC) -std=gnu11 -O2 $(WARN) -o $@ check/real-check.c src/layout.c $(DOC_SRC)

# The reader itself for this computer, on the SDK's library (make sdk at
# the repository's top makes it): build/books FILE.epub
SDK ?= ../../sdk
SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags 2>/dev/null)
SDL_LIBS := $(shell pkg-config --libs sdl2 SDL2_ttf 2>/dev/null || echo `sdl2-config --libs 2>/dev/null` -lSDL2_ttf)
APP_SRC := src/main.c src/shelf.c src/kept.c src/page.c src/store.c src/find.c src/ui.c src/layout.c src/hyphen.c src/starter.c $(DOC_SRC)

# What it reads from its pack is beside the program on a computer, where
# the SDK keeps the app's own saves in .zyper/data and makes the card's
# folder as media/Books
# What the pack carries that is not in the repository (sources.txt): the
# two faces for Chinese and Japanese. Fetched once, into their place here,
# and held to their sums each time; with one missing or another file
# nothing below is made.
.PHONY: sources pack
sources:
	@sh tools/sources.sh

# The pack for the handhelds (sdk/docs/commands.md). It fetches nothing: a
# file of sources.txt that is not there, or is another file, stops it.
pack:
	sh tools/sources.sh --check
	$(SDK)/bin/zyper pack

.PHONY: app
app: sources $(BUILD)/books
	@cp -R data i18n zyper.manifest $(BUILD)/
# (the library of this SDK as it is now: with one built before a change the
# checks would pass on code that is no more)
$(SDK)/build/libzyper.a: $(wildcard $(SDK)/src/*.c $(SDK)/src/*.h $(SDK)/include/zyper/*.h)
	$(MAKE) --no-print-directory -C $(SDK) build/libzyper.a
$(BUILD)/books: $(APP_SRC) $(wildcard src/*.h) $(SDK)/build/libzyper.a
	@mkdir -p $(BUILD)
	$(CC) -std=gnu11 -O2 -g $(WARN) -I$(SDK)/include $(SDL_CFLAGS) -o $@ $(APP_SRC) $(SDK)/build/libzyper.a $(SDL_LIBS) -lm

# A generated EPUB only. No downloads, starter books or handheld compiler.
.PHONY: check-text
check-text: $(BUILD)/books check/text-check.py check/notes-book.py tools/keys.awk
	$(MAKE) --no-print-directory -C $(SDK) build/fonts/menu.ttf
	$(PYTHON) -B check/text-check.py $(BUILD)/books $(SDK)

# The reader itself driven through every screen with no window
# (check/screens-check.sh). It needs the SDK's library and SDL2. It is the
# plain build: on a Mac, SDL's library does not load beside the address
# sanitizer and opens a dialog to say so, and a check opens no window. The
# parts under the screens have the sanitizers in their own checks.
.PHONY: check-screens
check-screens: app check/screens-check.sh check/notes-book.py tools/keys.awk
	sh check/screens-check.sh $(BUILD)/books $(SDK) $(PYTHON)

# The reader itself with the sanitizers, walked through the pack's books
# with no window (check/walks-check.sh): what the screens check runs plain.
# The SDK's library is built with them too, in sdk/build-san: what the
# reader hands a call of the library (a typeface it closed) is read inside
# the library, where a plain build of it says nothing.
# It runs on Linux. On a Mac, where SDL's library does not load beside the
# address sanitizer, it is run in a Linux container with the SDK's library
# built there, on a copy of sdk/, design/fonts/ and apps/reader/:
#     make -C sdk build/libzyper.a build/fonts/menu.ttf && make -C apps/reader check-walks
SAN := -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
$(SDK)/build-san/libzyper.a: $(wildcard $(SDK)/src/*.c $(SDK)/src/*.h $(SDK)/include/zyper/*.h)
	$(MAKE) --no-print-directory -C $(SDK) BUILD=build-san CC="$(CC) $(SAN)" build-san/libzyper.a
$(BUILD)/books-san: $(APP_SRC) $(wildcard src/*.h) $(SDK)/build-san/libzyper.a
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -fno-omit-frame-pointer -I$(SDK)/include $(SDL_CFLAGS) -o $@ $(APP_SRC) $(SDK)/build-san/libzyper.a $(SDL_LIBS) -lm
# The same with four typefaces kept open in place of 28: a page has more, so
# faces are closed and opened again in the middle of every page's work
$(BUILD)/books-san-few: $(APP_SRC) $(wildcard src/*.h) $(SDK)/build-san/libzyper.a
	@mkdir -p $(BUILD)
	$(CC) $(CHECK_CFLAGS) -fno-omit-frame-pointer -DFACES_MOST=4 -I$(SDK)/include $(SDL_CFLAGS) -o $@ $(APP_SRC) $(SDK)/build-san/libzyper.a $(SDL_LIBS) -lm
.PHONY: check-walks
ifeq ($(shell uname),Darwin)
check-walks:
	@echo "check-walks: it runs on Linux (on a Mac: in a Linux container, as the Makefile says)"; exit 1
else
check-walks: $(BUILD)/books-san $(BUILD)/books-san-few app check/walks-check.sh check/notes-book.py tools/keys.awk
	sh check/walks-check.sh $(BUILD)/books-san $(SDK) $(PYTHON) $(BUILD)/books-san-few
endif

# The store's pictures, from the reader itself (shots/1.png to 5.png)
.PHONY: shots
shots: app tools/make-shots.sh tools/bmp-to-png.py tools/keys.awk
	sh tools/make-shots.sh $(BUILD)/books $(SDK) shots $(PYTHON)

clean:
	rm -rf $(BUILD)
