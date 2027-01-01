/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-shotvideo: a screenshot over MP4's video (MENU+L1, and any
 * frame read back through plat_grab_next) has the video in it, as the panel
 * shows it.
 *
 * MP4's player draws its picture UNDER the screen (plat_video_under). On the
 * GKD Pixel 2 and the R36S (src/device/pixel2.c), and on the Smart Pro's
 * panel of another size (src/device/brick.c, its scaled canvas), the frame
 * is drawn in a texture cleared to nothing, and the picture goes under that
 * texture on the panel alone, at present. A shot read from the texture
 * alone had a hole where the video is: 1.1.1-rc.11 saved MP4's player blank.
 *
 * The device files do not build on a Mac whole (the Pixel 2's is Linux's
 * DRM and evdev), so their present code is cut out of them as it is (the
 * make rule: from plat_video_under's state to the end of plat_present, and
 * the Smart Pro's from its shader's state to the end of its
 * plat_video_under), with the shared grab cut out of src/platform.c, and
 * built here on SDL's software renderer, with stand-ins for what is around
 * them: the splash, the watchdog, the bar over the frame, the screens'
 * shader. One build for each file (SV_PIXEL2, SV_RG35XXSP, SV_BRICK), given the ids of
 * the handhelds in config/handhelds whose platform layer runs that file's
 * present code (the make rule works them out from ZYDEV_BACKEND): each one
 * needs a case of its own here (its canvas and its panel), or it fails.
 *
 * Each frame is MP4's: the picture under it, then over it an opaque band
 * (the controls), a white square at half alpha (a soft edge, which the
 * frame holds premultiplied) and nothing elsewhere. The shot must be the
 * frame's size, opaque, and show the picture where nothing covers it (its
 * own part of the texture, not the rows under it), the band, the square
 * blended over the picture as the panel blends it, and the ground around.
 * The frame before it, with no shot asked, makes no texture and reads
 * nothing back in its present.
 *
 * And the same frame kept as a texture (plat_keep_next), for what is drawn
 * over it: noise at every alpha, with the video under it and without, kept
 * and read back in one present, is the same in both in every pixel; kept
 * alone it is one texture and no read. Where it has no texture to copy (the
 * Brick's own panel), or no texture can be made, the frame is read back in
 * that same present. `--gles`: that part alone, on SDL's OpenGL ES 2 renderer
 * (Linux: SDL_VIDEODRIVER=offscreen).
 *
 *   SDL_VIDEODRIVER=dummy build-native/shotvideo/pixel2-check
 *   SDL_VIDEODRIVER=dummy build-native/shotvideo/rg35xxsp-check
 *   SDL_VIDEODRIVER=dummy build-native/shotvideo/brick-check
 */
#include "canvasfit.h"
#include "device.h"
#include "platform.h"
#include "screenfx_draw.h"
#include "wdog.h"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fails;

#define CHECK(cond, what) do { \
	if (cond) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); fails++; } \
} while (0)

/* ---- what is around the cut code ------------------------------------------- */

int canvas_w = 1024, canvas_h = 768;

static SDL_Window   *win;
static SDL_Renderer *ren;

/* The screens' shader: Off, or CRT Curved, whose bend is a plain copy here
 * (src/screenfx_draw.c's own pass is not what is checked) */
static bool fx_on, fx_curved;

bool sfx_on(void) { return fx_on; }
bool sfx_curved(void) { return fx_on && fx_curved; }
void sfx_draw_mask(SDL_Renderer *r, int w, int h, const SDL_Rect *dst, double angle)
{
	(void)r; (void)w; (void)h; (void)dst; (void)angle;
}
void sfx_draw_curved(SDL_Renderer *r, SDL_Texture *src, const SDL_Rect *dst, double angle)
{
	SDL_RenderCopyEx(r, src, NULL, dst, angle, NULL, SDL_FLIP_NONE);
}
bool sfx_bend_target(SDL_Renderer *r, int w, int h) { (void)r; (void)w; (void)h; return false; }

void wdog_feed(void) { }
/* The volume bar over the frame: none up */
void plat_overlay_present(SDL_Renderer *r) { (void)r; }
/* No capture of the system to tell (src/private.h) */
void plat_frame_shown(void) { }

