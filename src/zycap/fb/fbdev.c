/* SPDX-License-Identifier: GPL-3.0-only */
/* source.h's picture on a handheld whose panel is a framebuffer of its own,
 * not a DRM display: the TrimUI Brick, Brick Pro and Smart Pro (Allwinner's
 * disp2 on Linux 4.9). The sound is tap.c's, as on every handheld.
 *
 * Every program there flips by panning fb0, channel 1's layer 0, the one
 * layer every picture is on (src/sunxi_layer.h), so the page fb0's yoffset
 * names is what the panel shows. Read only: fb0 is opened to read, mapped to
 * read, and asked with the two GET ioctls alone. No register, layer, page or
 * panel setting is written, and the display engine is never told to write a
 * picture back. The overlay layer (portkeys' volume bar over a port) is not
 * in it.
 *
 * The rules zycap.c holds every source to (the Album's src/zycap/
 * handheld.c, cpuread.c):
 * - source_look gives a copy of its own, never the mapping: zycap.c hears
 *   the door after the look, then compares and copies, and a mapping could
 *   show a private screen by then;
 * - source_is reads no pixel: it is what runs while a private screen is up;
 * - even sizes, upright, the shape in 16.16, and nothing for a dark panel;
 * - a page that flipped while it was copied is copied once more, the new one:
 *   yoffset is asked again after the copy. Where that one flips too, the copy
 *   takes longer than the game's frame and each one after it would as well, so
 *   those are taken as they are, with a seam where the game drew on, and none
 *   is copied twice until one had no flip. NULL is a dark panel alone.
 *
 * The picture is NV12 (fbread.h's fbread_nv12, BT.601 limited, Share
 * Screen's to_i420 numbers), as the GPU gives a DRM panel's: a third of
 * XRGB's bytes in every copy after this one, and what x264 takes as it is.
 *
 * A share's sign (src/zycap/sign.h) is on the display engine's own layer over
 * fb0's, so it is in no picture read here. Its proof is what the engine itself
 * says of that layer (src/sunxi_layer.h, sunxi_sign_up): on, whole on the
 * panel, a share's, and its program still running. Asked before the pixels
 * are read and again after them, so a sign taken down in the middle leaves a
 * picture that is not signed, and zycap.c lets none of those out. Only GET
 * goes to the engine, and only while a share is asked for (source_sign). */
#include "../source.h"
#include "../spent.h"
#include "fbread.h"
#include "../../sunxi_layer.h"
#include "../../textadd.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define FB_PATH        "/dev/fb0"
#define BACKLIGHTS     "/sys/class/backlight"
#define DISP_PATH      "/dev/disp"
#define TRIALS         3                         /* by_two, in one recording or share */

static int            g_fd = -1;
static const uint8_t *g_map;
static size_t         g_len;
static uint32_t      *g_panel, *g_up;
static uint8_t       *g_nv12;
static size_t         g_n;
static uint32_t       g_a[FBREAD_SIDE], g_b[FBREAD_SIDE];
static bool           g_slow;                    /* a copy takes longer than the game's frame */
static spent          g_copy, g_yuv;             /* source_spent: fb0's copy, and NV12 made of it */
static spent          g_held, g_two;             /* a picture's waits for fb0's lock; the trials by two cores */
static int64_t        g_hold;                    /* this picture's */
static int64_t        g_first;                   /* the first picture was read, 0 for none yet */
static int            g_tried;
static const char    *g_version = ZYPEROS_VERSION;
static uint32_t       g_met;                     /* copies in which the page flipped */
static bool           g_ask, g_signed;           /* source_sign, source_signed */
static int            g_disp = -1, g_pw, g_ph;   /* the engine and its panel */

static int disp_io(int fd, unsigned long request, void *arg) { return ioctl(fd, request, arg); }

/* The engine says that a share's sign is on the panel now */
static bool sign_now(void)
{
	sunxi_layer_config2 c;

	if (!g_ask) return false;
	if (g_disp < 0) {
		unsigned long a[4] = { 0, 0, 0, 0 };

		if ((g_disp = open(DISP_PATH, O_RDONLY | O_CLOEXEC)) < 0) return false;
		g_pw = ioctl(g_disp, SUNXI_DISP_GET_SCN_WIDTH, a);
		g_ph = ioctl(g_disp, SUNXI_DISP_GET_SCN_HEIGHT, a);
	}
	return sunxi_layer_get(g_disp, disp_io, &c) && sunxi_sign_up(&c, g_pw, g_ph);
}

