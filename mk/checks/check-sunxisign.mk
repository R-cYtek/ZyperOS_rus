CHECKS += check-sunxisign
#| the sign of a recording and of a share on the A133's own layer (`src/sunxisign.h`, `src/sunxi_layer.h`)
#| and the capture that reads it back (`src/zycap/fb/fbdev.c`), all whole, against one display engine made
#| there that keeps a layer past its program's end: each point where the Brick's panel and the Smart Pro's
#| turned one have it; no signed picture where the sign went away in the middle, its program ended, it is
#| under fb0's layer or off the panel; the lock held by a program that stands still; pictures of a game
#| that flips faster than a copy, and for the log what the copies, NV12 and the waits for a flip took, how
#| many copies met one, and in a test version alone, three times at most, what two cores take for a page; the
#| launcher's part and Diatom's, cut out of `src/device/brick.c` and
#| `diatom/port/brick.c`: off at each stop, and nothing asked of the display by a frame while nobody
#| records or shares
.PHONY: check-sunxisign
SUNXISIGN_DIR := build-native/sunxisign
# <linux/fb.h> on a computer that has none
SUNXISIGN_INC := $(if $(wildcard /usr/include/linux/fb.h),,-Itools/fbstub)
check-sunxisign: build-native/sunxisign-check
	@./build-native/sunxisign-check

build-native/sunxisign-check: tools/sunxisign-check.c tools/fbstub/linux/fb.h src/sunxisign.c src/sunxisign.h src/sunxi_layer.h \
                              src/recplane.h src/zycap/fb/fbdev.c src/zycap/fb/fbread.h src/zycap/spent.h src/device/brick.c \
                              diatom/port/brick.c diatom/port/recpill.h FORCE
	@mkdir -p $(SUNXISIGN_DIR)
	@awk '/^static sunxisign_panel sign_panel/,/^bool plat_sign_shown/' src/device/brick.c > $(SUNXISIGN_DIR)/sunxisign_launcher.h
	@awk '/^void device_display_(release|take)\(void\)/ { sub(/device_display_/, "sunxisign_"); sub(/^/, "static "); f = 1 } \
	      f && !/display_gamma|motor_safe/ { print } /^}/ { f = 0 }' src/device/brick.c | \
		sed '/^#ifdef BRICK_HW/d; /^#ifdef ZYPEROS_DESK/,/^#endif/d; /^#endif/d' >> $(SUNXISIGN_DIR)/sunxisign_launcher.h
	@grep -E '^#define RECPILL_EXIT |^static inline bool recpill_live\(' diatom/port/recpill.h > $(SUNXISIGN_DIR)/sunxisign_diatom.h
	@awk '/^static pthread_mutex_t g_beside_mx/ { f = 1 } f { print } f && /^static void rec_beside\(int/ { last = 1 } \
	      last && /^}/ { exit }' diatom/port/brick.c >> $(SUNXISIGN_DIR)/sunxisign_diatom.h
	@test $$(grep -c 'sunxisign_' $(SUNXISIGN_DIR)/sunxisign_launcher.h) -ge 5 && test $$(grep -c 'sunxisign_' $(SUNXISIGN_DIR)/sunxisign_diatom.h) -ge 4 || \
		{ echo "  FAIL check-sunxisign: src/device/brick.c or diatom/port/brick.c has its part elsewhere now"; exit 1; }
	@grep -q '^	rec_beside_off();' diatom/port/brick.c && \
		awk '/^static void give_display\(void\)/,/^}/' diatom/port/brick.c | grep -q 'rec_beside_off();' && \
		awk '/^static void cpu_present_stop\(diatom_park park_mode\)$$/,/^}/' diatom/port/brick.c | grep -q 'rec_beside_off();' || \
		{ echo "  FAIL check-sunxisign: a stop in diatom/port/brick.c leaves the sign up"; exit 1; }
	@grep -q '^$$(BUILD)/zycap:.* $$(OBJ)/flags$$' mk/cross.mk || \
		{ echo "  FAIL check-sunxisign: mk/cross.mk does not make zycap again for another version: a release could have a test version's trial"; exit 1; }
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined \
	      -DSUNXI_LAYER_LOCK='"$(SUNXISIGN_DIR)/lock"' -Isrc -I$(SUNXISIGN_DIR) $(SUNXISIGN_INC) \
	      -o $@ tools/sunxisign-check.c -lpthread
