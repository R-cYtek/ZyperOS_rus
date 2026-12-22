CHECKS += check-reportlink
#| Report a Bug's link: the facts About shows, checked, and a QR code small enough for a 2.4-inch screen
check-reportlink: build-native/reportlink-check
	@./build-native/reportlink-check

build-native/reportlink-check: tools/reportlink-check.c src/reportlink.c src/reportlink.h src/qr.c src/qr.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g \
	      -o $@ tools/reportlink-check.c src/reportlink.c src/qr.c
