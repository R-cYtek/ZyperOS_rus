CHECKS += check-tapewords
#@ handhelds
#| the words over a game on a rewind's tape, in each language: the launcher draws them
#| (src/tapewords.c), Diatom reads the file (diatom/src/tapewords.h), every line it writes is there
#| and fits a small picture, and a file cut short is refused, under the address sanitizer. English
#| is Diatom's own letters. KEEP=DIR keeps the pictures

check-tapewords: native
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined -Idiatom/src \
		      -o build-native/tapewords-test diatom/test/tapewords_test.c diatom/src/tapelook.c diatom/src/tapewords.c -lm && \
		$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g \
		      -o build-native/tapehud-check tools/tapehud-check.c src/hud.c $(DEVICE_PROFILES) -lm && \
		./build-native/tapehud-check && \
		python3 tools/tapewords-check.py $(if $(KEEP),--keep $(KEEP)); \
	else echo "check-tapewords: skipped, no SDL2"; fi
