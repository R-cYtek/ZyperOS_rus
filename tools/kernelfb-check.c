/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-kernelfb, the launcher's part: what src/device/pixel2.c leaves in
 * the kernel's own frame buffer (src/kernelfb.h), which the panel shows from
 * the moment the last program closes the display. Its functions are cut out
 * of the file as they are (mk/checks/check-kernelfb.mk) and run on SDL's
 * software renderer, with files in the place of /dev/fb0 and of its folder in
 * sysfs. */
#include <SDL.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define KERNELFB_DIR "build-native/kernelfb"
#define KERNELFB_DEV KERNELFB_DIR "/fb0"
#define KERNELFB_SYS KERNELFB_DIR "/sys"
#include "kernelfb.h"

static int fails;
#define CHECK(cond, ...) do { \
	bool ok_ = (cond); \
	printf("%s", ok_ ? "  ok   " : "  FAIL "); printf(__VA_ARGS__); printf("\n"); \
	if (!ok_) fails++; \
} while (0)

#define W 48
#define H 64
#define PAGES 2
#define BACK KERNELFB_DIR "/back.raw"
#define HOME 0x00336699u          /* the first home's color in the frame buffer */

/* What is around the cut code */
typedef struct { SDL_Texture *tex; SDL_Rect src, dst; SDL_Color bg; } plat_under;
static struct { bool on; SDL_Texture *tex; SDL_Rect src, dst; SDL_Color bg; } under;
static SDL_Renderer *ren, *soft_ren;
static SDL_Texture  *screen_tex;
static struct { uint32_t pitch, w, h; uint64_t size; } pic_buf;
static int           panel_w = W, panel_h = H;
static SDL_Rect      pic = { 0, 0, W, H };
static pthread_t     video_thread;
static bool          video_thread_known, video_shown, display_lost, g_port_menu, lit = true, ours = true;
static Uint32        display_lost_at;
#define HELD_FRAME_MS 16
#define PLAT_TARGET_FORMAT SDL_PIXELFORMAT_ARGB8888
static uint32_t at_show;               /* the frame buffer as the first frame goes up */
static uint32_t fb_px(int i);
static void wdog_feed(void) { }
static void plat_grab_frame(SDL_Renderer *r, const plat_under *u) { (void)r; (void)u; }
static void plat_overlay_present(SDL_Renderer *r) { (void)r; }
static void pic_whole(void) { }
static void soft_present(void) { }
static void soft_let_go(void) { }
static void soft_forget(void) { }
static void start_early_mark(const char *name) { (void)name; }
static void signal_splash(int sig) { (void)sig; }
static void heldframe_send(SDL_Renderer *r) { (void)r; }
static bool take_back(unsigned ms, int *err) { (void)ms; (void)err; return true; }
static bool take_from_splash(void) { return ours; }
static bool light_on(void) { return lit; }
static void draw_picture(const SDL_Rect *d, bool fx) { (void)fx; SDL_RenderCopy(ren, screen_tex, NULL, d); }
static void show_screen(void) { at_show = fb_px(0); }

#include "cut.inc"

static void say(const char *name, const char *v)
{
	FILE *f = fopen(name, "w");

	if (!f || fputs(v, f) < 0 || fclose(f)) { perror(name); exit(1); }
}

/* The frame buffer with the home on every page, and its folder in sysfs */
static void fb_make(const char *size, const char *bits, const char *stride, const char *pan)
{
	FILE *f = fopen(KERNELFB_DEV, "wb");
	uint32_t c = HOME;

	mkdir(KERNELFB_SYS, 0755);
	if (!f) { perror(KERNELFB_DEV); exit(1); }
	for (int i = 0; i < W * H * PAGES; i++) fwrite(&c, 4, 1, f);
	fclose(f);
	say(KERNELFB_SYS "/virtual_size", size);
	say(KERNELFB_SYS "/bits_per_pixel", bits);
	say(KERNELFB_SYS "/stride", stride);
	say(KERNELFB_SYS "/pan", pan);
	unlink(BACK);
}
static void fb_usual(void) { fb_make("48,128\n", "32\n", "192\n", "0,0\n"); }

static uint32_t px_of(const char *path, int i)
{
	FILE *f = fopen(path, "rb");
	uint32_t c = 0xdeadbeef;

	if (f) { fseek(f, i * 4L, SEEK_SET); if (fread(&c, 4, 1, f) != 1) c = 0xdeadbeef; fclose(f); }
	return c & 0xffffff;
}
static uint32_t fb_px(int i) { return px_of(KERNELFB_DEV, i); }
static bool all(uint32_t c, int from, int to)
{
	for (int i = from; i < to; i++) if (fb_px(i) != c) return false;
	return true;
}

