/* SPDX-License-Identifier: GPL-3.0-only */
/* check-vidturn: a video that a phone held upright, or upside down, made. The
 * file has its pictures as they lie and the turn that puts them right beside
 * them. Each is opened by the daemon's own picture thread (src/mp4d/vid.c),
 * taken by the launcher's reader (src/mp4video.c), and drawn as the screens
 * draw it (src/platform.h, plat_copy_turned). What comes out must be what
 * FFmpeg makes of the same file: its shape, and the color of each corner.
 *
 *     vidturn-check FILM WIDTH HEIGHT RGB ...   (RGB: FFmpeg's picture of it;
 *                                    mk/checks/check-vidturn.mk makes them) */
#include "../src/mp4frame.h"
#undef MPF_PATH
#define MPF_PATH g_path
static char g_path[64];

#include "vidthread.h"
#define g_th g_vid_th                     /* each has one */
#include "../src/mp4d/vid.c"
#undef g_th
#include "../src/mp4video.c"

unsigned plat_now_ms(void) { return (unsigned)(mono() * 1000); }

static int fails;
#define CHECK(ok, ...) do { const bool k_ = (ok); printf("%s ", k_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); putchar('\n'); fails += !k_; } while (0)

static bool near(const uint8_t *a, const uint8_t *b)
{
	return abs(a[0] - b[0]) < 40 && abs(a[1] - b[1]) < 40 && abs(a[2] - b[2]) < 40;
}

/* The middle of each quarter of `at` on the surface, against the same of FFmpeg's */
static int corners(const SDL_Surface *s, SDL_Rect at, const uint8_t *want, int w, int h)
{
	int right = 0;

	for (int i = 0; i < 4; i++) {
		const int fx = i % 2 ? 3 : 1, fy = i / 2 ? 3 : 1;
		const uint8_t *p = (const uint8_t *)s->pixels + (at.y + at.h * fy / 4) * s->pitch + (at.x + at.w * fx / 4) * 3;

		right += near(p, want + ((h * fy / 4) * w + w * fx / 4) * 3);
	}
	return right;
}

static void one(SDL_Renderer *r, SDL_Surface *s, const char *film, int w, int h, const char *rgb)
{
	const SDL_Rect screen = { 0, 0, 1024, 768 }, wide = { 0, 100, 800, 200 }, tall = { 100, 0, 200, 700 };
	const char *name = strrchr(film, '/') ? strrchr(film, '/') + 1 : film;
	const double shape_ = (double)w / h, t = mono();
	uint8_t *want = malloc((size_t)w * h * 3);
	FILE *f = fopen(rgb, "rb");
	SDL_Texture *x = NULL;
	SDL_Rect src, fit;

	if (!f || !want || fread(want, 3, (size_t)w * h, f) != (size_t)w * h) exit(2);
	fclose(f);
	/* The film before it is on the screen until this one is open */
	const uint32_t was = __atomic_load_n(&g_shm->file, __ATOMIC_ACQUIRE);

	vid_sync(film, 0, 1);
	vid_clock(0, false, 1);
	while (!x && mono() - t < 60) {
		mp4v_update(r);
		if (__atomic_load_n(&g_shm->file, __ATOMIC_ACQUIRE) != was) x = mp4v_texture(&src);
		usleep(2000);
	}
	CHECK(x != NULL, "%s: a picture", name);
	if (x) {
		fit = mp4v_fit(screen);
		CHECK(fabs((double)fit.w / fit.h - shape_) < 0.02 && (fit.w == screen.w || fit.h == screen.h), "%s: %dx%d on the screen, for %dx%d", name, fit.w, fit.h, w, h);
		SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
		SDL_RenderClear(r);
		plat_copy_turned(r, x, &src, (SDL_FRect){ (float)fit.x, (float)fit.y, (float)fit.w, (float)fit.h }, 0);
		SDL_RenderFlush(r);
		CHECK(corners(s, fit, want, w, h) == 4, "%s: upright, as FFmpeg turns it (%d of 4 corners)", name, corners(s, fit, want, w, h));
		/* On the Pixel 2's panel, which is mounted on its side: the picture's
		 * (x, y) from its middle is the panel's (y, -x) (src/device/pixel2.c) */
		{
			const int k = 2, bw = fit.w / k, bh = fit.h / k, cx = 512, cy = 384;
			int right = 0;

			SDL_RenderClear(r);
			plat_copy_turned(r, x, &src, (SDL_FRect){ cx - bw / 2.0f, cy - bh / 2.0f, (float)bw, (float)bh }, -90);
			SDL_RenderFlush(r);
			for (int i = 0; i < 4; i++) {
				const int dx = i % 2 ? bw / 4 : -bw / 4, dy = i / 2 ? bh / 4 : -bh / 4;
				const uint8_t *p = (const uint8_t *)s->pixels + (cy - dx) * s->pitch + (cx + dy) * 3;

				right += near(p, want + ((h * (i / 2 ? 3 : 1) / 4) * w + w * (i % 2 ? 3 : 1) / 4) * 3);
			}
			CHECK(right == 4, "%s: and on a panel on its side (%d of 4 corners)", name, right);
		}
		/* Filled: the sides cut are those that are seen */
		for (int i = 0; i < 2; i++) {
			const SDL_Rect box = i ? tall : wide;
			SDL_Rect part = src;
			const bool on_side = (src.w > src.h) != (w > h);
			double k;

			mp4v_cut(&box, &part);
			k = on_side ? (double)part.h / part.w : (double)part.w / part.h;
			CHECK(fabs(k * box.h / box.w - 1) < 0.03, "%s: cut to %dx%d, its part is %.2f", name, box.w, box.h, k);
		}
		/* Still paused: a seek can decode the orientation on an
		 * earlier keyframe and discard that frame before display. */
		const uint32_t file = g_file, before = g_seen;
		const double until = mono() + 5;
		vid_sync(film, .5, 1);
		vid_clock(.5, false, 1);
		while (!vid_ready() && mono() < until) SDL_Delay(1);
		mp4v_update(r);
		x = mp4v_texture(&src);
		fit = mp4v_fit(screen);
		SDL_RenderClear(r);
		if (x) plat_copy_turned(r, x, &src, (SDL_FRect){ fit.x, fit.y, fit.w, fit.h }, 0);
		SDL_RenderFlush(r);
		CHECK(x && g_seen != before && g_file == file && corners(s, fit, want, w, h) == 4 &&
		      fabs((double)fit.w / fit.h - shape_) < 0.02, "%s: correct turn after a paused same-file seek", name);
		CHECK(g_play == 1, "a seek keeps the PLAY number");
		/* A different PLAY at the very same place needs a publication
		 * of its own, without replacing the same file's decoder. */
		const uint32_t held = g_seen;
		const double by = mono() + 5;
		vid_sync(film, .5, 2);
		while (!vid_ready() && mono() < by) SDL_Delay(1);
		mp4v_update(r);
		CHECK(g_play == 2 && g_seen != held && g_file == file, "%s: new PLAY at the same place", name);
	}
	vid_close();
	free(want);
}