void source_sign(bool ask)
{
	g_ask = ask;
	if (!ask) g_signed = false;
}

bool source_signed(void) { return g_signed; }

/* fb0 as it says it is now, mapped to read (again, where its memory's size
 * changed) */
static bool geom(fbread_geom *g)
{
	struct fb_fix_screeninfo fx;
	struct fb_var_screeninfo v;
	int64_t from;

	if (g_fd < 0 && (g_fd = open(FB_PATH, O_RDONLY | O_CLOEXEC)) < 0) return false;
	/* Both wait where a flip is under way: the kernel holds fb0's lock from a
	 * program's pan, or the GPU's swap, until the panel has the page */
	from = spent_now();
	if (ioctl(g_fd, FBIOGET_FSCREENINFO, &fx) || ioctl(g_fd, FBIOGET_VSCREENINFO, &v)) return false;
	g_hold += spent_now() - from;
	if (g_map && g_len != fx.smem_len) {
		munmap((void *)g_map, g_len);
		g_map = NULL;
	}
	if (!g_map) {
		void *m = mmap(NULL, fx.smem_len, PROT_READ, MAP_SHARED, g_fd, 0);

		if (m == MAP_FAILED) return false;
		g_map = m;
		g_len = fx.smem_len;
	}
	*g = (fbread_geom){
		.xres = v.xres, .yres = v.yres, .xoffset = v.xoffset, .yoffset = v.yoffset,
		.bpp = v.bits_per_pixel, .red = v.red.offset, .green = v.green.offset, .blue = v.blue.offset,
		.line = fx.line_length, .len = g_len,
	};
	return fbread_ok(g);
}

/* A number from a sysfs file, -1 for none */
static long number_of(const char *dir, const char *name)
{
	char path[1024], buf[32];
	FILE *f;
	long n = -1;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	if (!(f = fopen(path, "r"))) return -1;
	if (fgets(buf, sizeof buf, f)) n = strtol(buf, NULL, 10);
	fclose(f);
	return n;
}

/* The panel is dark: every backlight there is off (its power off, or at 0).
 * fbdev cannot say whether fb0 is blanked (its sysfs blank reads nothing),
 * so the light behind the panel says it, by what each backlight reports of
 * itself, whatever its name. No backlight found: not dark. */
static bool dark(void)
{
	DIR *d = opendir(BACKLIGHTS);
	struct dirent *e;
	int lights = 0, off = 0;

	if (!d) return false;
	while ((e = readdir(d))) {
		char dir[512];
		long power, level;

		if (e->d_name[0] == '.') continue;
		snprintf(dir, sizeof dir, "%s/%s", BACKLIGHTS, e->d_name);
		power = number_of(dir, "bl_power");
		level = number_of(dir, "brightness");
		if (power < 0 && level < 0) continue;
		lights++;
		if (power > 0 || level == 0) off++;
	}
	closedir(d);
	return lights && off == lights;
}

static bool slot_of(const fbread_geom *g, bool half, cap_slot *is)
{
	uint32_t w, h;
	bool turn;

	if (!fbread_size(g, half, &w, &h, &turn)) return false;
	is->w = w;
	is->h = h;
	is->fmt = CAP_NV12;
	is->aspect = fbread_aspect(w, h);
	return cap_bytes(is) != 0;
}

bool source_is(bool half, cap_slot *is)
{
	fbread_geom g;

	g_signed = sign_now();
	return geom(&g) && !dark() && slot_of(&g, half, is);
}

/* A part of the page, read by a core of its own */
typedef struct {
	fbread_geom g;
	bool        half;
	uint32_t   *to, *a, *b;
} part;

static void *part_read(void *arg)
{
	const part *p = arg;

	fbread_copy(g_map, &p->g, p->half, p->to, p->to, p->a, p->b);
	return NULL;
}

/* A trial of by_two is due: 10, 40 and 70 seconds after the first picture, in
 * a test version alone (a "-" in it, src/recsys.c's rule) */
static bool trial(int64_t now)
{
	static const int at[TRIALS] = { 10, 40, 70 };

	if (!strchr(g_version, '-')) return false;
	if (!g_first) g_first = now;
	if (g_tried >= TRIALS || now - g_first < at[g_tried] * 1000000000ll) return false;
	g_tried++;
	return true;
}

