CHECKS += check-wholesave
#| A save written over the one before (`src/wholesave.h`), the power gone at every step of it, on
#| scratch folders: writes on the card in any order and in part, a length without its bytes, a name
#| without its file, and the start after it cut too. The save is the one before or the new one, all
#| files of one of them, and the new one once it was said to be done; every fsync in it is needed
#| (each left out in turn loses a save); the same with a clock that is wrong or jumps between two
#| starts; a full card from each write on leaves the one before or has the new one; a card that
#| answers no flush, or a bad place in it, stops no other save; and a later save of another version
#| or another handheld stays. And the PSP's and PICO-8's cores have the same file
#| (`mk/patches/ppsspp-save-whole.patch`, `mk/patches/fake08-save-whole.patch`), and PICO-8's says a
#| save that failed in the words that Diatom knows
check-wholesave: build-native/wholesave-check
	@./build-native/wholesave-check
	@for p in ppsspp fake08; do \
		sed -n '/^+++ b\/.*\/wholesave\.h/,/^diff /p' mk/patches/$$p-save-whole.patch | sed -n 's/^+\([^+].*\)$$/\1/p; s/^+$$//p' | \
			cmp -s - src/wholesave.h || { echo "mk/patches/$$p-save-whole.patch has another wholesave.h than src/"; exit 1; }; \
	done
	@w=$$(sed -n 's/^#define SAVE_LOST \("[^"]*"\)$$/\1/p' diatom/src/env.c); test -n "$$w" && grep -qF "$$w" mk/patches/fake08-save-whole.patch || \
		{ echo "PICO-8's core and diatom/src/env.c have other words for a save that failed"; exit 1; }

build-native/wholesave-check: tools/wholesave-check.c src/wholesave.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(CHECK_SAN) -o $@ tools/wholesave-check.c
