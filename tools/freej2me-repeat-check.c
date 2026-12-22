/* SPDX-License-Identifier: GPL-3.0-only */
/* A held key's repeats in a built FreeJ2ME-Plus, the J2ME shelf's core,
 * loaded and run as Diatom runs it (mk/freej2me-repeat-check.sh, which
 * mk/build-freej2me.sh runs on the core and the Java app it builds, before
 * they are installed).
 *
 * The core starts its Java app (from the system directory, on the runtime
 * beside it, as on a card's Bios/) and runs KeyProbe
 * (tools/freej2me-repeat-check/KeyProbe.java), a Canvas that counts the key
 * events it gets and paints the counts into the frame. This calls retro_run
 * at 60 Hz, as a frontend does, holds the d-pad's Down for a number of
 * frames through the core's input callback, lets go, and reads the counts:
 *
 *   - a tap of 6 frames (a tenth of a second) is one keyPressed, one
 *     keyReleased and no keyRepeated. Before mk/patches/freej2me-plus-key-
 *     repeat.patch the app sent keyRepeated on both of the core's messages
 *     of each frame a key was down (its request and its "frame
 *     processed"), from the first, so the game got 12, and a game that
 *     moves once per repeat moved 12 steps for one tap;
 *   - a hold of 60 frames (a second) repeats as upstream's c29f40f does: the
 *     first repeat 350 ms after the press, then one about every 33 ms, the
 *     count upstream's rule gives for these frame times (worked out below
 *     from the frames' own times, within 3).
 *
 *   freej2me-repeat-check CORE.so SYSDIR SAVEDIR GAME.jar
 *
 * SYSDIR holds freej2me_plus-lr.jar and the runtime's archive, as Bios/
 * does. Exit 0 when all hold. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "libretro.h"

/* Upstream's rule (src/org/recompile/freej2me/Libretro.java at c29f40f):
 * on each frame the core asks for, a key held since keyPressTime repeats
 * once now - keyPressTime >= 350 ms, and keyPressTime becomes
 * now - 350 + 33 */
#define REPEAT_START_MS 350
#define REPEAT_EVERY_MS 33

#define MARKER 0x12AB34u
#define TAP_FRAMES 6
#define HOLD_FRAMES 60
#define FRAME_NS 16666667L

static const char *sysdir, *savedir;
static int fails, down;
static unsigned long frames;
static uint32_t sq[5];          /* the five squares KeyProbe paints */
static unsigned fw, fh;         /* the last frame's size */
static uint32_t mid;            /* and its middle pixel, said when KeyProbe never shows */

static void check(int ok, const char *fmt, ...)
{
	va_list a;

	printf(ok ? "  ok   " : "  FAIL ");
	va_start(a, fmt);
	vprintf(fmt, a);
	va_end(a);
	printf("\n");
	if (!ok) fails++;
}

static void core_log(enum retro_log_level l, const char *fmt, ...)
{
	char line[1024];
	va_list a;

	if (l < RETRO_LOG_INFO) return;
	va_start(a, fmt);
	vsnprintf(line, sizeof line, fmt, a);
	va_end(a);
	printf("    core: %s%s", line, strchr(line, '\n') ? "" : "\n");
}

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = sysdir; return true;
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:   *(const char **)data = savedir; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
		printf("    core message: %s\n", ((const struct retro_message_ext *)data)->msg);
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool *)data = false;
		return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:
	case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK:
	case RETRO_ENVIRONMENT_SET_GEOMETRY:
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
	case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
	case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;

		/* The picture as the game paints it (no backlight color laid over
		 * it), the core's default phone size, and no sound: a check has no
		 * sound card */
		if (!strcmp(v->key, "freej2me_resolution")) { v->value = "240x320"; return true; }
		if (!strcmp(v->key, "freej2me_backlightcolor")) { v->value = "Disabled"; return true; }
		if (!strcmp(v->key, "freej2me_sound")) { v->value = "off"; return true; }
		return false;
	}
	default: return false;
	}
}