/* What a copy takes where two cores read half of the page each, for the log
 * alone: over a copy whose NV12 is made, so it is in no picture. Not for a
 * panel on its side, whose copy has a turn in it. */
static void by_two(const fbread_geom *g, bool half)
{
	static uint32_t a[FBREAD_SIDE], b[FBREAD_SIDE];
	part up = { *g, half, g_panel, g_a, g_b }, low;
	pthread_t other;
	uint32_t w, h;
	int64_t from;
	bool turn;

	up.g.yres = g->yres / 2 & ~3u;
	if (g->yres > g->xres || !fbread_size(&up.g, half, &w, &h, &turn)) return;
	low = up;
	low.g.yoffset += low.g.yres;
	low.to += (size_t)w * h;
	low.a = a;
	low.b = b;
	from = spent_now();
	if (pthread_create(&other, NULL, part_read, &low)) return;
	part_read(&up);
	pthread_join(other, NULL);
	spent_since(&g_two, from);
}

const uint8_t *source_look(bool half, cap_slot *is, double *waited)
{
	fbread_geom g, after;
	const uint32_t *px;
	int64_t from;
	size_t n;

	*waited = 0;
	g_hold = 0;
	g_signed = sign_now();
	if (!geom(&g) || dark() || !slot_of(&g, half, is)) return NULL;
	n = (size_t)is->w * is->h;
	if (n > g_n) {
		free(g_panel);
		free(g_up);
		free(g_nv12);
		g_panel = malloc(n * 4);
		g_up = malloc(n * 4);
		g_nv12 = malloc(n * 3 / 2);
		g_n = g_panel && g_up && g_nv12 ? n : 0;
		if (!g_n) return NULL;
	}
	for (int again = 0;; again++) {
		from = spent_now();
		px = fbread_copy(g_map, &g, half, g_panel, g_up, g_a, g_b);
		spent_since(&g_copy, from);
		if (!px || !geom(&after)) return NULL;
		if (after.yoffset == g.yoffset && after.xoffset == g.xoffset) {
			g_slow = false;
			break;
		}
		/* The page flipped while it was copied: what was copied may be
		 * half the next picture */
		g_met++;
		if (again) g_slow = true;
		if (g_slow) break;
		g.yoffset = after.yoffset;
		g.xoffset = after.xoffset;
	}
	/* The sign gone since: this picture has none */
	if (g_signed) g_signed = sign_now();
	from = spent_now();
	fbread_nv12(px, is->w, is->h, g_nv12);
	spent_since(&g_yuv, from);
	spent_add(&g_held, g_hold);
	if (trial(from)) by_two(&g, half);
	return g_nv12;
}

void source_done(void)
{
}

const char *source_spent(void)
{
	static char say[320];
	size_t n = 0;

	if (!g_copy.n) return "";
	text_addf(say, sizeof say, &n, "; fb0's copy %.1f ms, %.1f at most, %u of %u met a flip", spent_ms(&g_copy), spent_most(&g_copy), g_met, g_copy.n);
	if (g_two.n) text_addf(say, sizeof say, &n, "; a trial by two cores %.1f ms, %.1f at most, %u times", spent_ms(&g_two), spent_most(&g_two), g_two.n);
	text_addf(say, sizeof say, &n, "; NV12 %.1f ms, %.1f at most; the wait for flips %.1f ms a picture, %.1f at most",
	          spent_ms(&g_yuv), spent_most(&g_yuv), spent_ms(&g_held), spent_most(&g_held));
	return say;
}

void source_close(void)
{
	if (g_map) munmap((void *)g_map, g_len);
	if (g_fd >= 0) close(g_fd);
	if (g_disp >= 0) close(g_disp);
	g_disp = -1;
	g_slow = false;
	g_signed = false;
	g_copy = g_yuv = g_held = g_two = (spent){ 0 };
	g_met = 0;
	g_first = 0;
	g_tried = 0;
	g_map = NULL;
	g_len = 0;
	g_fd = -1;
	free(g_panel);
	free(g_up);
	free(g_nv12);
	g_panel = g_up = NULL;
	g_nv12 = NULL;
	g_n = 0;
}

/* --cpu, handheld.c's, says what this always is */
bool source_arg(const char *arg)
{
	return !strcmp(arg, "--cpu");
}

const char *source_name(void)
{
	return "fb0, by the CPU";
}
