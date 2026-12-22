CHECKS += check-dl-count
#| MENU > Downloads counts what a download gets (src/dlcount.c, src/scraper_screen.c's
#| `scraper_count_sys`, src/cheatsdl.c's `cheats_count_sys`, src/radl.c's `radl_plan_card2`), the
#| real launcher headless as the R36S with a second card in TF2 as ROCKNIX leaves one
#| (`ZYPEROS_DOWNLOADS_TEST`'s `card2`, `count`, `sums` and `card2=in|out` steps): with its card in,
#| each kind counts the system card's one game that lacks it and the second card's games that lack it
#| (its `gb` and `gbc` folders their systems', a system of the second card's alone a system of the
#| count); the card pulled with the page open (cardslot's state `absent`), counted again with none of
#| its games; back in, its games again; a Ports shelf with no cover source and no ScreenScraper id has
#| no covers or videos to get and Splore's entry is no game throughout (needs SDL2)

# The launcher as the R36S with a second card (tools/dl-count-check.py)
check-dl-count:
	@if pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then \
		$(MAKE) --no-print-directory native || exit 1; \
	fi
	@python3 tools/dl-count-check.py
