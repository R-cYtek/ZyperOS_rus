/* SPDX-License-Identifier: GPL-3.0-only */
/* Where the launcher puts the pill of a recording or a share
 * (src/recsign.c, src/corner.c), frame by frame, over a stand-in for the
 * layer beside the frame: left of the marks each frame has, to the edge with
 * the first that has none, in no frame anywhere else. */
/* Who watches is said here, not by the two senders' files */
#define SHARESIGN_TV_HERE screenshare_tv_here()
#include "../src/shareview_screen.h"
#include "../src/sharesign.h"
static int watch;
static int watching(bool *tv) { *tv = false; return watch; }
#define sharesign_look(s, now, tv) ((void)(s), (void)(now), watching(tv))

#include "../src/recsign.c"

#include "../src/app.h"
#include "../src/corner.h"
#include "../src/design.h"
#include "../src/recpill.h"
#include "../src/record.h"
#include "../src/theme.h"
#include "../src/topbar.h"

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int fails;
#define CK(c, ...) do { if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static struct { bool up; int x, y, w, h, puts; } panel;
static Uint32 clock_ms = 100000;
static int words_w = 330, sw;
static float scale;
int canvas_w, canvas_h = 768;

Uint32 plat_now_ms(void) { return clock_ms; }
SDL_Renderer *plat_renderer(void) { return NULL; }
bool plat_sign_room(int *w, float *s) { *w = sw; *s = scale; return true; }
bool plat_sign_show(const uint32_t *px, int w, int h, int x, int y, bool share)
{
	(void)share;
	panel.up = px != NULL;
	panel.x = x; panel.y = y; panel.w = w; panel.h = h;
	panel.puts++;
	return true;
}
bool plat_sign_shown(void) { return panel.up; }
const ds_theme *theme(void) { return &DS_THEME[DS_DARK]; }
static SDL_Surface *words(void) { return SDL_CreateRGBSurfaceWithFormat(0, words_w, 30, 32, SDL_PIXELFORMAT_ARGB8888); }
SDL_Surface *record_words(SDL_Renderer *r) { (void)r; return words(); }
SDL_Surface *record_words_half(SDL_Renderer *r) { (void)r; return words(); }
SDL_Surface *record_words_hidden(SDL_Renderer *r) { (void)r; return words(); }
bool sysrec_fewer(const sysrec *r, long ms) { (void)r; (void)ms; return false; }
void sysrec_watch(void) { }
void sysrec_look(sysrec *r) { (void)r; }

static sysrec rec = { .state = SYSREC_ON };

/* A pass of a screen's loop: the buttons, then its frame, then the present.
 * `left` 0 for a frame with nothing at the top right, -1 for one drawn over
 * the last */
static void pass(int left)
{
	recsign_tick(&rec);
	if (left > 0) corner_taken(left);
	else if (left < 0) corner_kept();
	corner_frame_end();
	recsign_frame();
	clock_ms += 16;
}

static int end(void) { return (int)lroundf((float)(panel.x + panel.w) / scale); }
static bool near(int a, int b) { return abs(a - b) <= 1; }

static void go(const char *what)
{
	const int edge = canvas_w;
	int puts, x, y;

	/* Its words are over */
	clock_ms += 60000;
	rec.ms += 60000;
	pass(700);
	CK(panel.up && panel.x + panel.w == sw && panel.y == 0, "%s, %g: outside the corner", what, scale);
	/* Adding top bar marks must not push the sign away from the corner. */
	for (int left = 660; left >= 620; left -= 40) {
		pass(left);
		CK(near(end(), edge) && panel.y == 0, "%s, %g: moved for a new mark", what, scale);
	}
	for (int i = 0; i < 5; i++) pass(-1);
	CK(near(end(), edge), "%s, %g: over the previous picture", what, scale);
	/* The screensaver, a video, Album with its bars hidden */
	pass(0);
	CK(near(end(), edge), "%s, %g: no bar: %d, not at the edge, %d", what, scale, end(), edge);
	pass(-1);
	CK(near(end(), edge), "%s, %g: over a frame with none: %d", what, scale, end());
	/* A paused game's MENU, and back */
	pass(640);
	CK(near(end(), edge), "%s, %g: MENU over a game: %d", what, scale, end());
	pass(0);
	CK(near(end(), edge), "%s, %g: and out of it: %d", what, scale, end());
	/* A running game, by Diatom or portkeys: the same place */
	recpill_place(scale, panel.w, sw, 0, false, &x, &y);
	CK(abs(x - panel.x) <= 1 && abs(y - panel.y) <= 1, "%s, %g: in a game it is at %d,%d, on a screen with no bar at %d,%d",
	   what, scale, x, y, panel.x, panel.y);
	/* Nothing changes: nothing is put up again (a recording's dot blinks) */
	pass(640);
	puts = panel.puts;
	for (int i = 0; watch && i < 20; i++) pass(640);
	CK(panel.puts == puts, "%s, %g: put up again with nothing changed", what, scale);
}

int main(void)
{
	static const struct { int cw, sw; float s; } P[] = { { 1024, 640, 0.625f }, { 1024, 1024, 1 }, { 1056, 720, 720 / 1056.0f } };

	for (size_t i = 0; i < sizeof P / sizeof *P; i++) {
		bool moved = false;
		int was;

		canvas_w = P[i].cw;
		sw = P[i].sw;
		scale = P[i].s;
		/* Its words: whole on the screen, and with no room left of many
		 * marks they are over them for as long as they are said */
		watch = 0;
		rec = (sysrec){ .state = SYSREC_NONE };
		pass(420);
		rec = (sysrec){ .state = SYSREC_ON };
		pass(420);
		pass(420);
		CK(panel.x >= (int)(DS_TOPBAR_IN * scale) - 1, "the words begin at %d, %g", panel.x, scale);
		CK(end() > 420, "the words had room, so this row shows nothing, %g", scale);
		was = panel.w;
		for (int k = 0; k < 400; k++) {
			pass(420);
			CK(panel.x >= (int)(DS_TOPBAR_IN * scale) - 1 && panel.w <= was && panel.x + panel.w == sw && panel.y == 0, "as they close it goes to %d from %d, %g", end(), was, scale);
			moved |= panel.w < was;
			was = panel.w;
		}
		CK(moved && near(end(), canvas_w), "the words closed: it ends at %d, %g", was, scale);
		go("recorded");
		rec = (sysrec){ .state = SYSREC_NONE };
		watch = 2;
		go("shared");
		watch = 0;
		pass(640);
		CK(!panel.up, "nobody watches: it is still up, %g", scale);
	}
	if (fails) printf("recsign: %d FAILED\n", fails);
	else printf("recsign: ok\n");
	return fails != 0;
}
