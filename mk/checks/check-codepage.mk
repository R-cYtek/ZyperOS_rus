CHECKS += check-codepage
#| every screen with a code to scan has it from src/codepage.c (DESIGN.md 11.16): no other file makes a code's
#| modules or draws them on a tile, and each file that has a code's text shows it with that page, its tile or
#| hands it to the one that does. Then the check against itself: a tile of a screen's own, a code's modules on
#| a screen and a new screen that shows its code another way, planted in a copy, must each be seen

check-codepage:
	@python3 tools/codepage-check.py
	@python3 tools/codepage-check.py --prove
