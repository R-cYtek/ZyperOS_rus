CHECKS += check-latework
#| work that can wait (`src/latework.h`): none before the home's first frame nor in the ten seconds
#| after it, none from a game's first pass until ten seconds after its last, a game before the first
#| frame starts nothing, the start's end is said once and for good, and the clock's wrap changes nothing

check-latework: build-native/latework-check
	@./build-native/latework-check

build-native/latework-check: tools/latework-check.c src/latework.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O2 -g \
	      -o $@ tools/latework-check.c
