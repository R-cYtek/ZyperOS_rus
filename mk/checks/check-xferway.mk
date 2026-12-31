CHECKS += check-xferway
#| File Transfer's way in and heading on the real launcher's shots: over the USB cable
#| zyperos.local first and the cable's own address under it or beside the PIN, over Wi-Fi the
#| address first (http:// on the cable's name in the way in, bare in the heading), never the
#| handheld's own name, and the address alone with no name; Y Flash Drive in the legend
#| over the cable only where the port offers it, under the loading bar, the way in and a stalled
#| step alike, never over Wi-Fi (builds the host launcher; skips without SDL2)

# Display-only resolution, with a synthetic responder and no sockets.
check-xferway: build-native/localaddress-check

build-native/localaddress-check: tools/localaddress-check.c src/localaddress.h src/mdns.h FORCE
	@mkdir -p build-native
	$(CC) -std=c11 -Wall -Wextra -Isrc -o $@ tools/localaddress-check.c
	@./$@
	@CC='$(CC)' python3 tools/localaddress-owners-check.py
