CHECKS += check-statepic
#| A save state's picture (`src/picname.h`, `src/picpng.h`, `src/picwrite.h`): the `.png`, the `.bmp`
#| a card has from before, and with both the one written nearest its state; a slot saved again has
#| the `.png` alone, and one the card does not take leaves the picture from before; the PNG the
#| same pixels as the frame, from a core's 16-bit and 32-bit formats

check-statepic: build-native/statepic-check
	@./build-native/statepic-check

build-native/statepic-check: tools/statepic-check.c src/picname.h src/picpng.h src/picwrite.h src/leftover.h src/safemove.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined -Isrc -o $@ tools/statepic-check.c -lz
