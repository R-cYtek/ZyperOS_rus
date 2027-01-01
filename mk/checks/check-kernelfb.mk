CHECKS += check-kernelfb
#@ handhelds
#| the kernel's own frame buffer, which a DRM handheld's panel shows while no program has the display
#| (`src/kernelfb.h`), on files in the place of `/dev/fb0` and its sysfs folder. The launcher's part, cut
#| out of `src/device/pixel2.c` as it is, on SDL's software renderer: the first home the start drew there
#| is gone once the launcher's own first frame is up, and stays under a first frame that did not get the
#| display and under the in-game menu over a port; as the launcher ends its last frame is there, and
#| none from the in-game menu, before a first frame or with the light off; the shelf for launch.sh is
#| saved only where the frame buffer takes the panel's rows as they are; and a frame buffer of another
#| size, depth, row or pan is given no picture. Then launch.sh's `run_port` with stand-ins: the loading
#| screen there before splash holds it, the shelf before splash ends and still as the launcher comes
#| back, black at a power-off, and nothing written on a handheld with no DRM splash. By bash and by
#| BusyBox's shell, an image's, where the computer has it: the loading screen held whichever of launch.sh's
#| jobs ends while it waits for splash's word, the pipe of that word in splash's hands alone, and the port
#| started where splash is missing, killed, no program at all or gone with no word, and where that pipe
#| cannot be made or opened. An app's is in
#| `check-app-run`. The first half is skipped without SDL2

KFB_DIR := build-native/kernelfb

check-kernelfb:
	@if pkg-config --exists sdl2 2>/dev/null; then \
		mkdir -p $(KFB_DIR); : > $(KFB_DIR)/cut.inc; \
		for f in read_hidden plat_save_screen_hidden plat_save_back leave_last_frame plat_present; do \
			awk -v f="$$f" '$$0 ~ "^[a-z][a-z *]*[ *]" f "\\(" && !/;$$/ { on = 1 } on { print } on && /^}/ { found = 1; exit } END { exit !found }' \
				src/device/pixel2.c >> $(KFB_DIR)/cut.inc || { echo "  FAIL check-kernelfb: no $$f in src/device/pixel2.c"; exit 1; }; \
		done; \
		$(CC) -std=gnu11 -Wall -Wextra -Wno-unused-function -O1 -g $$(pkg-config --cflags sdl2) -Isrc -I$(KFB_DIR) \
			-o $(KFB_DIR)/check tools/kernelfb-check.c $$(pkg-config --libs sdl2) || exit 1; \
		ZYPEROS_HEADLESS=1 SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./$(KFB_DIR)/check || exit 1; \
	else echo "check-kernelfb: the launcher's part skipped, no SDL2"; fi
	@python3 tools/kernelfb-check.py
