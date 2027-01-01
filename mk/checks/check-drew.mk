CHECKS += check-drew
#| splash's note of a port that something else than the second Mesa drew (`splash/src/drew.h`,
#| `SPLASH_DREW`), with a display and a clock of its own: a minute of another picture in all makes it,
#| once; the loading screen itself, a panel with no picture, the in-game menu over the port and the
#| time asleep do not count, and a start that asks for none looks at nothing

check-drew: build-native/drew-check
	@./build-native/drew-check

build-native/drew-check: tools/drew-check.c plastron/buildroot/package/splash/src/drew.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g -o $@ tools/drew-check.c
