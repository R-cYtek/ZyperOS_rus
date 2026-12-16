CHECKS += check-pmmod
#| ZyperOS's mod file for PortMaster (`res/portmaster/mod_ZyperOS.txt`) keeps PortMaster's own
#| pm_platform_helper, run in bash in a port script's order over a funcs.txt shaped as each
#| PortMaster's: over 2026.06.23-0015's it closes the message's window (pugwash) before the game,
#| over 2026.10's portmsg too, and over one from before 2025-10-25, which has none, it is there and
#| does nothing; 1.1.2's mod file, whose empty helper left the window open under the game (the
#| "Extracting game data" message flashing over a port's first start on the Brick), fails the first two

check-pmmod:
	@sh tools/pmmod-check.sh
