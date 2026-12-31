CHECKS += check-pcmmix
#| the launcher's own mix, what a Bluetooth headset hears of the interface sounds and the menu
#| music together while the launcher holds it: a ring per player that wraps and never gives more
#| than it holds, the sum held to 16 bits, and the ramp to silence and back that a mute and a
#| hand-over make, with no step larger than its own

ifeq ($(shell uname -s),Linux)
check-pcmmix: build-native/mixbus-check
ifneq ($(shell pkg-config --exists sdl2 2>/dev/null && echo yes),)
MIX_MENU_SRC := src/bgm_out.c src/bgm.c src/bgm_dec.c src/bgm_tags.c src/bgm_ogg.c src/pcm_share.c
MIX_MENU_FLAGS := -DMIX_TEST_MENU -ffunction-sections -Wl,--gc-sections $(shell pkg-config --cflags sdl2)
MIX_MENU_LIBS := -Wl,--wrap=bgm_dec_read $(shell pkg-config --libs sdl2)
endif
build-native/mixbus-check: src/btvol.h $(MIX_MENU_SRC) src/bgm.h src/bgm_dec.h src/pcm_share.h

build-native/mixbus-check: tools/mixbus-check.c src/mixbus.c src/mixbus.h src/mixsession.h src/mixlevels.h src/pcmmix.c src/pcmmix.h src/pcm_out.h src/spawn.c src/spawn.h src/eqdsp.h src/eqtune.h src/eqtune_follow.h src/speakerhold.h src/xrunburst.h src/boost.h src/audioout.h diatom/port/mixgame.h
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O2 -g -Isrc $(MIX_MENU_FLAGS) -o $@ \
	      tools/mixbus-check.c src/pcmmix.c src/spawn.c $(MIX_MENU_SRC) -lm -lpthread $(MIX_MENU_LIBS)
endif
