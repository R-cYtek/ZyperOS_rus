CHECKS += check-powerplace
#| the place in a game that a power-off leaves, and the next start, with the real host launcher and a
#| stand-in Diatom: the record of the game (`.playing`, src/place.c) says "off" and "asked" before
#| Diatom hears STOP, and "off" again once the way out is done, but not for a game that stood still
#| until the launcher ended it: its next start is the home; and the next start on each record.
#| With the way out not done, a state from the minute after the press goes on (by its name, or
#| whole and still a `.tmp`, which is taken), and with none, a part of one, or one from another
#| time, it is the home; with it done, or marked by a launcher from before "asked", back into the
#| game; unmarked, the home, and the game opened from there on a whole state that had no name yet
#| (builds the host launcher)

check-powerplace: native
	@SDL_VIDEODRIVER=dummy python3 tools/powerplace-check.py