/* A decoder can omit the matrix between keyframes. A real identity
 * matrix, unlike no matrix, cancels the last turn. */
static void matrices(void)
{
	int32_t identity[9];
	AVPacketSideData side = { .type = AV_PKT_DATA_DISPLAYMATRIX, .data = (uint8_t *)identity, .size = sizeof identity };
	AVCodecParameters p = { .coded_side_data = &side, .nb_coded_side_data = 1 };
	AVFrame *f = av_frame_alloc();
	uint32_t turn = 3;

	if (!f) exit(2);
	turn_picture(f, &turn);
	CHECK(turn == 3, "no frame metadata keeps the known turn");
	AVFrameSideData *m = av_frame_new_side_data(f, AV_FRAME_DATA_DISPLAYMATRIX, sizeof identity);
	if (!m) exit(2);
	av_display_rotation_set((int32_t *)m->data, 0);
	turn_picture(f, &turn);
	CHECK(turn == 0, "frame identity resets the turn");
	av_display_rotation_set(identity, 0);
	av_display_rotation_set((int32_t *)m->data, 90);
	if (!turn_stream(&p, &turn)) turn_picture(f, &turn);
	CHECK(turn == 0, "stream identity wins over a turned frame");
	memset(identity, 0, sizeof identity);
	CHECK(!turn_stream(&p, &turn), "a degenerate matrix gives no angle");
	side.size = 1;
	CHECK(!turn_stream(&p, &turn), "ignore a short matrix");
	av_frame_free(&f);
}

int main(int argc, char **argv)
{
	SDL_Surface *s;
	SDL_Renderer *r;

	if (argc < 5 || (argc - 1) % 4) return 2;
	setvbuf(stdout, NULL, _IOLBF, 0);
	av_log_set_level(AV_LOG_QUIET);
	matrices();
	snprintf(g_path, sizeof g_path, "/tmp/zyperos-vidturn-%d", (int)getpid());
	if (!vid_init(NULL) || SDL_Init(SDL_INIT_VIDEO) != 0) return 2;
	s = SDL_CreateRGBSurfaceWithFormat(0, 1024, 768, 24, SDL_PIXELFORMAT_RGB24);
	r = s ? SDL_CreateSoftwareRenderer(s) : NULL;
	if (!r) { printf("FAIL: no renderer: %s\n", SDL_GetError()); return 1; }
	vid_show(true);
	for (int i = 1; i + 3 < argc; i += 4) one(r, s, argv[i], atoi(argv[i + 1]), atoi(argv[i + 2]), argv[i + 3]);
	vid_quit();
	mp4v_release();
	SDL_DestroyRenderer(r);
	SDL_FreeSurface(s);
	unlink(g_path);
	if (fails) { printf("check-vidturn: %d wrong\n", fails); return 1; }
	printf("ok: a video is upright, however the phone was held\n");
	return 0;
}