static void video(const void *d, unsigned w, unsigned h, size_t pitch)
{
	frames++;
	if (!d) return;
	fw = w;
	fh = h;
	mid = ((const uint32_t *)((const uint8_t *)d + h / 2 * pitch))[w / 2] & 0xFFFFFF;
	if (w < 40 || h < 8) return;
	for (int i = 0; i < 5; i++)
		sq[i] = ((const uint32_t *)((const uint8_t *)d + 3 * pitch))[i * 8 + 3] & 0xFFFFFF;
}
static void audio1(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio(const int16_t *d, size_t f) { (void)d; return f; }
static void poll_(void) {}
static int16_t input(unsigned port, unsigned dev, unsigned idx, unsigned id)
{
	(void)idx;
	return port == 0 && dev == RETRO_DEVICE_JOYPAD && id == RETRO_DEVICE_ID_JOYPAD_DOWN && down;
}

static void (*core_run)(void);
static struct timespec next;

static double now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

/* One frame at 60 Hz, as a frontend paces them; the time it was asked for */
static double frame(void)
{
	double t;

	clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
	t = now_ms();
	core_run();
	next.tv_nsec += FRAME_NS;
	if (next.tv_nsec >= 1000000000L) { next.tv_sec++; next.tv_nsec -= 1000000000L; }
	return t;
}

static void idle(int n)
{
	while (n-- > 0) frame();
}

/* Holds Down for n frames, then lets go; upstream's count of repeats for
 * those frames' times. The core asks the app for a frame before it sends
 * the frame's key changes (freej2me_libretro.c, retro_run), so the press
 * goes in after the first frame's request, and the frame that lets go still
 * asks for its frame with the key down: the requests at t[1] .. t[n]. */
static int hold(int n)
{
	double t[HOLD_FRAMES + 1], since;
	int expect = 0;

	down = 1;
	for (int i = 0; i < n; i++) t[i] = frame();
	down = 0;
	t[n] = frame();
	since = t[0];
	for (int i = 1; i <= n; i++) {
		if (t[i] - since >= REPEAT_START_MS) {
			expect++;
			since = t[i] - REPEAT_START_MS + REPEAT_EVERY_MS;
		}
	}
	printf("  held %d frames, %.0f ms from press to release\n", n, t[n] - t[0]);
	return expect;
}

int main(int argc, char **argv)
{
	void *h;
	struct retro_game_info game = {0};
	unsigned pressed0, released0;
	int expect;
	double start;

	if (argc != 5) {
		fprintf(stderr, "usage: %s CORE.so SYSDIR SAVEDIR GAME.jar\n", argv[0]);
		return 2;
	}
	sysdir = argv[2];
	savedir = argv[3];
	setvbuf(stdout, NULL, _IOLBF, 0);
	h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) { fprintf(stderr, "%s\n", dlerror()); return 1; }
#define SYM(n) ((typeof(&n))dlsym(h, #n))
	SYM(retro_set_environment)(env);
	SYM(retro_set_video_refresh)(video);
	SYM(retro_set_audio_sample)(audio1);
	SYM(retro_set_audio_sample_batch)(audio);
	SYM(retro_set_input_poll)(poll_);
	SYM(retro_set_input_state)(input);
	SYM(retro_init)();
	game.path = argv[4];
	if (!SYM(retro_load_game)(&game)) { printf("  FAIL the core took no game\n"); return 1; }
	core_run = SYM(retro_run);

	/* The Java app starts and the game paints its canvas */
	clock_gettime(CLOCK_MONOTONIC, &next);
	start = now_ms();
	while (sq[0] != MARKER && now_ms() - start < 60000) frame();
	check(sq[0] == MARKER, "KeyProbe is up, after %.1f s and %lu frames", (now_ms() - start) / 1e3, frames);
	if (sq[0] != MARKER) {
		printf("  the last frame: %ux%u, top left 0x%06X, middle 0x%06X\n", fw, fh, sq[0], mid);
		return 1;
	}
	idle(30);

	/* A tap */
	pressed0 = sq[1] >> 16;
	released0 = (sq[1] >> 8) & 0xFF;
	expect = hold(TAP_FRAMES);
	idle(45);
	check((sq[1] >> 16) == pressed0 + 1 && ((sq[1] >> 8) & 0xFF) == released0 + 1,
	      "a tap of %d frames is one keyPressed and one keyReleased (%u, %u)", TAP_FRAMES,
	      (sq[1] >> 16) - pressed0, ((sq[1] >> 8) & 0xFF) - released0);
	check(sq[2] == (uint32_t)expect, "a tap of %d frames repeats %d times, as upstream's rule gives (the game got %u)",
	      TAP_FRAMES, expect, sq[2]);

	/* A hold */
	expect = hold(HOLD_FRAMES);
	idle(45);
	check(sq[2] + 3 >= (uint32_t)expect && sq[2] <= (uint32_t)expect + 3,
	      "a hold of %d frames repeats %d times, as upstream's rule gives, within 3 (the game got %u)",
	      HOLD_FRAMES, expect, sq[2]);
	check(sq[3] != 0xFFFFFF && sq[3] >= REPEAT_START_MS - 50 && sq[3] <= REPEAT_START_MS + 120,
	      "its first repeat comes about %d ms after the press (%u ms)", REPEAT_START_MS, sq[3]);
	if (sq[2] > 1 && sq[3] != 0xFFFFFF) {
		double every = (double)(sq[4] - sq[3]) / (sq[2] - 1);
		check(every >= REPEAT_EVERY_MS - 6 && every <= REPEAT_EVERY_MS * 2,
		      "then one about every %d ms (%.1f ms)", REPEAT_EVERY_MS, every);
	}

	SYM(retro_unload_game)();
	SYM(retro_deinit)();
	printf(fails ? "freej2me-repeat-check: %d FAILED\n" : "freej2me-repeat-check: all hold\n", fails);
	return fails ? 1 : 0;
}