static void signal_splash(int sig) { (void)sig; }

/* What the present makes and reads back, counted: with no shot asked, a
 * frame over a video is to cost nothing more */
static int g_made, g_reads;
static bool g_full;              /* no texture can be made */
static bool g_gles;

static SDL_Texture *made(SDL_Renderer *r, Uint32 format, int access, int w, int h)
{
	if (g_full) { SDL_SetError("no memory, as the check has it"); return NULL; }
	g_made++;
	return SDL_CreateTexture(r, format, access, w, h);
}

static int read_back(SDL_Renderer *r, const SDL_Rect *q, Uint32 format, void *pixels, int pitch)
{
	g_reads++;
	return SDL_RenderReadPixels(r, q, format, pixels, pitch);
}

#define SDL_CreateTexture made
#define SDL_RenderReadPixels read_back

/* The shared grab, as src/platform.c has it */
#include "platform_grab.c"

#if defined SV_PIXEL2 || defined SV_RG35XXSP
/* src/device/pixel2.c's screen, past its first frame, the display its own
 * (and src/device/rg35xxsp.c's, which keeps the same state) */
static SDL_Texture *screen_tex;
static int          panel_w, panel_h;
static SDL_Rect     pic;          /* the canvas on the panel (src/canvasfit.h) */
static double       panel_turn;
static bool         display_lost;
static Uint32       display_lost_at;
#define HELD_FRAME_MS 16
#include "heldframe.h"
static bool         video_shown = true;
bool                g_port_menu;
static bool take_from_splash(void) { return true; }
/* The kernel's frame buffer, written once the first frame is up (kernelfb.h) */
static bool kernelfb_black(void) { return true; }
/* The first picture's own way to the screen, before the display is taken
 * (plat_soft_begin): never on here, soft_ren stays NULL */
static SDL_Renderer *soft_ren __attribute__((unused));
static struct { uint32_t pitch, w, h; uint64_t size; } pic_buf __attribute__((unused));
static pthread_t     video_thread __attribute__((unused));
static bool          video_thread_known __attribute__((unused));
static void pic_whole(void) { }
static void soft_present(void) { }
static void soft_let_go(void) { }
static void soft_forget(void) { }
static void start_early_mark(const char *name) { (void)name; }
static bool take_back(unsigned max_ms, int *err) { (void)max_ms; (void)err; return true; }

#if defined SV_PIXEL2
#include "pixel2_part.c"
#define SV_FILE "src/device/pixel2.c"
#else
#include "rg35xxsp_part.c"
#define SV_FILE "src/device/rg35xxsp.c"
#endif

void plat_draw_to_screen(void) { SDL_SetRenderTarget(ren, screen_tex); }
#elif defined SV_BRICK
#include "brick_state.c"
#include "brick_part.c"
#define SV_FILE "src/device/brick.c"
#else
#error "SV_PIXEL2, SV_RG35XXSP or SV_BRICK"
#endif

#undef SDL_CreateTexture
#undef SDL_RenderReadPixels

/* ---- the case ---------------------------------------------------------------- */

typedef struct {
	const char *ids;             /* the handhelds it stands for (config/handhelds' ids, a space between):
	                              * the same canvas on the same panel */
	const char *name;
	int         canvas, tall;    /* canvas_w, canvas_h */
	int         win_w, win_h;    /* the window: the panel as SDL has it */
	bool        screen;          /* a screen texture of the canvas's size */
	bool        curve;           /* CRT Curved on */
} sv_case;

/* The video: 64 x 40, as a decoder's texture is a little taller than its
 * picture; the picture is its top 36 rows, the rest another color, which a
 * shot that ignored the picture's part would show at its foot */
#define VID_W 64
#define VID_H 40
#define PIC_H 36

static SDL_Texture *video_make(void)
{
	static Uint8 y[VID_W * VID_H], u[VID_W / 2 * VID_H / 2], v[VID_W / 2 * VID_H / 2];
	SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, VID_W, VID_H);
	int i;

	if (!t) return NULL;
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
	/* A dark orange picture over a light blue foot */
	for (i = 0; i < VID_W * VID_H; i++) y[i] = i / VID_W < PIC_H ? 110 : 180;
	for (i = 0; i < VID_W / 2 * VID_H / 2; i++) {
		bool pic = i / (VID_W / 2) < PIC_H / 2;

		u[i] = pic ? 90 : 170;
		v[i] = pic ? 190 : 80;
	}
	SDL_UpdateYUVTexture(t, NULL, y, VID_W, u, VID_W / 2, v, VID_W / 2);
	return t;
}

