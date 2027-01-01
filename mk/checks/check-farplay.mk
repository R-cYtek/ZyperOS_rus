CHECKS += check-farplay
#| a server's video in MP4's player (src/farplay.c), against a daemon and a transfer made up in the check:
#| held as what is here runs out and on again by itself, A's hold and its going on before and after each
#| answer, as it opens too, a jump to a place that has not come, a headset's key, the server's no and its
#| silence
check-farplay:
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g $$(pkg-config --cflags sdl2) -o build-native/farplay-check \
	      tools/farplay-check.c src/farplay.c
	@./build-native/farplay-check