/* A frame: red, its first pixel green, so its rows and its way up are seen */
static void draw(void)
{
	SDL_SetRenderTarget(ren, screen_tex);
	SDL_SetRenderDrawColor(ren, 255, 0, 0, 255);
	SDL_RenderClear(ren);
	SDL_SetRenderDrawColor(ren, 0, 255, 0, 255);
	SDL_RenderDrawPoint(ren, 0, 0);
}
static bool frame_there(void) { return fb_px(0) == 0x00ff00 && all(0xff0000, 1, W * H); }

int main(void)
{
	SDL_Window *win;

	printf("check-kernelfb, the launcher's part:\n");
	if (SDL_Init(SDL_INIT_VIDEO) || !(win = SDL_CreateWindow("fb", 0, 0, W, H, SDL_WINDOW_HIDDEN)) ||
	    !(ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE | SDL_RENDERER_TARGETTEXTURE)) ||
	    !(screen_tex = SDL_CreateTexture(ren, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET, W, H))) {
		printf("  FAIL SDL: %s\n", SDL_GetError());
		return 1;
	}

	fb_usual(); draw(); leave_last_frame();
	CHECK(all(HOME, 0, W * H), "ended before its first frame: the home stays, nothing was shown over it");
	draw(); plat_present();
	CHECK(at_show == HOME, "the first home is there until the launcher's own first frame is up");
	CHECK(all(0, 0, W * H * PAGES), "and once it is up, black: no gap shows that home again");
	draw(); leave_last_frame();
	CHECK(frame_there(), "as the launcher ends, its last frame, pixel for pixel");
	draw(); plat_present();
	CHECK(frame_there(), "a frame after the first writes nothing there");

	fb_usual(); video_shown = false; ours = false; draw(); plat_present();
	CHECK(all(HOME, 0, W * H), "a first frame that did not get the display leaves the home on the panel");
	ours = true;
	fb_usual(); video_shown = false; g_port_menu = true; draw(); plat_present(); leave_last_frame();
	CHECK(all(HOME, 0, W * H), "the in-game menu over a port writes nothing, first frame or end");
	g_port_menu = false; lit = false; leave_last_frame();
	CHECK(all(HOME, 0, W * H), "nor does a launcher that ends with the light off");
	lit = true;
	/* A TV's first frame over a panel's home: another size, black all the same */
	video_shown = false; panel_w = 192; panel_h = 108; draw(); plat_present();
	CHECK(all(0, 0, W * H * PAGES), "with the picture on a TV of another size, the panel's home goes too");
	panel_w = W; panel_h = H;

	fb_usual(); draw();
	CHECK(plat_save_back(BACK) && px_of(BACK, 0) == 0x00ff00 && px_of(BACK, W * H - 1) == 0xff0000 &&
	      px_of(BACK, W * H) == (0xdeadbeef & 0xffffff) && all(HOME, 0, W * H),
	      "the shelf for launch.sh: one page of the panel's rows, nothing shown and nothing written");
	{
		static const struct { const char *size, *bits, *stride, *pan, *what; } ODD[] = {
			{ "64,128\n", "32\n", "256\n", "0,0\n", "another width" },
			{ "48,32\n", "32\n", "192\n", "0,0\n", "too few rows" },
			{ "48,128\n", "16\n", "96\n", "0,0\n", "16 bits a pixel" },
			{ "48,128\n", "32\n", "256\n", "0,0\n", "longer rows" },
			{ "48,128\n", "32\n", "192\n", "0,64\n", "its second page on the panel" },
		};

		for (size_t i = 0; i < sizeof ODD / sizeof *ODD; i++) {
			fb_make(ODD[i].size, ODD[i].bits, ODD[i].stride, ODD[i].pan);
			draw(); leave_last_frame();
			CHECK(!plat_save_back(BACK) && access(BACK, F_OK) != 0 && all(HOME, 0, W * H),
			      "a frame buffer with %s: no picture for it, and none for launch.sh", ODD[i].what);
		}
	}
	unlink(KERNELFB_DEV);
	draw(); leave_last_frame();
	CHECK(!kernelfb_black() && access(KERNELFB_DEV, F_OK) != 0, "with no /dev/fb0, none is made");
	SDL_Quit();
	return fails ? 1 : 0;
}
