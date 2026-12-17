CHECKS += check-dl-count
#| MENU > Downloads counts what a download gets (src/dlcount.c, src/scraper_screen.c's
#| `scraper_count_sys`, src/cheatsdl.c's `cheats_count_sys`), the real launcher headless as the R36S
#| with a second card in TF2 (`ZYPEROS_DOWNLOADS_TEST`'s `card2`, `count` and `sums` steps): with
#| the second card's games on the shelves, one system card game that lacks everything is each
#| kind's one to get and Download's four, none of the second card's games are cheats to check, a
#| Ports shelf with no cover source and no ScreenScraper id has no covers or videos to get, Splore's
#| entry is no game, and a system of the second card's alone is no system of the count (needs SDL2)

# The launcher as the R36S with a second card (tools/dl-count-check.py)
check-dl-count:
	@if pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then \
		$(MAKE) --no-print-directory native || exit 1; \
	fi
	@python3 tools/dl-count-check.py
