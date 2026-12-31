#@ skips: mac
CHECKS += check-wifi-name
#| a Wi-Fi network's name byte for byte (`src/wifi.c`), from what wpa_cli prints to the list, a join
#| and the saved networks: a plain name, an accent, emoji, 32 bytes of them and another that differs
#| in the last byte, quotes and a backslash, bytes that are no UTF-8, a tab and line ends, and a
#| name that is how the supplicant writes another one, each its own row, never cut or taken for
#| another; no row for a hidden network that sends zeros, a zero in a name or an escape the
#| supplicant does not write; the network it is on, a way back after a drop, and the name in a log
#| as the supplicant writes it; and (on Linux, where `src/wifi.c` has it) against a stand-in
#| supplicant that reads and prints names as wpa_supplicant 2.11 does and joins only the bytes and
#| the password that are in the air: joined, known after a restart and joined again with no password
#| asked, one entry each, forgotten alone, another handheld's saved once, joined for a while and let
#| go of; and a file from before, with a plain name, names written by hand and one as hex

check-wifi-name: build-native/wifiname-check
	@./build-native/wifiname-check

build-native/wifiname-check: tools/wifiname-check.c src/wifi.c src/wifi.h src/wifinow.c src/wifinow.h src/spawnread.c \
                             src/spawnread.h src/spawn.c src/spawn.h $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -Dsleep=held_sleep -DWPA_CLI='"./wpa_cli"' -DWPA_SOCK='"sock"' -O1 -g \
	      -o $@ tools/wifiname-check.c src/wifinow.c src/wifi.c src/spawnread.c src/spawn.c $(I18N_SRC)
