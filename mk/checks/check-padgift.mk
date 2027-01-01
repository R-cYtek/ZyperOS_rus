CHECKS += check-padgift
#| who has the joypad while the in-game menu is over a port, at each moment, on a pad made in the
#| kernel (`/dev/uinput`; Linux, as root, with `sudo -n` where it may; skipped elsewhere):
#| portkeys's own lines (its read that stops at MENU let go, the menu started with the buttons'
#| files, the joypad taken and let go of) and the launcher's (`src/device/padgift.h`, `padq.h`):
#| a second MENU is the menu's whether it came before portkeys read the first, before the menu
#| looked for its buttons or while it did, and the first is not; after Continue or Quit, after a
#| menu that held the joypad itself, one that crashed with it held, and portkeys killed with the
#| menu up, the joypad is everybody's, and portkeys's again when it asks; one that another program
#| holds is left to it; and a joypad that goes away under the menu ends neither

check-padgift:
	@python3 tools/padgift-check.py
