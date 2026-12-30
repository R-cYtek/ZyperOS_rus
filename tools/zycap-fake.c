/* SPDX-License-Identifier: GPL-3.0-only */
/* The capture's source (src/zycap/source.h) with no handheld: a picture and a
 * sound that belong together, for make check-zycap and check-zyrec.
 *
 * The picture is one dark blue with a line of MARK at its top, what a hidden screen
 * must not let out, and white for a tenth of a second from each whole second
 * of the sound but the first, where the sound has its loud tone. The codec's
 * ring behaves as dmix's does: what has played is silence as soon as anyone
 * asks where it is, and a program mixes in 29 ms ahead of what plays, so a
 * computer with much to do is heard too (tools/zycap-check.c has one that
 * mixes in at the last moment, on a clock of its own).
 *
 *     ZYCAP_FAKE_FMT=nv12|i420|rgb565|xrgb   ZYCAP_FAKE_BUSY=MS (the GPU's wait)
 *     ZYCAP_FAKE_MUTE=1                      no codec at all
 *     ZYCAP_FAKE_FIRST=1                     no flashes: white at the first look, dark from the
 *                                            second on, and nothing new after that
 *     ZYCAP_FAKE_MOVE=S                      after S seconds the sound is another card's,
 *                                            which counts from its own start
 *     ZYCAP_FAKE_HEADSET=FILE                what a Bluetooth headset was sent (src/zycap/headset.h);
 *                                            with it the codec has silence, as every program is on
 *                                            the headset then
 *     ZYCAP_FAKE_NOISE=1                     no blue: 8 by 8 blocks of chance, new
 *                                            each time, for a file of a game's size
 *     ZYCAP_FAKE_SIGN=FILE                   a plane over the picture for as long as FILE is there:
 *                                            a share's sign, or a recording's pill where its first
 *                                            letter is an r. Whether it is a share's is decided as
 *                                            on a handheld (src/zycap/sign.h)
 *     ZYCAP_FAKE_HANG=FILE                   a look at the panel hangs before it reads it for
 *                                            as long as FILE is there, and FILE.in says so */
#include "../src/zycap/sign.h"
#include "../src/zycap/source.h"

#include "zycap-fake.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#define RING  2048
#define AHEAD 1400

static int64_t now_ns(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000000ll + t.tv_nsec;
}

/* The sound's place, from the first time anyone asks for either */
static int64_t place(void)
{
	static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
	static int64_t t0;
	int64_t now;

	pthread_mutex_lock(&mx);
	now = now_ns();
	if (!t0) t0 = now;
	pthread_mutex_unlock(&mx);
	return (int64_t)((double)(now - t0) * 48000 / 1e9);
}

static const char *set(const char *k, const char *or) { const char *v = getenv(k); return v && *v ? v : or; }

bool source_is(bool half, cap_slot *is)
{
	const char *f = set("ZYCAP_FAKE_FMT", "nv12");

	is->w = half ? FAKE_W / 2 : FAKE_W;
	is->h = half ? FAKE_H / 2 : FAKE_H;
	is->fmt = !strcmp(f, "nv12") ? CAP_NV12 : !strcmp(f, "i420") ? CAP_I420 : !strcmp(f, "rgb565") ? CAP_RGB565 : CAP_XRGB8888;
	is->aspect = (4u << 16) / 3;
	return true;
}

static void hang(void)
{
	const char *f = set("ZYCAP_FAKE_HANG", "");
	char in[256];
	FILE *said;

	if (!*f || access(f, F_OK) != 0) return;
	snprintf(in, sizeof in, "%s.in", f);
	if ((said = fopen(in, "w"))) fclose(said);
	while (access(f, F_OK) == 0) nanosleep(&(struct timespec){ 0, 2000000 }, NULL);
}

static bool g_looked;      /* since the last source_close */

