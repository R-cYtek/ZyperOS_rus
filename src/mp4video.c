/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4video.h. */
#include "mp4video.h"
#ifdef ZYPEROS_DESK
#include <SDL_image.h>
#endif

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "mp4frame.h"
#include "platform.h"

static mpf_head    *g_head;          /* the frames, mapped read-only */
static unsigned     g_tried_ms;      /* the last look for the file */
static SDL_Texture *g_tex;
static int          g_tw, g_th;      /* the picture's size, in g_tex's top-left corner */
static int          g_xw, g_xh;      /* g_tex's own size: the frames' rows (mpf_stride) */
static unsigned     g_play;          /* PLAY that published the verified texture */
static uint32_t     g_seen;          /* the serial of the picture in g_tex */
static uint32_t     g_file;          /* the file it came from */
static uint32_t     g_color = MPF_BT601;
static uint32_t     g_sar_num, g_sar_den;  /* the uploaded picture's, even while another file opens */
static bool         g_verified;            /* the upload completed from a stable slot */
static bool         g_test;          /* mp4v_test_picture's, not the daemon's */
static int          g_test_trouble = -1;  /* mp4v_test_trouble's, -1 for none */
static uint8_t     *g_test_yuv;         /* ...its planes, for mp4v_pixels */
static char         g_test_format[16];
static unsigned     g_test_rate;

/* The daemon makes the file when it starts and never removes it, so once
 * mapped it stays right; until then it is looked for twice a second at most. */
static bool mapped(void)
{
	void *p;
	int fd;

	if (g_head) return true;
	if (g_tried_ms && plat_now_ms() - g_tried_ms < 500) return false;
	g_tried_ms = plat_now_ms();
	const char *path = MPF_PATH;
#ifdef ZYPEROS_DESK
	/* A check's stand-in daemon has frames of its own, as it has a socket
	 * (ZYPEROS_MP4_SOCKET) */
	const char *own = SDL_getenv("ZYPEROS_MP4_FRAMES");
	if (own && *own) path = own;
#endif
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return false;
	p = mmap(NULL, MPF_SIZE, PROT_READ, MAP_SHARED, fd, 0);
	close(fd);
	if (p == MAP_FAILED) return false;
	g_head = p;
	return true;
}

static bool update_texture(SDL_Renderer *r, unsigned play)
{
	const mpf_slot *sl;
	const uint8_t *y;
	uint32_t seq, w, h, st, cst, file, serial, color, turn, num, den;
	int s;

	if (!mapped() || (s = mpf_peek(g_head, g_seen, &seq)) < 0) return false;
	sl = &g_head->slot[s];
	file = sl->file;
	serial = sl->serial;
	color = sl->color;
	/* A writer can already be preparing the next frame, even within
	 * this file. Read the turn and pixel shape from the selected slot.
	 * An older daemon has only the shared values and no PLAY proof. */
	const bool tagged = g_head->picture[s].serial == serial;
	const unsigned owner = tagged ? g_head->picture[s].play : 0;

	if (play && owner != play) return false;
	turn = tagged ? g_head->picture[s].turn : g_head->turn;
	num = tagged ? g_head->picture[s].sar_num : g_head->sar_num;
	den = tagged ? g_head->picture[s].sar_den : g_head->sar_den;
	/* A new file can be open with the last file's slot still latest.
	 * Do not overwrite the held picture with mismatched metadata. */
	if (file != g_head->file) return false;
	w = sl->w;
	h = sl->h;
	st = sl->stride;
	/* Read again after mpf_peek's look: a picture written meanwhile is
	 * caught by mpf_still_good, but its sizes must still fit the slot */
	if (w == 0 || h == 0 || h > MPF_MAX_H || st < w || st > MPF_MAX_W) return false;
	/* The texture as wide as the frame's rows, a multiple of 128 (mpf_stride:
	 * the Pixel 2's Mesa ran past a texture's buffer when a plane's width was
	 * not a multiple of 64), and as high as the picture, so each frame
	 * overwrites all of it; drawn from the picture's own rectangle
	 * (mp4v_texture) */
	g_verified = false;
	if (!g_tex || g_xw != (int)st || g_xh != (int)h) {
		if (g_tex) SDL_DestroyTexture(g_tex);
		g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING,
		                          (int)st, (int)h);
		if (!g_tex) {
			fprintf(stderr, "mp4: no %ux%u video texture: %s\n", st, h, SDL_GetError());
			g_seen = serial;              /* not tried again every pass */
			g_tw = g_th = g_xw = g_xh = 0;
			return false;
		}
		SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_NONE);
		g_xw = (int)st;
		g_xh = (int)h;
	}
	g_tw = (int)w;
	g_th = (int)h;
	cst = mpf_chroma(st);
	y = mpf_slot_data(g_head, s);
	/* Straight from the shared pages to the GPU, no copy of our own, the
	 * whole texture each time. A picture overwritten while it went
	 * (mpf_still_good) is taken again on the next pass, never held as
	 * a verified picture. */
	if (SDL_UpdateYUVTexture(g_tex, NULL, y, (int)st,
	                         y + (size_t)st * h, (int)cst,
	                         y + (size_t)st * h + (size_t)cst * mpf_chroma(h), (int)cst) < 0) {
		fprintf(stderr, "mp4: video upload: %s\n", SDL_GetError());
		g_seen = serial;
		return false;
	}
	g_file = file;
	g_color = color;
	g_sar_num = num;
	g_sar_den = den;
	SDL_SetTextureUserData(g_tex, (void *)(uintptr_t)(turn & 3));
	if (!mpf_still_good(g_head, s, seq)) return true;
	g_seen = serial;
	g_play = owner;
	g_verified = true;
	return true;
}

