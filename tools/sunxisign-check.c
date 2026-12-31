/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-sunxisign: a share's sign on the A133 handhelds, from the program
 * that shows it to the capture that has to see it, against one made-up display
 * engine that keeps its layer past any program's end, as the real one does:
 *
 *   - src/sunxisign.c, whole: the pixels where the player sees them on the
 *     Brick's panel and on the Smart Pro's turned one, their colors as the
 *     engine takes them, never written into the buffer on the panel or the
 *     one before it, no frame without CMA memory, a share's mark on a share's
 *     sign alone;
 *   - src/sunxi_layer.h's lock and its word that a sign is up: not for a
 *     program that has ended, a layer that is off, under fb0's, off the panel
 *     or a speck; a program that holds the lock and stands still keeps nobody
 *     from the panel and gives no signed picture;
 *   - src/zycap/fb/fbdev.c, whole, on a made-up fb0: a picture is signed with
 *     the sign up before and after its pixels, and not where it went away in
 *     the middle; the engine is asked only for a share; a game that flips
 *     faster than a copy still gives pictures;
 *   - the launcher's part of src/device/brick.c and Diatom's of
 *     diatom/port/brick.c, cut out of them by the Makefile: off at each stop,
 *     off when the display is lent and when it comes back, and nothing at all
 *     asked of the display by a frame while nobody records or shares. */
#include "../src/sunxisign.c"

#include <signal.h>
#include <sys/file.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>

static int fails;
#define CHECK(cond, what) do { if (cond) printf("  ok   %s\n", what); \
                               else { printf("  FAIL %s\n", what); fails++; } } while (0)

/* ---- the engine, ION and fb0, made up ------------------------------------ */

#define FD_DISP 100
#define FD_ION  101
#define FD_FB   102
#define FD_BUF  200
#define MAX_BUF 32

static int panel_w = 1024, panel_h = 768, rotate, nset, nget, nopen_disp, nbad, nbuf;
static bool no_cma, no_set;
static void *buf[MAX_BUF];
static size_t buflen;
static sunxi_layer_config2 engine;
static void (*at_geom)(int n);            /* the nth time fb0 is asked where it shows */
static int ngeom, yoffset;

static int f_disp(unsigned long request, void *arg)
{
	unsigned long *a = arg;

	if (request == SUNXI_DISP_GET_SCN_WIDTH) return panel_w;
	if (request == SUNXI_DISP_GET_SCN_HEIGHT) return panel_h;
	if (request == SUNXI_DISP_LAYER_SET_CONFIG2 && a[0] == 0 && a[2] == 1) {
		const sunxi_layer_config2 *c = (const sunxi_layer_config2 *)(uintptr_t)a[1];

		nset++;
		if (no_set) { errno = EIO; return -1; }
		if (c->channel != 2 || c->layer_id != 0) nbad++;
		engine = *c;
		if (!c->enable) engine.info.id = 0;
		return 0;
	}
	if (request == 0x4a && a[0] == 0 && a[2] == 1) {
		sunxi_layer_config2 *c = (sunxi_layer_config2 *)(uintptr_t)a[1];

		nget++;
		if (c->channel != 2 || c->layer_id != 0) nbad++;
		*c = engine;
		return 0;
	}
	nbad++;
	errno = EINVAL;
	return -1;
}

static int f_ioctl(int fd, unsigned long request, void *arg)
{
	if (fd == FD_DISP) return f_disp(request, arg);
	if (fd == FD_ION && request == SUNXI_ION_IOC_ALLOC) {
		struct sunxi_ion_alloc *al = arg;

		if (no_cma || al->heap_id_mask != SUNXI_ION_HEAP_CMA) { errno = ENOMEM; return -1; }
		buflen = al->len;
		al->handle = 7;
		return 0;
	}
	if (fd == FD_ION && request == SUNXI_ION_IOC_SHARE) {
		((struct sunxi_ion_fd *)arg)->fd = FD_BUF + nbuf;
		buf[nbuf++] = calloc(1, buflen);
		return 0;
	}
	if (fd == FD_ION && request == SUNXI_ION_IOC_FREE) return 0;
	nbad++;
	errno = EINVAL;
	return -1;
}