const uint8_t *source_look(bool half, cap_slot *is, double *waited)
{
	static uint8_t px[FAKE_W * FAKE_H * 4];
	static int looks;
	const bool first = !looks++, lit = getenv("ZYCAP_FAKE_FIRST") ? first : fake_flash(place() / 48000.0);
	const size_t n = (size_t)FAKE_W * FAKE_H / (half ? 4 : 1);

	hang();
	g_looked = true;
	source_is(half, is);
	*waited = atof(set("ZYCAP_FAKE_BUSY", "0"));
	switch (is->fmt) {
	case CAP_XRGB8888: for (size_t i = 0; i < n; i++) ((uint32_t *)(void *)px)[i] = lit ? 0xffffff : 0x204060; break;
	case CAP_RGB565:   for (size_t i = 0; i < n; i++) ((uint16_t *)(void *)px)[i] = lit ? 0xffff : 0x220c; break;
	case CAP_NV12:
		memset(px, lit ? 235 : 66, n);
		for (size_t i = 0; i < n / 4; i++) px[n + 2 * i] = lit ? 128 : 147, px[n + 2 * i + 1] = lit ? 128 : 112;
		break;
	default:
		memset(px, lit ? 235 : 66, n);
		memset(px + n, lit ? 128 : 147, n / 4);
		memset(px + n + n / 4, lit ? 128 : 112, n / 4);
	}
	if (is->fmt == CAP_NV12 && getenv("ZYCAP_FAKE_NOISE")) {
		static uint32_t seed = 1;

		for (int y = 0; y < (int)is->h; y += 8)
			for (int x = 0; x + 8 <= (int)is->w; x += 8) {
				seed = seed * 1664525u + 1013904223u;
				for (int k = 0; k < 8 && y + k < (int)is->h; k++) memset(px + (y + k) * (int)is->w + x, 16 + (int)(seed >> 25), 8);
			}
	}
	for (int i = 0; i < 64; i++) px[i] = FAKE_MARK(i);
	return px;
}

static bool g_asked;

void source_sign(bool ask) { g_asked = ask; }

bool source_signed(void)
{
	const char *path = getenv("ZYCAP_FAKE_SIGN");
	sign_plane p[2] = { { .crtc = 39, .fb = 46, .w = FAKE_W, .h = FAKE_H, .fmt = SIGN_FMT } };
	FILE *f = g_asked && path ? fopen(path, "r") : NULL;
	int n = 1;

	if (f) {
		p[n] = (sign_plane){ .crtc = 39, .fb = 47, .w = 48, .h = 30, .fmt = SIGN_FMT };
		if (fgetc(f) != 'r') {
			p[n].mark = (recplane_mark){ RECPLANE_SHARE, 2, 48, 30 };
			p[n].lives = true;
		}
		n++;
		fclose(f);
	}
	return sign_up(p, n);
}

void source_done(void) { }
const char *source_spent(void) { return g_looked ? FAKE_SPENT : ""; }
void source_close(void) { g_looked = false; }
bool source_arg(const char *arg) { (void)arg; return false; }
const char *source_name(void) { return "made here"; }

/* ---- the codec ----------------------------------------------------------- */

static int16_t g_ring[2 * RING];
static int64_t g_was, g_mixed, g_base;
static bool    g_moved;

static int64_t at(void *me)
{
	const int64_t p = place();

	(void)me;
	if (p - g_was > RING) g_was = p - RING;
	for (; g_was < p; g_was++) g_ring[2 * (g_was % RING)] = g_ring[2 * (g_was % RING) + 1] = 0;
	for (; g_mixed < p + AHEAD; g_mixed++) g_ring[2 * (g_mixed % RING)] = g_ring[2 * (g_mixed % RING) + 1] = getenv("ZYCAP_FAKE_HEADSET") ? 0 : fake_tone(g_mixed);
	return p - g_base;
}

static void copy(void *me, int64_t from, int16_t *to, unsigned n)
{
	(void)me;
	from += g_base;
	for (unsigned i = 0; i < n; i++) memcpy(to + 2 * i, g_ring + 2 * ((from + i) % RING), 4);
}

bool source_sound(ear_codec *c, unsigned *rate)
{
	if (getenv("ZYCAP_FAKE_MUTE")) return false;
	*c = (ear_codec){ at, copy, NULL, RING };
	*rate = 48000;
	return true;
}

void source_feed(void) { }
const char *source_headset(void) { return set("ZYCAP_FAKE_HEADSET", "/nowhere/heard"); }
bool source_moved(void)
{
	const double s = atof(set("ZYCAP_FAKE_MOVE", "0"));

	if (g_moved || s <= 0 || (double)place() < s * 48000) return false;
	g_base = place();
	return g_moved = true;
}
void source_mute(void) { }
