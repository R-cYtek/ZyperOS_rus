CHECKS += check-dl-shelf
#| MENU > Downloads counts a shelf with EmulationStation's pictures and videos (src/dlcount.c,
#| src/scraper_screen.c's `scraper_part_list`, src/esmedia.c's `es_take`), the real launcher headless:
#| pictures by the game's name, by gamelist.xml alone, named there and gone, and the shelf's own; the
#| covers missing and the videos to get are right, the page's list of the games agrees with a look at
#| the card, and the launcher's loop looks at no file of the shelf while it counts (tools/cardlooks.c
#| loaded into it), which held it for a minute on an exFAT card of 9,785 games; the reader of a slow
#| second card (tools/slowcard.c) stops at the folder it is in for Eject, for the card pulled and for
#| POWER (needs SDL2)

# The launcher on a shelf of 240 games (tools/dl-shelf-check.py)
check-dl-shelf:
	@if pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then \
		$(MAKE) --no-print-directory native || exit 1; \
	fi
	@python3 tools/dl-shelf-check.py