static int f_open(const char *path, int flags)
{
	if (!strcmp(path, "/dev/disp")) { nopen_disp++; if (flags & (O_WRONLY | O_RDWR)) nbad++; return FD_DISP; }
	if (!strcmp(path, "/dev/ion")) return FD_ION;
	if (!strcmp(path, "/dev/fb0")) return FD_FB;
	errno = ENOENT;
	return -1;
}
static int f_close(int fd) { (void)fd; return 0; }
static void *f_map(int fd, size_t len) { (void)len; return buf[fd - FD_BUF]; }
static void f_unmap(void *p, size_t len) { (void)p; (void)len; }
static int f_rotate(const char *path) { return strcmp(path, "/sys/class/graphics/fb0/rotate") ? -1 : rotate; }
static const sunxisign_sys FAKE = { f_open, f_close, f_ioctl, f_map, f_unmap, f_rotate };

/* ---- the capture, whole ---------------------------------------------------- */

#include <linux/fb.h>
#include <dirent.h>

static uint32_t fbmem[2 * 768 * 1024];

static int fb_ioctl(int fd, unsigned long request, void *arg)
{
	if (fd == FD_DISP) return f_disp(request, arg);
	if (request == FBIOGET_FSCREENINFO) {
		struct fb_fix_screeninfo *f = arg;

		memset(f, 0, sizeof *f);
		f->smem_len = sizeof fbmem;
		f->line_length = 1024 * 4;
		return 0;
	}
	if (request == FBIOGET_VSCREENINFO) {
		struct fb_var_screeninfo *v = arg;

		if (at_geom) at_geom(++ngeom);
		memset(v, 0, sizeof *v);
		v->xres = 1024;
		v->yres = 768;
		v->yoffset = (uint32_t)yoffset;
		v->bits_per_pixel = 32;
		v->red.offset = 16;
		v->green.offset = 8;
		return 0;
	}
	nbad++;
	return -1;
}

/* The capture's clock: each time it is asked it is one of these further */
static const int *steps;
static int nstep;

static int f_clock(struct timespec *t)
{
	static int64_t ms;

	ms += steps ? steps[nstep++ % 16] : 1;
	*t = (struct timespec){ .tv_sec = ms / 1000, .tv_nsec = ms % 1000 * 1000000 };
	return 0;
}

#define ZYPEROS_VERSION "check"
#define clock_gettime(id, t) f_clock(t)
#define open(path, flags) f_open(path, flags)
#define close(fd) f_close(fd)
#define ioctl(fd, request, arg) fb_ioctl(fd, (unsigned long)(request), arg)
#define mmap(at, len, prot, how, fd, off) ((void)(len), (void)(fd), (void *)fbmem)
#define munmap(p, len) ((void)(p), (void)(len))
#define opendir(path) ((void)(path), (DIR *)NULL)
#include "../src/zycap/fb/fbdev.c"
#undef clock_gettime
#undef open
#undef close
#undef ioctl
#undef mmap
#undef munmap
#undef opendir


/* ---- the launcher's part, as src/device/brick.c has it --------------------- */

#define ZYPEROS_SCREEN_W 1024
static bool display_lent;
static int disp_fd = FD_DISP;
static int *win = &disp_fd;
bool plat_sign_room(int *w, float *scale);
bool plat_sign_show(const uint32_t *px, int w, int h, int x, int y, bool share);
bool plat_sign_shown(void);
#include "sunxisign_launcher.h"

/* ---- Diatom's part, as diatom/port/brick.c has it --------------------------- */

#include <pthread.h>
typedef struct { uint32_t px[64 * 16]; int w, h; struct { uint8_t share; } look; } rec_drawn;
static bool g_rec_on, g_rec_refused, g_lowbat, moved_now;
static uint8_t share_now;
static int npaint;
static int g_disp_fd = FD_DISP;
static struct { uint32_t xres, yres; } g_vinfo = { 1024, 768 };
static float panel_unit_scale(int w, int h) { (void)w; (void)h; return 1; }
static bool rec_paint(rec_drawn *d, bool beside, float scale, bool *moved)
{
	(void)scale;
	npaint++;
	*moved = moved_now;
	moved_now = false;
	if (!beside || !g_rec_on) return false;
	d->w = 64;
	d->h = 16;
	d->look.share = share_now;
	return true;
}
static void recpill_place(float s, int w, int sw, int under, bool dot, int *x, int *y)
{
	(void)s; (void)dot;
	*x = sw - w - 20;
	*y = 20 + under;
}
#include "sunxisign_diatom.h"