bool mp4v_update(SDL_Renderer *r) { return update_texture(r, 0); }

static SDL_Texture *texture(SDL_Rect *src, unsigned held)
{
	if (src) *src = (SDL_Rect){ 0, 0, g_tw, g_th };
	if (g_test) return g_tex;
	if (!g_tex || !g_head || !g_verified) return NULL;
	if (g_file != g_head->file && (!held || held != g_seen)) return NULL;
	/* The matrix the GPU's YUV shader uses, which SDL reads as it draws:
	 * set for this picture each time it is asked for. */
	SDL_SetYUVConversionMode(g_color == MPF_FULL  ? SDL_YUV_CONVERSION_JPEG
	                       : g_color == MPF_BT709 ? SDL_YUV_CONVERSION_BT709
	                                              : SDL_YUV_CONVERSION_BT601);
	return g_tex;
}

SDL_Texture *mp4v_texture(SDL_Rect *src) { return texture(src, 0); }

SDL_Texture *mp4v_texture_of(SDL_Rect *src, unsigned play)
{
	SDL_Texture *t = texture(src, 0);

	return t && !g_test && play && g_play && g_play != play ? NULL : t;
}

SDL_Texture *mp4v_album_texture(SDL_Renderer *r, SDL_Rect *src, bool ready, unsigned play, unsigned *shown)
{
	/* On replay the player can say PLAYING before or after opening the
	 * file. Only this viewer's own verified frame bridges that interval.
	 * No extra texture, sleep or wait for a command acknowledgement. */
	if (!ready && !*shown) return NULL;
	if (play) update_texture(r, play);
	if ((!play || g_play != play) && (!*shown || *shown != g_seen)) return NULL;
	SDL_Texture *frame = texture(src, *shown);

	if (frame) *shown = g_seen;
	return frame;
}

static inline uint32_t to_byte(int v) { return v < 0 ? 0 : v > 255 * 65536 ? 255 : (uint32_t)v >> 16; }

/* One picture's `src` part in `box` of the pixels, turned `q` quarters
 * clockwise, a dot for a dot */
static void pixels_of(uint32_t *px, int w, int h, const SDL_Rect *box, const SDL_Rect *src, const uint8_t *yp, uint32_t st,
                      uint32_t rows, uint32_t color, int q)
{
	/* Y's scale and foot, then red from V, green from U and V, blue from U:
	 * the matrices SDL's shader has, in 65536ths */
	static const int M[3][6] = {
		[MPF_BT601] = { 76309, 16, 104597, 25675, 53279, 132201 },
		[MPF_BT709] = { 76309, 16, 117489, 13975, 34925, 138438 },
		[MPF_FULL]  = { 65536, 0, 91881, 22554, 46802, 116130 },
	};
	const int *m = M[color <= MPF_FULL ? color : MPF_BT601];
	const uint32_t cst = mpf_chroma(st);
	const uint8_t *up = yp + (size_t)st * rows, *vp = up + (size_t)cst * mpf_chroma(rows);
	int x, y;

	for (y = box->y < 0 ? 0 : box->y; y < box->y + box->h && y < h; y++)
		for (x = box->x < 0 ? 0 : box->x; x < box->x + box->w && x < w; x++) {
			/* Where it is across and down the picture as it is seen, then as
			 * it lies, in 65536ths */
			const int64_t a = ((int64_t)(x - box->x) * 65536 + 32768) / box->w, b = ((int64_t)(y - box->y) * 65536 + 32768) / box->h;
			const int64_t u = q == 1 ? b : q == 2 ? 65535 - a : q == 3 ? 65535 - b : a;
			const int64_t v = q == 1 ? 65535 - a : q == 2 ? 65535 - b : q == 3 ? a : b;
			const uint32_t sx = (uint32_t)(src->x + (u * src->w >> 16)), sy = (uint32_t)(src->y + (v * src->h >> 16));
			const int Y = (yp[sy * st + sx] - m[1]) * m[0] + 32768;
			const int U = up[(sy / 2) * cst + sx / 2] - 128, V = vp[(sy / 2) * cst + sx / 2] - 128;

			px[y * w + x] = to_byte(Y + V * m[2]) << 16 | to_byte(Y - U * m[3] - V * m[4]) << 8 | to_byte(Y + U * m[5]);
		}
}

