CHECKS += check-farvid-wait
#| a stalled video source with a local clock, duplicate prefixes, progress, pause, cancellation and retry
check-farvid-wait:
	@mkdir -p build-native
	$(CC) -std=gnu11 -D_GNU_SOURCE -O1 -g -Wall -Wextra -fsanitize=address,undefined \
	      -o build-native/farvid-wait-check tools/farvid-wait-check.c -lpthread
	@./build-native/farvid-wait-check