/* ---- the checks ------------------------------------------------------------- */

static uint32_t sign[90 * 30];

/* The pixel that the panel shows at (x, y) of itself, 0 for outside the sign */
static uint32_t glass(int x, int y)
{
	const sunxi_rect *w = &engine.info.screen_win;
	const uint32_t *b;

	if (!engine.enable || x < w->x || y < w->y || x >= w->x + (int)w->w || y >= w->y + (int)w->h) return 0;
	b = buf[engine.info.fb.fd - FD_BUF];
	return b[(size_t)((int)(engine.info.fb.crop.y >> 32) + y - w->y) * engine.info.fb.size[0].w +
	         (size_t)((int)(engine.info.fb.crop.x >> 32) + x - w->x)];
}

static uint32_t mul(uint32_t v)
{
	const uint32_t a = v >> 24;
	uint32_t o = a << 24;

	for (int s = 0; s < 24; s += 8) o |= (((v >> s & 255) * a + 127) / 255) << s;
	return o;
}

static void shows(const char *name, int pw, int ph, int rot)
{
	sunxisign_panel p;
	bool same = true, apart = true;
	int last[2] = { -1, -1 };
	char what[160];

	panel_w = pw;
	panel_h = ph;
	rotate = rot;
	snprintf(what, sizeof what, "%s: its panel is known", name);
	CHECK(sunxisign_panel_of(FD_DISP, &p) && p.pw == pw && p.ph == ph, what);
	for (int n = 0; n < 7; n++) {
		void *held[2] = { last[0] < 0 ? NULL : buf[last[0]], last[1] < 0 ? NULL : buf[last[1]] };
		static uint32_t was[2][1 << 16];
		const size_t room = sizeof was[0] < buflen ? sizeof was[0] : buflen;

		for (int i = 0; i < 90 * 30; i++) sign[i] = (uint32_t)(i % 256) << 24 | (uint32_t)(i * 2654435u + (uint32_t)n) % 0xffffffu;
		for (int i = 0; i < 2; i++) if (held[i]) memcpy(was[i], held[i], room);
		same &= sunxisign_show(&p, sign, 90, 30, 700, 40, n & 1);
		for (int i = 0; i < 2; i++) if (held[i]) apart &= !memcmp(was[i], held[i], room);
		/* The kernel's turn of fb0: a landscape (x, y) at the panel's (y, W - 1 - x) */
		for (int y = 0; y < 30; y++)
			for (int x = 0; x < 90; x++)
				same &= (rot ? glass(40 + y, ph - 1 - (700 + x)) : glass(700 + x, 40 + y)) == mul(sign[y * 90 + x]);
		same &= engine.info.zorder > 0 && engine.info.fb.pre_multiply;
		same &= sunxi_sign_up(&engine, pw, ph) == (bool)(n & 1);
		last[1] = last[0];
		last[0] = engine.info.fb.fd - FD_BUF;
	}
	snprintf(what, sizeof what, "%s: each point where the player sees it, over fb0's, a share's alone with its mark", name);
	CHECK(same, what);
	snprintf(what, sizeof what, "%s: never written into the buffer on the panel or the one before it", name);
	CHECK(apart, what);
	sunxisign_hide(&p);
	snprintf(what, sizeof what, "%s: taken down, and no sign", name);
	CHECK(!engine.enable && !sunxi_sign_up(&engine, pw, ph), what);
	sunxisign_forget();
}

static long ms_now(void)
{
	struct timeval t;

	gettimeofday(&t, NULL);
	return (long)(t.tv_sec * 1000 + t.tv_usec / 1000);
}