void mp4v_pixels(uint32_t *px, int w, int h, const SDL_Rect *box, const SDL_Rect *src)
{
	const mpf_slot *sl;
	SDL_Rect all = *src;
	uint32_t seq;
	int s;

	memset(px, 0, (size_t)w * (size_t)h * sizeof *px);
	if (box->w < 1 || box->h < 1 || src->w < 1 || src->h < 1) return;
	if (g_test) {
		if (g_test_yuv) pixels_of(px, w, h, box, &all, g_test_yuv, (uint32_t)g_tw, (uint32_t)g_th, MPF_BT601, 0);
		return;
	}
	if (!g_tex || !g_verified || !mapped() || g_file != g_head->file || (s = mpf_peek(g_head, 0, &seq)) < 0) return;
	sl = &g_head->slot[s];
	/* Of the same PLAY as the texture's picture, where a player says it */
	const bool tagged = g_head->picture[s].serial == sl->serial;

	if (tagged && g_head->picture[s].play != g_play) return;
	if (sl->w == 0 || sl->h == 0 || sl->h > MPF_MAX_H || sl->stride < sl->w || sl->stride > MPF_MAX_W) return;
	/* `src` was of the texture's picture: the newest may be of another size */
	if ((int)sl->w != g_tw || (int)sl->h != g_th) all = (SDL_Rect){ 0, 0, (int)sl->w, (int)sl->h };
	/* Written over as it is read, it is torn for one frame at most, and the
	 * next pass reads it again, as mp4v_update has it */
	pixels_of(px, w, h, box, &all, mpf_slot_data(g_head, s), sl->stride, sl->h, sl->color, (int)((tagged ? g_head->picture[s].turn : g_head->turn) & 3));
}

/* On its side, as it is in the texture (plat_copy_turned) */
static bool lies(void)
{
	return g_tex && ((uintptr_t)SDL_GetTextureUserData(g_tex) & 1);
}

/* The picture's shape as it is seen, its pixels' own shape counted */
static double shape(void)
{
	double aspect = (double)g_tw / g_th;

	if (g_sar_num && g_sar_den) aspect *= (double)g_sar_num / g_sar_den;
	return lies() ? 1 / aspect : aspect;
}

void mp4v_cut(const SDL_Rect *box, SDL_Rect *src)
{
	double aspect, k;

	if (!g_tex || g_th <= 0 || box->h <= 0) return;
	aspect = shape();
	k = (double)box->w / box->h;
	/* Cut as it lies in the texture */
	if (lies()) { aspect = 1 / aspect; k = 1 / k; }
	/* Even at both ends: the colors are kept for every two pixels */
	if (aspect > k) {
		int cut = (int)(src->w * (1 - k / aspect) / 4 + 0.5) * 2;

		src->x += cut;
		src->w -= 2 * cut;
	} else {
		int cut = (int)(src->h * (1 - aspect / k) / 4 + 0.5) * 2;

		src->y += cut;
		src->h -= 2 * cut;
	}
}

SDL_Rect mp4v_fit(SDL_Rect box)
{
	double aspect, k;
	SDL_Rect out = box;

	if (!g_tex || g_th <= 0) return box;
	aspect = shape();
	k = (double)box.w / box.h;
	if (aspect >= k) {
		out.w = box.w;
		out.h = (int)(box.w / aspect + 0.5);
	} else {
		out.h = box.h;
		out.w = (int)(box.h * aspect + 0.5);
	}
	out.x = box.x + (box.w - out.w) / 2;
	out.y = box.y + (box.h - out.h) / 2;
	return out;
}

