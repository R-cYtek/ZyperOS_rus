CHECKS += check-clip-walk
#| A clip of a rewind from end to end (tools/clip-walk-check.py): the real launcher in desk mode's
#| dummy window as the Pixel 2, with Diatom's desktop build and its stub core as the NES's. X while a
#| game is rewound saves one; Album has it, the newest, and A plays it; its menu's Name, Save This
#| Frame, Trim, Loop and Play from Here; B is Album again, with what was saved in it. The game's save,
#| its state, its time played and Recents are as they were, with a computer plugged in over it too; and a clip whose game is gone, one of
#| another version of the core and one cut short each say so; and VHS Effect until it is turned, on for a
#| clip, off for a recording of a game and for a film, each with its own (builds the host launcher)

# A clip saved, opened from Album and played (tools/clip-walk-check.py): Diatom
# and its stub built first. Skipped without SDL2.
check-clip-walk: native
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub >/dev/null && \
		'$(PYIMG)' tools/clip-walk-check.py; \
	else echo "check-clip-walk: skipped, no SDL2"; fi
