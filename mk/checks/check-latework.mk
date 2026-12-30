CHECKS += check-latework
#| work that can wait (`src/latework.h`): none before the home's first frame nor in the ten seconds
#| after it, none from a game's start until ten seconds after its end (the in-game menu open for a
#| minute and a game with no pass of this loop too), a game before the first frame starts nothing,
#| none while the whole screen is recorded nor in the ten seconds after, over a game too; Immich's backup
#| alone held by a share that somebody watches too, and let go by neither while the other goes on; the
#| start's end is said once and for good, and the clock's wrap changes nothing; and a device's own late
#| work (`device_late` in `sd/zyperos/launch.sh`): once a boot, on the launcher's word on a FIFO or when
#| a launcher ends with no home drawn, never twice (a launcher that dies after its word, one that fails
#| again and again, the script run again after USB Drive), and nobody waits when nobody reads;
#| and whether ZyperOS may be stopped for it, answered by the launcher from the home alone with nothing at
#| work, a second FIFO that each launcher looks at and that a launcher with no home drawn answers by its end

check-latework: build-native/latework-check
	@./build-native/latework-check
	@for f in $$(awk '/^typedef struct/ { on = 1 } /^} latework;/ { on = 0 } on && /;/ { sub(/;.*/, ""); if ($$NF != "over") print $$NF }' src/latework.h); do \
		grep -q "load_n(&g_late.$$f," src/main.c && grep -q "store_n(&g_late.$$f," src/main.c || \
			{ echo "  FAIL src/main.c does not load and store latework's $$f"; exit 1; }; done
	@grep -q 'latework_stop_may(&l, now, g_late_after, g_ctl_shelf_pass,' src/main.c && \
		grep -A 4 'latework_hook_start(STOP_HOOK) <= 0' src/main.c | grep -q 'raise(SIGTERM);' || \
		{ echo "  FAIL src/main.c does not answer from the home alone, or goes on after its answer"; exit 1; }
	@[ "$$(sed -n 's/^#define STOP_HOOK LATE_HOOK "\(.*\)"$$/\1/p' src/main.c)" = .stop ] && \
		grep -q '^CLOSED_ASK=.*/run/zyperos-late.stop}$$' plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick || \
		{ echo "  FAIL the launcher and init.d/brick do not name one FIFO"; exit 1; }
	@sh tools/latehook-check.sh

build-native/latework-check: tools/latework-check.c src/latework.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O2 -g \
	      -o $@ tools/latework-check.c