/* A pixel of the surface, as ARGB */
static Uint32 px(const SDL_Surface *s, int x, int y)
{
	return ((const Uint32 *)((const Uint8 *)s->pixels + y * s->pitch))[x];
}

/* The video's color as SDL draws it, the picture's and the foot's, read
 * from a target of the screen's format */
static void video_colors(SDL_Texture *vid, Uint32 *pic, Uint32 *foot)
{
	SDL_Texture *was = SDL_GetRenderTarget(ren);
	SDL_Texture *t = SDL_CreateTexture(ren, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET, VID_W, VID_H);
	SDL_Rect a = { VID_W / 2, 4, 1, 1 }, b = { VID_W / 2, VID_H - 2, 1, 1 };

	*pic = *foot = 0;
	SDL_SetRenderTarget(ren, t);
	SDL_RenderCopy(ren, vid, NULL, NULL);
	SDL_RenderReadPixels(ren, &a, SDL_PIXELFORMAT_ARGB8888, pic, 4);
	SDL_RenderReadPixels(ren, &b, SDL_PIXELFORMAT_ARGB8888, foot, 4);
	SDL_SetRenderTarget(ren, was);
	SDL_DestroyTexture(t);
}

/* Each channel within `tol` */
static bool near(Uint32 a, Uint32 b, int tol)
{
	int k;

	for (k = 0; k < 32; k += 8) {
		int d = (int)(a >> k & 255) - (int)(b >> k & 255);

		if (d < -tol || d > tol) return false;
	}
	return true;
}

/* `top` premultiplied, at alpha `a`, over the opaque `under` */
static Uint32 over(Uint32 top, int a, Uint32 under)
{
	Uint32 o = 0xff000000u;
	int k;

	for (k = 0; k < 24; k += 8)
		o |= (Uint32)(((int)(top >> k & 255) + ((int)(under >> k & 255) * (255 - a) + 127) / 255)) << k;
	return o;
}

static SDL_Surface *g_shot;
static int g_shots;

static void got(SDL_Surface *s)
{
	g_shot = s;
	g_shots++;
}

