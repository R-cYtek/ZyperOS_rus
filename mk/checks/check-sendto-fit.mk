CHECKS += check-sendto-fit
#@ handhelds
#| Send To's list with 1, 3, 4, 8 and 12 handhelds near, with games, a port and an app's files, as
#| each handheld and in every language (`--sendto-fit`): the cursor walked down, round and back
#| up, its row, the size and the key hints seen whole at every place (builds the host launcher;
#| skips without SDL2)
.PHONY: check-sendto-fit
check-sendto-fit: $(I18N_SRC)
	@if pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then \
		$(MAKE) --no-print-directory native || exit 1; \
	fi
	@python3 tools/sendto-fit-check.py
