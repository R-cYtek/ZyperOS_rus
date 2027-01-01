/* SPDX-License-Identifier: GPL-3.0-only */
/* splash's note of a port that something else drew (plastron's
 * package/splash/src/drew.h), run with a display and a clock made here:
 * launch.sh starts a port again, or does not, by that note.
 *
 *     make check-drew */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <stdint.h>

/* The parts of libdrm that it asks */
typedef struct { uint32_t buffer_id; } drmModeCrtc;
static drmModeCrtc crtc;
static bool gone;
static int given;

static drmModeCrtc *drmModeGetCrtc(int fd, uint32_t id)
{
	if (gone || fd != 7 || id != 31) return NULL;
	given++;
	return &crtc;
}

static void drmModeFreeCrtc(drmModeCrtc *c) { if (c) given--; }

#include "../plastron/buildroot/package/splash/src/drew.h"

#define MINE 5u
#define THEIRS 9u

static int fails;
static double now = 100;
static char note[64] = "/tmp/drew-check-XXXXXX", menu[80];

#define CHECK(cond, what) do { if (!(cond)) { printf("  FAIL %s\n", what); fails++; } else printf("  ok   %s\n", what); } while (0)

static bool there(void) { return access(note, F_OK) == 0; }

static void start(void)
{
	unlink(note);
	drew_open(now);
}

/* `s` seconds with `fb` on the panel, a look each `step` */
static void show(uint32_t fb, double s, double step)
{
	double end = now + s;

	crtc.buffer_id = fb;
	while (now + step <= end + 1e-6) {
		now += step;
		if (drew.file) drew_tick(now, 7, 31, MINE);
	}
}

int main(void)
{
	int fd = mkstemp(note);

	printf("check-drew: splash's note of a port that something else drew\n");
	if (fd < 0) { perror("mkstemp"); return 1; }
	close(fd);
	snprintf(menu, sizeof menu, "%s.menu", note);

	unsetenv("SPLASH_DREW");
	drew_open(now);
	CHECK(!drew.file, "nobody asks for it: nothing is looked at");
	setenv("SPLASH_DREW", "", 1);
	drew_open(now);
	CHECK(!drew.file, "nor for an empty name, which a start with OpenGL has");

	setenv("SPLASH_DREW", note, 1);
	setenv("SPLASH_OUT_PAUSE", menu, 1);
	start();
	show(MINE, 600, 0.25);
	CHECK(!there(), "ten minutes of the loading screen: no note");
	show(0, 600, 0.25);
	CHECK(!there(), "nor of a panel with no picture");
	gone = true;
	show(THEIRS, 600, 0.25);
	gone = false;
	CHECK(!there(), "nor where the display does not answer");

	start();
	show(THEIRS, 20, 0.25);
	show(MINE, 300, 0.25);
	show(THEIRS, 38, 0.25);
	CHECK(!there(), "20 s and 38 s of another picture: none yet");
	show(THEIRS, 3, 0.25);
	CHECK(there() && !drew.file, "a minute in all: the note, and no more looks");

	start();
	fd = open(menu, O_WRONLY | O_CREAT, 0644);
	if (fd >= 0) close(fd);
	show(THEIRS, 600, 0.25);
	CHECK(!there(), "the in-game menu over the port for ten minutes does not count");
	unlink(menu);
	show(THEIRS, 61, 0.25);
	CHECK(there(), "and the port behind it does");

	start();
	show(THEIRS, 30, 1);
	now += 8 * 3600;
	show(THEIRS, 20, 1);
	CHECK(!there(), "a night asleep counts as a second");
	show(THEIRS, 11, 1);
	CHECK(there(), "and the looks go on after it");
	CHECK(given == 0, "each answer of the display is given back");

	unlink(note);
	if (fails) { printf("check-drew: %d failure(s)\n", fails); return 1; }
	printf("check-drew: ok\n");
	return 0;
}