static bool case_open(const sv_case *c)
{
	canvas_w = c->canvas;
	canvas_h = c->tall;
	fx_on = fx_curved = c->curve;
	win = SDL_CreateWindow("shotvideo", 0, 0, c->win_w, c->win_h, SDL_WINDOW_HIDDEN);
	ren = win ? SDL_CreateRenderer(win, -1, g_gles ? SDL_RENDERER_ACCELERATED : SDL_RENDERER_SOFTWARE) : NULL;
	if (!ren) {
		printf("  FAIL %s: no window (%s)\n", c->name, SDL_GetError());
		fails++;
		return false;
	}
	SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
#if defined SV_PIXEL2 || defined SV_RG35XXSP
	/* As plat_video_init makes it */
	panel_w = c->win_w;
	panel_h = c->win_h;
	panel_turn = panel_h > panel_w ? -90 : 0;
	{
		const int sw = panel_turn ? panel_h : panel_w, sh = panel_turn ? panel_w : panel_h;
		const canvasfit_box f = canvasfit_place((canvasfit_size){ ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H }, sw, sh);

		pic = (SDL_Rect){ (panel_w - f.w) / 2, (panel_h - f.h) / 2, f.w, f.h };
	}
	screen_tex = SDL_CreateTexture(ren, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET,
	                               ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	SDL_SetTextureBlendMode(screen_tex, SDL_BLENDMODE_NONE);
	SDL_SetRenderTarget(ren, screen_tex);
#else
	/* As plat_video_init makes it on a panel of another size */
	if (c->screen) {
		screen_tex = SDL_CreateTexture(ren, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET,
		                               ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
		screen_dst = (SDL_Rect){ 0, 0, c->win_w, c->win_h };
		SDL_SetRenderTarget(ren, screen_tex);
	}
#endif
	return true;
}

static void case_close(void)
{
#if defined SV_PIXEL2 || defined SV_RG35XXSP
	SDL_DestroyTexture(screen_tex);
	screen_tex = NULL;
#else
	if (bend_tex) SDL_DestroyTexture(bend_tex);
	if (screen_tex) SDL_DestroyTexture(screen_tex);
	bend_tex = screen_tex = NULL;
	under.on = false;
#endif
	SDL_DestroyRenderer(ren);
	SDL_DestroyWindow(win);
	ren = NULL;
	win = NULL;
}

static void case_run(const sv_case *c)
{
	const SDL_Color bg = { 24, 40, 56, 255 };
	const Uint32 bgc = 0xff000000u | 24u << 16 | 40u << 8 | 56u;
	const Uint32 band = 0xff00c800u;   /* (0, 200, 0) */
	SDL_Rect src = { 0, 0, VID_W, PIC_H };
	/* The picture 16:9 in the middle; the band across it, clear of its foot */
	SDL_Rect pic = { (canvas_w - 896) / 2, 96, 896, 504 };
	SDL_Rect bar = { 0, pic.y + 300, canvas_w, 64 };
	SDL_Rect soft = { pic.x + 40, pic.y + 40, 48, 48 };
	SDL_Texture *vid;
	Uint32 vc, foot;
	char what[256];
	int i;

	printf("%s, %s:\n", SV_FILE, c->name);
	if (!case_open(c)) return;
	vid = video_make();
	video_colors(vid, &vc, &foot);
	if (!vid || near(vc, foot, 24)) {
		printf("  FAIL no video texture to draw (%s)\n", SDL_GetError());
		fails++;
		case_close();
		return;
	}

	/* Two frames: one with no shot asked, then the shot's */
	for (i = 0; i < 2; i++) {
		if (i == 1) plat_grab_next(got);
		plat_draw_to_screen();
		plat_video_under(vid, &src, &pic, bg);
		SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(ren, 0, 200, 0, 255);
		SDL_RenderFillRect(ren, &bar);
		SDL_SetRenderDrawColor(ren, 255, 255, 255, 128);
		SDL_RenderFillRect(ren, &soft);
		/* A draw color the frame left, which the present gives back */
		SDL_SetRenderDrawColor(ren, 1, 2, 3, 4);
		g_made = g_reads = 0;
		plat_present();
		if (i == 0) {
			snprintf(what, sizeof what, "a frame with no shot asked: nothing more made or read back "
			         "(%d textures, %d reads)", g_made, g_reads);
			CHECK(g_made == 0 && g_reads == 0, what);
		}
	}

	CHECK(g_shots == 1 && g_shot, "the shot is taken, once, on the frame it was asked for");
	if (g_shot) {
		const SDL_Surface *s = g_shot;
		const int cx = pic.x + pic.w / 2, cy = pic.y + pic.h / 2;
		Uint8 r, g, b, a;

		snprintf(what, sizeof what, "  ...the frame's size, %d x %d (%d x %d)", ZYPEROS_SCREEN_W,
		         ZYPEROS_SCREEN_H, s->w, s->h);
		CHECK(s->w == ZYPEROS_SCREEN_W && s->h == ZYPEROS_SCREEN_H, what);
		if (s->w == ZYPEROS_SCREEN_W && s->h == ZYPEROS_SCREEN_H) {
			snprintf(what, sizeof what, "  ...the video picture where nothing covers it (%08x, the video %08x)",
			         px(s, cx, cy), vc);
			CHECK(near(px(s, cx, cy), vc, 4), what);
			snprintf(what, sizeof what, "  ...its own part of the texture at its foot (%08x), not the rows under it",
			         px(s, cx, pic.y + pic.h - 3));
			CHECK(near(px(s, cx, pic.y + pic.h - 3), vc, 4), what);
			snprintf(what, sizeof what, "  ...the controls' band over it (%08x)", px(s, cx, bar.y + bar.h / 2));
			CHECK(near(px(s, cx, bar.y + bar.h / 2), band, 2), what);
			snprintf(what, sizeof what,
			         "  ...a soft edge blended over the picture as the panel blends it (%08x, %08x wanted)",
			         px(s, soft.x + soft.w / 2, soft.y + soft.h / 2), over(0x80808080u, 128, vc));
			CHECK(near(px(s, soft.x + soft.w / 2, soft.y + soft.h / 2), over(0x80808080u, 128, vc), 4), what);
			snprintf(what, sizeof what, "  ...the ground around the picture (%08x)", px(s, 8, 8));
			CHECK(near(px(s, 8, 8), bgc, 2), what);
			snprintf(what, sizeof what, "  ...opaque: no hole where the video is");
			CHECK(px(s, cx, cy) >> 24 == 255 && px(s, 8, 8) >> 24 == 255 &&
			      px(s, soft.x + soft.w / 2, soft.y + soft.h / 2) >> 24 == 255, what);
		}
		SDL_GetRenderDrawColor(ren, &r, &g, &b, &a);
		CHECK(r == 1 && g == 2 && b == 3 && a == 4, "  ...and the frame's draw color given back");
		SDL_FreeSurface(g_shot);
		g_shot = NULL;
	}
	g_shots = 0;
	SDL_DestroyTexture(vid);
	case_close();
}

/* ---- the frame kept as a texture ---- */

static SDL_Texture *g_kept;
static int g_keeps;
static bool g_reads_on;
static SDL_Texture *g_drawn;     /* what the frame was drawn into */
static bool g_back;              /* it is the target again */

static void kept(SDL_Texture *t)
{
	g_kept = t;
	g_keeps++;
	g_back = SDL_GetRenderTarget(ren) == g_drawn;
	/* As the launcher does (src/menukeys_screen.c) */
	if (!t && g_reads_on) plat_grab_next(got);
}

/* A frame that a copy which blends, or reads between two pixels, gets wrong */
static void noise_frame(SDL_Texture *noise, SDL_Texture *vid)
{
	const SDL_Rect src = { 0, 0, VID_W, PIC_H }, dst = { 64, 96, 640, 360 };

	plat_draw_to_screen();
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
	SDL_RenderClear(ren);
	if (vid) plat_video_under(vid, &src, &dst, (SDL_Color){ 24, 40, 56, 255 });
	SDL_SetTextureBlendMode(noise, vid ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
	SDL_RenderCopy(ren, noise, NULL, NULL);
	SDL_SetRenderDrawColor(ren, 1, 2, 3, 4);
	g_drawn = SDL_GetRenderTarget(ren);
	g_made = g_reads = g_keeps = g_shots = 0;
	g_kept = NULL;
	g_shot = NULL;
}

/* How many pixels of the kept texture are not the read frame's */
static int differ(void)
{
	SDL_Texture *was = SDL_GetRenderTarget(ren);
	SDL_Surface *k = SDL_CreateRGBSurfaceWithFormat(0, g_shot->w, g_shot->h, 32, SDL_PIXELFORMAT_ARGB8888);
	int n = 0, w = 0, h = 0;

	SDL_QueryTexture(g_kept, NULL, NULL, &w, &h);
	if (w != g_shot->w || h != g_shot->h) n = w * h;
	SDL_SetRenderTarget(ren, g_kept);
	SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, k->pixels, k->pitch);
	SDL_SetRenderTarget(ren, was);
	for (int y = 0; !n && y < k->h; y++)
		for (int x = 0; x < k->w; x++) n += px(k, x, y) != px(g_shot, x, y);
	SDL_FreeSurface(k);
	return n;
}

static void keep_run(const sv_case *c)
{
	const bool texture = c->screen || c->curve;
	SDL_Texture *vid, *noise;
	Uint32 *n, seed = 1;
	char what[256];

	printf("%s, %s, kept:\n", SV_FILE, c->name);
	if (!case_open(c)) return;
	vid = video_make();
	noise = SDL_CreateTexture(ren, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_STATIC, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	n = malloc((size_t)ZYPEROS_SCREEN_W * ZYPEROS_SCREEN_H * 4);
	for (int i = 0; i < ZYPEROS_SCREEN_W * ZYPEROS_SCREEN_H; i++) n[i] = seed = seed * 1664525u + 1013904223u;
	SDL_UpdateTexture(noise, NULL, n, ZYPEROS_SCREEN_W * 4);
	free(n);
	for (int v = 0; v < 2; v++) {
		Uint8 r, g, b, a;

		noise_frame(noise, v ? vid : NULL);
		g_reads_on = false;
		plat_keep_next(kept);
		plat_grab_next(got);
		plat_present();
		SDL_GetRenderDrawColor(ren, &r, &g, &b, &a);
		if (texture) {
			const int d = g_kept && g_shot ? differ() : -1;

			snprintf(what, sizeof what, "%s: the texture is the frame read back, in every pixel (%d differ)",
			         v ? "over a video" : "a frame", d);
			CHECK(d == 0 && g_keeps == 1 && g_shots == 1, what);
		} else {
			CHECK(!g_kept && g_keeps == 1 && g_shots == 1, "no texture is made of a frame drawn into the window");
		}
		CHECK(g_back && r == 1 && g == 2 && b == 3 && a == 4, "  ...and the frame's target and draw color given back");
		if (g_kept) SDL_DestroyTexture(g_kept);
		if (g_shot) SDL_FreeSurface(g_shot);

		noise_frame(noise, v ? vid : NULL);
		g_reads_on = true;
		plat_keep_next(kept);
		plat_present();
		if (texture) CHECK(g_kept && g_made == 1 && !g_reads && !g_shots, "  ...kept alone: one texture, and no read");
		else CHECK(!g_kept && g_reads == 1 && g_shots == 1 && g_shot, "  ...so it is read back, in the same present");
		if (g_kept) SDL_DestroyTexture(g_kept);
		if (g_shot) SDL_FreeSurface(g_shot);

		noise_frame(noise, v ? vid : NULL);
		plat_keep_next(kept);
		g_full = true;
		plat_present();
		g_full = false;
		CHECK(!g_kept && g_keeps == 1 && g_shots == 1 && g_shot, "  ...and with no texture to be had: read back, in the same present");
		if (g_shot) SDL_FreeSurface(g_shot);

		noise_frame(noise, v ? vid : NULL);
		plat_keep_next(kept);
		plat_keep_next(NULL);
		plat_present();
		CHECK(!g_keeps && !g_made && !g_reads, "  ...and one asked for and let go of: nothing");
	}
	g_shot = NULL;
	g_shots = 0;
	SDL_DestroyTexture(noise);
	SDL_DestroyTexture(vid);
	case_close();
}

/* Whether ID is one of the words of IDS */
static bool sv_stands_for(const char *ids, const char *id)
{
	size_t n = strlen(id);
	const char *s;

	for (s = ids; (s = strstr(s, id)); s += n)
		if ((s == ids || s[-1] == ' ') && (s[n] == ' ' || !s[n])) return true;
	return false;
}

int main(int argc, char **argv)
{
#if defined SV_PIXEL2
	static const sv_case cases[] = {
		{ "pixel2", "the GKD Pixel 2 (its 480 x 640 panel, turned)", 1024, 768, 480, 640, true, false },
		{ "r36s r36h rgb20s g350 k36 r36pro r36xx rx6h",
		  "the R36S, R36H, Powkiddy RGB20S, BatleXP G350, K36, R36 Pro, R36XX, RX6H and QEMU "
		  "(a 640 x 480 panel, not turned)", 1024, 768, 640, 480, true, false },
		{ "r36splus r36ultra", "the R36S Plus and R36 Ultra (1056 x 1056 canvas on a 720 x 720 panel)",
		  1056, 1056, 720, 720, true, false },
		{ "r46h", "the R46H (its 1192 x 896 canvas on board V20's 1024 x 768 panel, not turned)", 1192, 896,
		  1024, 768, true, false },
		{ "r36hpromax", "the R36H Pro Max (its 1256 x 944 canvas on a 1024 x 768 panel, not turned)", 1256, 944,
		  1024, 768, true, false },
		{ "r36ultrax", "the R36 Ultra X (its 1344 x 1008 canvas on a 1024 x 768 panel, not turned)", 1344, 1008,
		  1024, 768, true, false },
		{ "smartpros", "the Smart Pro S (its 1624 x 912 canvas on a 720 x 1280 panel, turned)", 1624, 912, 720,
		  1280, true, false },
	};
#elif defined SV_RG35XXSP
	static const sv_case cases[] = {
		{ "rg35xxsp", "the Anbernic RG35XX SP (its 1024 x 768 canvas on a 640 x 480 panel, not turned)", 1024,
		  768, 640, 480, true, false },
	};
#else
	static const sv_case cases[] = {
		{ "smartpro", "the Smart Pro (its 1624 x 912 canvas on a 1280 x 720 panel)", 1624, 912, 1280, 720, true,
		  false },
		{ "smartpro", "the Smart Pro under CRT Curved (the picture in the frame)", 1624, 912, 1280, 720, true,
		  true },
		{ "brick", "the TrimUI Brick (its 1024 x 768 panel is the canvas)", 1024, 768, 1024, 768, false, false },
		{ "brick", "the TrimUI Brick under CRT Curved", 1024, 768, 1024, 768, false, true },
		{ "brickpro", "the Brick Pro (its 1184 x 888 canvas on a 1024 x 768 panel)", 1184, 888, 1024, 768, true,
		  false },
		{ "brickpro", "the Brick Pro under CRT Curved", 1184, 888, 1024, 768, true, true },
	};
#endif
	SDL_Renderer *probe;
	SDL_Window *pw;
	SDL_Texture *pt;
	size_t i;
	int a;

	/* Every handheld that runs this file's present code has its case */
	for (a = 1; a < argc; a++) {
		bool found = false;

		if (!strcmp(argv[a], "--gles")) {
			SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
			SDL_SetHint(SDL_HINT_RENDER_BATCHING, "1");     /* as a handheld draws (src/device/pixel2.c) */
			g_gles = true;
			continue;
		}
		for (i = 0; i < sizeof cases / sizeof cases[0]; i++) found |= sv_stands_for(cases[i].ids, argv[a]);
		if (!found) {
			printf("  FAIL %s (config/handhelds) runs %s's present code and has no case in "
			       "tools/shotvideo-check.c: give it one, its canvas and its panel\n", argv[a], SV_FILE);
			fails++;
		}
	}

	if (SDL_Init(SDL_INIT_VIDEO) != 0) {
		printf("check-shotvideo: no SDL video (%s)\n", SDL_GetError());
		return 1;
	}
	/* The panel's blend for a video's frame, premultiplied: SDL's software
	 * renderer in SDL 2 itself has none (Ubuntu's 2.30); sdl2-compat's, on
	 * SDL 3, has (a Mac's Homebrew SDL2). Without it nothing here can
	 * compose a frame as the device's GPU does. */
	pw = SDL_CreateWindow("probe", 0, 0, 8, 8, SDL_WINDOW_HIDDEN);
	probe = pw ? SDL_CreateRenderer(pw, -1, g_gles ? SDL_RENDERER_ACCELERATED : SDL_RENDERER_SOFTWARE) : NULL;
	pt = probe ? SDL_CreateTexture(probe, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET, 8, 8) : NULL;
	if (!pt || SDL_SetTextureBlendMode(pt, SDL_ComposeCustomBlendMode(
	               SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
	               SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD)) != 0) {
		printf("skipped: this SDL's software renderer has no premultiplied blend (%s)\n", SV_FILE);
		SDL_Quit();
		return 0;
	}
	if (g_gles) {
		SDL_RendererInfo info;

		if (SDL_GetRendererInfo(probe, &info) || strcmp(info.name, "opengles2")) {
			printf("  FAIL --gles: the renderer is not OpenGL ES 2 (%s)\n", SDL_GetError());
			return 1;
		}
		printf("on %s\n", info.name);
	}
	SDL_DestroyRenderer(probe);
	SDL_DestroyWindow(pw);

	for (i = 0; !g_gles && i < sizeof cases / sizeof cases[0]; i++) case_run(&cases[i]);
	for (i = 0; i < sizeof cases / sizeof cases[0]; i++) keep_run(&cases[i]);
	SDL_Quit();
	if (fails) printf("check-shotvideo (%s): %d FAILED\n", SV_FILE, fails);
	else printf("check-shotvideo (%s): all passed\n", SV_FILE);
	return fails != 0;
}
