CHECKS += check-lyrrun
#| Get Lyrics' run (src/lyrrun.h) against a network that answers by script: words found written beside
#| the song as its .lrc, a 404 and an instrumental said to the caller and no failure, a song with its
#| own file asked about by nobody, the gap between requests and their budget in any minute, a 429 and a
#| 503 given the time their Retry-After says and the song asked about again, a server that stays full
#| ending the run as busy, a song with no answer asked about again after 5, 15 and 30 s, so that a slow line (11 to 25 s an answer, one request in three with none) gets its songs, and only two songs in a row with none ending it as no network, a song's
#| job made when its turn comes and not before, a song gone from the library since the run was listed
#| passed over

check-lyrrun: build-native/lyrrun-check
	@./build-native/lyrrun-check

build-native/lyrrun-check: tools/lyrrun-check.c src/lyrrun.c src/lyrrun.h src/lyrfetch.c src/rajson.c src/urlenc.c src/atomic.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -DLYRRUN_QUIET -O1 -g -Isrc \
	      -o $@ tools/lyrrun-check.c src/lyrrun.c src/lyrfetch.c src/rajson.c src/urlenc.c src/atomic.c
