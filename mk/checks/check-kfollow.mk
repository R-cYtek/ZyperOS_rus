CHECKS += check-kfollow
#| the kernel's log followed into the start's log on every handheld (`src/kfollow.h`), against a
#| stand-in for the kernel's 32 KB ring and /dev/kmsg: a tester's R36S-V22 start replayed (its
#| Wi-Fi chip's driver, Wi-Fi and card lines that name no USB, the start's lines with their times,
#| then its USB controller's 425-line burst): every line but the kernel's debug ones, the burst
#| whole when read as it comes, and read past when it overruns the ring, with the lines lost said
#| once; and launch.sh starts it once, and no start script reads /dev/kmsg with cat, which ends at
#| the first overrun

check-kfollow: build-native/kfollow-check
	@./build-native/kfollow-check
	@if grep -n 'cat /dev/kmsg' sd/*/device.sh sd/zyperos/launch.sh; then \
		echo "check-kfollow: a start script reads /dev/kmsg with cat, which ends at the kernel's first EPIPE"; \
		exit 1; fi
	@[ "$$(grep -c -e '--kernel-follow >> "$$LOG"' sd/zyperos/launch.sh)" = 1 ] || \
		{ echo "check-kfollow: launch.sh does not start the kernel's follow (zyperos.elf --kernel-follow) once"; exit 1; }
	@echo "check-kfollow: launch.sh starts the follow once, and no start script follows /dev/kmsg with cat"

build-native/kfollow-check: tools/kfollow-check.c src/kfollow.c src/kfollow.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g \
	      -o $@ tools/kfollow-check.c src/kfollow.c