int mp4v_trouble(char *format, size_t n, unsigned *rate_milli)
{
	const char *f;
	uint32_t t;
	size_t i;

	if (g_test_trouble >= 0) {
		t = (uint32_t)g_test_trouble;
		f = g_test_format;
		if (rate_milli) *rate_milli = g_test_rate;
	} else {
		if (!mapped() || g_head->magic != MPF_MAGIC || g_head->version != MPF_VERSION)
			return MPF_FINE;
		t = __atomic_load_n(&g_head->trouble, __ATOMIC_ACQUIRE);
		f = g_head->format;
		if (rate_milli) *rate_milli = g_head->rate_milli;
	}
	if (t != MPF_TOO_BIG && t != MPF_NO_PICTURE) return MPF_FINE;
	/* Copied a byte at a time to its end or the field's: the daemon writes
	 * it only as it opens a file, but never trusted to be terminated */
	if (format && n) {
		for (i = 0; i + 1 < n && i < sizeof g_head->format && f[i]; i++) format[i] = f[i];
		format[i] = 0;
	}
	return (int)t;
}

void mp4v_test_trouble(int trouble, const char *format, unsigned rate_milli)
{
	g_test_trouble = trouble;
	snprintf(g_test_format, sizeof g_test_format, "%s", format ? format : "");
	g_test_rate = rate_milli;
}

/* The texture given back, for a renderer about to be torn down. */
static void mp4v_release(void)
{
	if (g_tex) SDL_DestroyTexture(g_tex);
	g_tex = NULL;
	g_tw = g_th = g_xw = g_xh = 0;
	g_play = g_seen = g_sar_num = g_sar_den = 0;
	g_verified = false;
}

void mp4v_test_picture(SDL_Renderer *r, int w, int h)
{
#ifdef ZYPEROS_DESK
	/* Documentation can supply a still. Decoder and display checks keep
	 * the YUV pattern, including their requested dimensions. */
	const char *still = SDL_getenv("ZYPEROS_SHOT_VIDEO");
	if (still && *still) {
		mp4v_release();
		g_tex = IMG_LoadTexture(r, still);
		if (g_tex && SDL_QueryTexture(g_tex, NULL, NULL, &g_tw, &g_th) == 0) {
			g_xw = g_tw;
			g_xh = g_th;
			g_test = true;
			return;
		}
		fprintf(stderr, "mp4: cannot load shot picture %s: %s\n", still, SDL_GetError());
	}
#endif
	/* The bars in YUV (BT.601 studio range): white, yellow, cyan, green,
	 * magenta, red, blue, and black. */
	static const uint8_t BARS[8][3] = {
		{ 235, 128, 128 }, { 210, 16, 146 }, { 170, 166, 16 }, { 145, 54, 34 },
		{ 106, 202, 222 }, { 81, 90, 240 }, { 41, 240, 110 }, { 16, 128, 128 },
	};
	int cw = (w + 1) / 2, ch = (h + 1) / 2, x, y;
	uint8_t *yp = SDL_malloc((size_t)w * h), *up = SDL_malloc((size_t)cw * ch),
	        *vp = SDL_malloc((size_t)cw * ch);

	if (!yp || !up || !vp) goto done;
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			yp[y * w + x] = y < h * 2 / 3 ? BARS[x * 8 / w][0] : (uint8_t)(16 + 219 * x / w);
	for (y = 0; y < ch; y++)
		for (x = 0; x < cw; x++) {
			bool bar = y < ch * 2 / 3;

			up[y * cw + x] = bar ? BARS[x * 8 / cw][1] : 128;
			vp[y * cw + x] = bar ? BARS[x * 8 / cw][2] : 128;
		}
	/* The planes as the daemon packs them, for mp4v_pixels */
	SDL_free(g_test_yuv);
	g_test_yuv = w & 1 ? NULL : SDL_malloc((size_t)w * h + 2 * (size_t)cw * ch);
	if (g_test_yuv) {
		memcpy(g_test_yuv, yp, (size_t)w * h);
		memcpy(g_test_yuv + (size_t)w * h, up, (size_t)cw * ch);
		memcpy(g_test_yuv + (size_t)w * h + (size_t)cw * ch, vp, (size_t)cw * ch);
	}
	mp4v_release();
	g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, w, h);
	if (!g_tex) goto done;
	SDL_UpdateYUVTexture(g_tex, NULL, yp, w, up, cw, vp, cw);
	g_tw = g_xw = w;
	g_th = g_xh = h;
	g_color = MPF_BT601;
	g_test = true;
done:
	SDL_free(yp);
	SDL_free(up);
	SDL_free(vp);
}