static sunxisign_panel P;
static void gone_in_middle(int n) { if (n == 2) sunxisign_hide(&P); }
static void flips(int n) { (void)n; yoffset = 768 - yoffset; }
static void flip_once(int n) { if (n == 2) yoffset = 768 - yoffset; }

int main(void)
{
	cap_slot is;
	double waited;
	sunxi_layer_config2 c;
	pid_t child;
	int st;

	sunxisign_os = &FAKE;
	shows("the Brick", 1024, 768, 0);
	shows("the Smart Pro", 720, 1280, 0x300);
	panel_w = 1024, panel_h = 768, rotate = 0x100;
	CHECK(!sunxisign_panel_of(FD_DISP, &P), "a turn that is not known: no sign there");
	rotate = 0;
	sunxisign_panel_of(FD_DISP, &P);

	/* What is no sign */
	no_cma = true;
	CHECK(!sunxisign_show(&P, sign, 90, 30, 10, 10, true) && !engine.enable, "no memory for it: none shown, and it is said so");
	no_cma = false;
	B.none = false;
	CHECK(sunxisign_show(&P, sign, 90, 30, 10, 10, true) && sunxi_sign_up(&engine, 1024, 768), "a share's sign is up");
	c = engine;
	c.info.zorder = 0;
	CHECK(!sunxi_sign_up(&c, 1024, 768), "under fb0's layer: no sign");
	c = engine;
	c.enable = 0;
	CHECK(!sunxi_sign_up(&c, 1024, 768), "off: no sign");
	c = engine;
	c.info.screen_win.x = 1000;
	CHECK(!sunxi_sign_up(&c, 1024, 768), "in part off the panel: no sign");
	c = engine;
	c.info.screen_win.w = 2;
	CHECK(!sunxi_sign_up(&c, 1024, 768), "a speck: no sign");
	c = engine;
	c.info.alpha_mode = 1;
	c.info.alpha_value = 0;
	CHECK(!sunxi_sign_up(&c, 1024, 768), "made clear as a whole: no sign");
	CHECK(!sunxi_sign_id(false, 500) && !sunxi_sign_id(true, 0x400000) && sunxi_sign_id(true, 0x3fffff) == 0xA5FFFFFFu,
	      "a mark for a share's alone, for each number a program can have");

	/* The capture, on fb0 */
	source_sign(false);
	nopen_disp = nget = 0;
	CHECK(source_look(false, &is, &waited) && !source_signed() && !nopen_disp && !nget,
	      "a recording: its picture, and the engine asked nothing");
	source_sign(true);
	CHECK(source_look(false, &is, &waited) && is.w == 1024 && source_signed() && nget == 2, "a share with its sign up: a signed picture");
	CHECK(source_is(false, &is) && source_signed(), "and signed where no pixel is read");
	ngeom = 0;
	at_geom = gone_in_middle;
	CHECK(source_look(false, &is, &waited) && ngeom == 2 && !source_signed(), "the sign taken away in the middle of a picture: not signed");
	at_geom = NULL;
	CHECK(source_look(false, &is, &waited) && !source_signed(), "and none after it");
	sunxisign_show(&P, sign, 90, 30, 10, 10, false);
	CHECK(source_look(false, &is, &waited) && !source_signed(), "a recording's pill is no share's sign");

	/* The owner crashes: the engine keeps its layer */
	if (!(child = fork())) _exit(0);
	waitpid(child, &st, 0);
	sunxisign_show(&P, sign, 90, 30, 10, 10, true);
	engine.info.id = sunxi_sign_id(true, child);
	CHECK(source_look(false, &is, &waited) && engine.enable && !source_signed(),
	      "its program has ended and the layer is still there: not signed");
	sunxisign_show(&P, sign, 90, 30, 10, 10, true);

	/* One that holds the lock and stands still */
	{
		int ready[2], fd;
		char b;
		long t;

		if (pipe(ready)) return 1;
		if (!(child = fork())) {
			fd = open(SUNXI_LAYER_LOCK, O_RDWR | O_CREAT, 0600);
			flock(fd, LOCK_EX);
			if (write(ready[1], "x", 1) != 1) _exit(1);
			for (;;) pause();
		}
		if (read(ready[0], &b, 1) != 1) return 1;
		kill(child, SIGSTOP);
		t = ms_now();
		CHECK(source_look(false, &is, &waited) && !source_signed(), "a stopped program holds the lock: no signed picture");
		CHECK(sunxisign_show(&P, sign, 90, 30, 10, 10, true) && ms_now() - t < 1500, "and the panel is not kept from the others");
		kill(child, SIGKILL);
		waitpid(child, &st, 0);
		CHECK(source_look(false, &is, &waited) && source_signed(), "the lock free again: signed again");
	}

	/* A game faster than a copy */
	{
		int got = 0;

		ngeom = 0;
		at_geom = flips;
		for (int i = 0; i < 10; i++) got += source_look(false, &is, &waited) != NULL;
		CHECK(got == 10 && ngeom == 21, "a flip into every copy: each look gives a picture, and only the first copies twice");
		at_geom = NULL;
		source_look(false, &is, &waited);
		ngeom = 0;
		at_geom = flip_once;
		CHECK(source_look(false, &is, &waited) && ngeom == 3, "one flip after a copy with none: copied once more");
		at_geom = NULL;
	}

	/* What the pictures cost, for the log */
	{
		/* A picture: until fb0 is asked, its answer; until a copy, the copy; the
		 * answer after it; until its NV12, NV12 */
		static const int took[16] = { 5, 3, 700, 26, 5, 1, 700, 9,   5, 17, 700, 48, 5, 13, 700, 14 };
		static uint32_t whole[1024 * 768], turned[1024 * 768];

		source_close();
		CHECK(!strcmp(source_spent(), ""), "nothing read since it was closed: nothing said");
		steps = took;
		for (int i = 0; i < 2; i++) source_look(false, &is, &waited);
		CHECK(!strcmp(source_spent(), "; fb0's copy 37.0 ms, 48.0 at most, 0 of 2 met a flip; NV12 11.5 ms, 14.0 at most; "
		                              "the wait for flips 17.0 ms a picture, 30.0 at most"),
		      "the copy's time, NV12's and the wait for fb0's lock, each its own");
		steps = NULL;
		source_close();
		at_geom = flips;
		for (int i = 0; i < 10; i++) source_look(false, &is, &waited);
		at_geom = NULL;
		source_look(false, &is, &waited);
		CHECK(strstr(source_spent(), ", 11 of 12 met a flip;"), "each copy, and those a flip met");

		/* Two cores, in a test version: three times in one recording, the page as
		 * one core reads it. A picture here takes 2 s, eight looks at the clock,
		 * and a trial half a second, two of its own */
		for (size_t i = 0; i < sizeof fbmem / sizeof fbmem[0]; i++) fbmem[i] = (uint32_t)(i * 2654435761u) & 0xffffff;
		for (int half = 0; half < 2; half++) {
			static const int quarter[16] = { 250, 250, 250, 250, 250, 250, 250, 250, 250, 250, 250, 250, 250, 250, 250, 250 };
			const uint32_t *one;
			fbread_geom g;
			int at[4] = { 0 }, n = 0;

			source_close();
			steps = quarter;
			g_version = "1.1.3-rc.2";
			for (int i = 0; i < 45; i++) {
				const uint32_t before = g_two.n;

				source_look(half, &is, &waited);
				if (g_two.n != before && n < 4) at[n++] = i;
			}
			CHECK(n == 3 && at[0] == 5 && at[1] == 20 && at[2] == 35, "a trial by two cores at 10, 40 and 70 seconds, and no other");
			CHECK(strstr(source_spent(), "; a trial by two cores 250.0 ms, 250.0 at most, 3 times; NV12"), "said as a trial, with its time");
			source_close();
			for (int i = 0; i < 7; i++) source_look(half, &is, &waited);
			CHECK(g_two.n == 1, "from the start again in the next recording");
			source_close();
			g_version = "1.1.3";
			for (int i = 0; i < 45; i++) source_look(half, &is, &waited);
			CHECK(!g_two.n && strstr(source_spent(), " met a flip; NV12 "), "never in a release, whose line has no trial");
			steps = NULL;
			one = geom(&g) ? fbread_copy(g_map, &g, half, whole, turned, g_a, g_b) : NULL;
			memset(g_panel, 0xee, (size_t)is.w * is.h * 4);
			by_two(&g, half);
			CHECK(one && !memcmp(g_panel, one, (size_t)is.w * is.h * 4), half ? "and at half size" : "two cores read the whole page, as one does");
		}
		memset(fbmem, 0, sizeof fbmem);
	}
	source_close();

	/* The launcher */
	{
		int w;
		float k;

		CHECK(plat_sign_room(&w, &k) && w == 1024 && k == 1, "launcher: room for a sign, the panel's width");
		CHECK(plat_sign_show(sign, 90, 30, 10, 10, true) && plat_sign_shown() && sunxi_sign_up(&engine, 1024, 768), "launcher: up");
		no_set = true;
		CHECK(!plat_sign_show(sign, 90, 30, 10, 10, true) && !plat_sign_shown(), "launcher: refused, and it says so");
		no_set = false;
		plat_sign_show(sign, 90, 30, 10, 10, true);
		CHECK(plat_sign_show(NULL, 0, 0, 0, 0, false) && !engine.enable && !plat_sign_shown(), "launcher: taken down");
		plat_sign_show(sign, 90, 30, 10, 10, true);
		sunxisign_release();
		CHECK(display_lent && !engine.enable && !plat_sign_shown() && !plat_sign_room(&w, &k),
		      "launcher: its sign is off before a game has the display, and none goes up then");
		CHECK(!plat_sign_show(sign, 90, 30, 10, 10, true) && !engine.enable, "launcher: not even if asked");
		engine.enable = 1;                       /* a game's program that crashed */
		sunxisign_take();
		CHECK(!display_lent && !engine.enable, "launcher: what a crashed game left is off as the display comes back");
		sunxisign_forget();
	}

	/* Diatom */
	nset = nget = npaint = 0;
	for (int i = 0; i < 600; i++) rec_beside(0);
	CHECK(!nset && !nget && !npaint, "Diatom, nobody records or shares: 600 frames ask the display nothing");
	g_rec_on = moved_now = true;
	share_now = 1;
	for (int i = 0; i < 600; i++) rec_beside(0);
	CHECK(nset == 1 && !nget && sunxi_sign_up(&engine, 1024, 768) && !g_rec_refused, "Diatom, a share: 600 frames, one word to the display");
	/* The last one left: the sign goes in its own time, and is no share's */
	share_now = RECPILL_EXIT;
	moved_now = true;
	rec_beside(0);
	CHECK(engine.enable && !sunxi_sign_up(&engine, 1024, 768), "Diatom, a share that is over: its sign on its way out signs no picture");
	no_set = moved_now = true;
	rec_beside(0);
	CHECK(!g_rec_refused, "Diatom: refused there, it is no share's sign that is missing");
	no_set = false;
	share_now = 1;
	moved_now = true;
	rec_beside(0);
	CHECK(sunxi_sign_up(&engine, 1024, 768) && !g_rec_refused, "Diatom: another share, and its sign signs again");
	rec_beside_off();
	CHECK(!engine.enable, "Diatom: off at a stop");
	rec_beside(0);
	CHECK(engine.enable, "Diatom: up again with the next frame");
	no_set = moved_now = true;
	rec_beside(0);
	CHECK(g_rec_refused && !g_beside_up, "Diatom: refused, and the host hears it");
	no_set = false;
	g_rec_on = false;
	rec_beside(0);
	rec_beside_off();
	g_rec_on = moved_now = true;
	rec_beside(0);
	g_rec_on = false;
	rec_beside(0);
	CHECK(!engine.enable && !g_rec_refused, "Diatom: the share over, the sign off");

	CHECK(!nbad, "no question that the driver does not know, and no layer but ours");
	if (fails) {
		printf("check-sunxisign: %d failed\n", fails);
		return 1;
	}
	printf("ok: the sign of a share on the A133's own layer, and no signed picture without it\n");
	return 0;
}
