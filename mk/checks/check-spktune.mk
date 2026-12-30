CHECKS += check-spktune
#| Improved Speaker's setting (`src/spktune.c`) with each profile in `res/speaker`: Off with no key, a
#| new card's and an updated one's; On and Off kept and there at the next start; a change that the card
#| did not keep said, and the row and the sound left as the card has them; and tuned on the speaker
#| alone, by the launcher's own rule (`tune_tell` in `src/aout_route.c`): not with headphones in the
#| jack, not with a jack that has no answer, not on a USB-C adapter

check-spktune: build-native/spktune-check
	@./build-native/spktune-check

build-native/spktune-check: tools/spktune-check.c src/spktune.c src/spktune.h src/aout_route.c src/audioout.c src/eq.h \
		src/eqtune_follow.h src/eqtune_profile.h $(I18N_SRC) FORCE
	@mkdir -p build-native/spktune
	@sed -n '/^static void tune_tell(/,/^}/p' src/aout_route.c > build-native/spktune/tune_tell.inc
	@grep -q spktune_route build-native/spktune/tune_tell.inc || { echo "FAIL: no tune_tell in src/aout_route.c"; exit 1; }
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -Isrc -Ibuild-native/spktune -O1 -g \
		-o $@ tools/spktune-check.c src/audioout.c $(I18N_SRC) -lm
