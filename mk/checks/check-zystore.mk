CHECKS += check-zystore
#@ handhelds
#| the app store's engine on the handheld (`store/`, `zystore`; `store/store.h` has its commands,
#| every exit status and the status file's lines), a program beside the launcher that does what
#| needs a signature or a checksum. Its rules by themselves (`tools/zystore-check.c`): the player's
#| words as bits; the manifest inside a pack against the list's record (another id, build, API
#| level, runtime or card folder, one thing more or fewer asked for, the same thing for another
#| reason: each refused); what an update adds; an installed app's line in `state.txt` (stopped
#| wins over update, an app from the card is never offered one and never left); a download's name
#| and a card folder's path, where no hostile name gives a path; the status file's lines in their
#| order. Then the program end to end (`tools/zystore-check.sh`), in the one build that takes its
#| keys, its catalog and its zyapp from the check (`-DZYSTORE_CHECK`), with a key from
#| `tools/catalog-key.sh`, lists signed with it, a web server on this computer and a stand-in for
#| `zyapp extract`: `refresh` takes a good list and keeps it, and refuses one signed by another
#| key, one with a changed byte, one with a lower `seq`, one of a later level and ones whose ids
#| and card folders would leave `Apps`, the old list kept each time, as with no network, and an
#| image with no key has no store; `install` lands the pack, its manifest and icon, `allowed` from
#| the words, `data/` and the card folder, asks when the words do not cover the record, and when
#| `--build` or `--folder` names another record than the list's (a yes for another build, for a
#| card folder of another name: status 6, nothing fetched, on install and on update), and
#| refuses a changed byte, a wrong size either way, a manifest of another id, build or asks, a pack
#| with no manifest, no room (the pack and the 200 MB floor) and a stopped build with nothing of it
#| left on the card; a download cut in the middle goes on from its byte, TERM keeps it and USR1
#| removes it; ids that are paths end with status 64 and nothing made; `update` keeps the data and
#| the allowed words, waits for a yes when it asks for more, leaves the older build as it was when
#| it fails, and leaves an app from the card and a running app alone; a `stop` line makes `gate`
#| refuse with the catalog's reason and `state.txt` say stopped, also after `state.txt` was changed
#| by hand; the build is the pack's own, whatever the manifest beside it claims (a later build
#| there changes nothing, for `gate`, `state.txt` or the update to the safe build) and whatever
#| zyapp's status said of the icon; where a stop line names the app, a pack that does not say its
#| build is stopped too (a file that is no pack, no manifest in it, one that breaks a rule, another
#| app's pack, no pack, no zyapp), and with no stop line for it a pack is not even opened; with no
#| list a handheld starts its apps; the list the image brought (`res/apps/lists`) holds where the
#| card keeps none, a spoiled one or an older one, and not over a newer one, no older list is
#| taken from the catalog, one that no key of the image signed is none, and each list in
#| `res/apps/lists` is signed by the store's key for the level in its name;
#| `remove` takes the folder with its data, leaves the card folder and follows no link; `art`
#| fetches the icon and pictures once, each checked, and for several apps every icon before any
#| picture and then the first app's pictures, four files at once at the most over connections it
#| keeps, each file on the card when it is whole while a slower one is held, what came staying
#| when it is told to stop or the network goes; `auto` asks for the list once a day, installs
#| the updates that ask for nothing new, passes a running app by, and stops at the card's floor
#| and with no network; the whole card as a word (`asks card` read from a list and kept, an install
#| and an update answered with status 6 until `--allow` has `card`, whatever other words it has,
#| the card's yes not standing for a card folder's, `allowed` holding it, and an update that adds
#| it waiting in `auto`); one copy runs at a time; the build an image carries has no option and no
#| variable for other keys; and the wiring: the cross build, the image's install, and `store` in
#| its "has" line only with zystore and a key both there (plastron's `has-store.sh`, run on
#| scratch folders). Under AddressSanitizer and UBSan where the compiler has them. Says it skipped
#| the second half without libcrypto, libcurl or OpenSSL 3. `remove` takes an app whose data is
#| 1500 folders deep, with 128 files to open at the most

check-zystore: build-native/zystore-check build-native/zystore.check build-native/zystore
	@./build-native/zystore-check
	@sh tools/zystore-check.sh

# The program twice for this computer: as an image carries it, and with
# -DZYSTORE_CHECK, the one build that takes its keys, its catalog and its
# zyapp from the check (store/store.h). Both link OpenSSL's libcrypto and
# libcurl, as System Update's program does; without them here the check says
# so and passes, as check-update does
STORE_SRC := store/main.c store/rules.c store/status.c src/appcat.c src/signed/appcat_kept.c \
             src/signed/listsign.c src/zypack.c src/zyapp.c src/atomic.c
STORE_HDR := store/store.h src/appcat.h src/appfirst.h src/appneeds.h src/signed/listsign.h src/zypack.h src/zyapp.h src/atomic.h
STORE_CC = $(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -DZYPEROS_VERSION='"check"' -Isrc -Istore
build-native/zystore: $(STORE_SRC) $(STORE_HDR) FORCE
	@mkdir -p build-native
	@if pkg-config --exists libcrypto libcurl 2>/dev/null; then \
		$(STORE_CC) -O2 $$(pkg-config --cflags libcrypto libcurl) -o $@ $(STORE_SRC) \
		      $$(pkg-config --libs libcrypto libcurl); \
	else printf '#!/bin/sh\nexit 0\n' > $@; chmod +x $@; fi
build-native/zystore.check: $(STORE_SRC) $(STORE_HDR) FORCE
	@mkdir -p build-native
	@if pkg-config --exists libcrypto libcurl 2>/dev/null; then \
		$(STORE_CC) -O1 -g $(CHECK_SAN) -DZYSTORE_CHECK $$(pkg-config --cflags libcrypto libcurl) -o $@ \
		      $(STORE_SRC) $$(pkg-config --libs libcrypto libcurl); \
	else printf '#!/bin/sh\nexit 0\n' > $@; chmod +x $@; fi

# The rules alone, which need neither library
build-native/zystore-check: tools/zystore-check.c store/rules.c store/status.c $(STORE_HDR) src/appcat.c src/zypack.c \
                            src/zyapp.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(CHECK_SAN) -Isrc -Istore \
	      -o $@ tools/zystore-check.c store/rules.c store/status.c src/appcat.c src/zypack.c src/zyapp.c
