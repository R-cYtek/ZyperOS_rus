/* SPDX-License-Identifier: GPL-3.0-only */
/* zycap (src/zycap/) with no handheld: its rules alone, then the program itself
 * over a source made here (tools/zycap-fake.c), with readers and screens at its
 * door. make check-zycap.
 *
 *     zycap-check ZYCAP FOLDER */
#include "../src/capsay.h"
#include "../src/zycap/busy.h"
#include "../src/zycap/card.h"
#include "../src/zycap/ear.h"
#include "../src/zycap/headset.h"
#include "../src/zycap/pace.h"
#include "../src/zycap/share.h"
#include "../src/zycap/tapmix.h"
#include "heard.h"
#include "zycap-door.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

/* ---- the rate ------------------------------------------------------------ */

/* `s` seconds of waits of `ms`, from *t on */
static void pass(pace *p, int64_t *t, double s, double ms)
{
	const int64_t end = *t + (int64_t)(s * 1e9);

	for (; *t < end; *t += 1000000000ll / p->fps) pace_took(p, *t, ms);
}

static void rates(void)
{
	int64_t t = 5000 * MS, from;
	int twice = 0;
	pace p;

	printf("how many pictures a second\n");
	pace_open(&p, 30);
	pass(&p, &t, 30, 3.2);
	ck(p.fps == 30, "a GPU with room: all that was asked for", "%d", p.fps);
	pass(&p, &t, 1.2, 9.2);
	ck(p.fps == 20, "a full one: fewer within a second or so", "%d", p.fps);
	pass(&p, &t, 5, 13.5);
	ck(p.fps == 10, "and fewer still, 10 at the least", "%d", p.fps);
	pass(&p, &t, 8, 2);
	ck(p.fps == 10, "a quiet moment changes nothing", "%d", p.fps);
	pass(&p, &t, 40, 2);
	ck(p.fps == 30, "a quiet minute does", "%d", p.fps);
	pass(&p, &t, 20, 5);
	ck(p.fps == 30, "between the two it stays", "%d", p.fps);
	/* One that is full at 30 and has room at 20: not up and down for ever */
	pace_open(&p, 30);
	from = t;
	while (t - from < 600 * 1000 * MS) {
		const int was = p.fps;

		pass(&p, &t, 1, p.fps > 20 ? 9 : 2);
		twice += p.fps > was;
	}
	ck(twice <= 12, "one at the edge is tried ever less often", "%d times up in ten minutes", twice);
	pace_open(&p, 30);
	pace_most(&p, 60);
	ck(p.fps == 60, "a reader that wants more gets it", "%d", p.fps);
	pace_most(&p, 15);
	ck(p.fps == 15, "and one that wants less", "%d", p.fps);

	/* How full it is, for a reader that has a size to choose */
	pace_open(&p, 30);
	from = t;
	while (p.mid <= 0 && t - from < 2000 * MS) {
		pace_took(&p, t, 9.2);
		t += 33 * MS;
	}
	ck(p.mid > 9 && t - from < 300 * MS, "how full it is, is known in a quarter of a second", "%.1f after %lld ms", p.mid, (long long)((t - from) / MS));
	pace_open(&p, 30);
	pass(&p, &t, 0.3, 0);
	ck(p.mid > 0, "and that nothing is waited for, as well", "%.4f", p.mid);
	pace_open(&p, 20);
	pace_least(&p, PACE_LEAST_HALF);
	pass(&p, &t, 8, 13.5);
	ck(p.fps == 20, "a small picture is not taken down below 20", "%d", p.fps);
}

/* ---- the sound ----------------------------------------------------------- */

#define RING 2048
static struct {
	int16_t ring[2 * RING];
	int64_t p, was, mixed;
	int     lead, slip;       /* how far ahead it is mixed; how far it plays while it is read */
	bool    gone;
} K;

static int64_t k_at(void *me)
{
	(void)me;
	if (K.gone) return -1;
	for (; K.was < K.p; K.was++) memset(K.ring + 2 * (K.was % RING), 0, 4);
	for (; K.mixed < K.p + K.lead; K.mixed++) K.ring[2 * (K.mixed % RING)] = (int16_t)(K.mixed | 1), K.ring[2 * (K.mixed % RING) + 1] = (int16_t)(K.mixed >> 15 | 1);
	return K.p;
}

static void k_copy(void *me, int64_t from, int16_t *to, unsigned n)
{
	(void)me;
	/* It plays on, and somebody asked where, before a byte is read */
	K.p += K.slip;
	for (; K.was < K.p; K.was++) memset(K.ring + 2 * (K.was % RING), 0, 4);
	for (unsigned i = 0; i < n; i++) memcpy(to + 2 * i, K.ring + 2 * ((from + i) % RING), 4);
}

static void sounds(void)
{
	const ear_codec c = { k_at, k_copy, NULL, RING };
	static int16_t got[2 * EAR_KEEP];
	static ear e;
	char what[100];
	int64_t from, at, next = -1;
	long wrong = 0, holes = 0, heard = 0, silent = 0;
	int n;

	printf("the codec's ring\n");
	memset(&K, 0, sizeof K);
	K.p = K.was = K.mixed = 123456;
	K.lead = 1900;
	srand(7);
	ear_start(&e, RING);
	for (int i = 0; i < 4000; i++) {
		/* 1 to 21 ms from one turn to the next, and a read can take 5 at
		 * both: 31.4 of the 32 that are read ahead */
		K.p += 48 + rand() % (20 * 48);
		K.slip = rand() % 8 ? 3 : rand() % 250;
		n = ear_turn(&e, &c, &from, got, &at);
		if (n < 0) { wrong = -1; break; }
		if (next >= 0 && from != next) holes++;
		next = from + n;
		for (int k = 0; k < n; k++) wrong += got[2 * k] != (int16_t)((from + k) | 1) || got[2 * k + 1] != (int16_t)((from + k) >> 15 | 1);
		heard += n;
	}
	ck(!wrong && !holes && !e.missed && heard > 1000000, "every frame, once and as it was, whenever it is looked at", "%ld wrong, %ld holes, %lld missed of %ld",
	   wrong, holes, (long long)e.missed, heard);
	/* A game that mixes 12 ms ahead, looked at every 10 */
	K.lead = 576;
	for (int i = 0; i < 40; i++) K.p += 480, K.slip = 3, n = ear_turn(&e, &c, &from, got, &at);
	next = from + n;
	wrong = 0;
	for (int i = 0; i < 2000; i++) {
		K.p += 440 + rand() % 40;
		K.slip = 3;
		n = ear_turn(&e, &c, &from, got, &at);
		for (int k = 0; k < n; k++) wrong += got[2 * k] != (int16_t)((from + k) | 1);
	}
	ck(!wrong, "and what is mixed in at the last moment", "%ld wrong", wrong);
	K.lead = 1900;
	for (int i = 0; i < 9; i++) K.p += 480, n = ear_turn(&e, &c, &from, got, &at);
	next = from + n;
	K.p += 9000;
	n = ear_turn(&e, &c, &from, got, &at);
	for (int k = 0; k < n; k++) {
		if (!got[2 * k]) silent++;
		else wrong += got[2 * k] != (int16_t)((from + k) | 1);
	}
	ck(!wrong && e.missed > 5000 && silent > 1000 && from + n >= K.p, "a turn far too late: silence there, and all after it in its place", "%ld wrong, %lld missed, %ld silent",
	   wrong, (long long)e.missed, silent);
	/* Every 10 ms, and one of them late: what is lost is one hole of just
	 * that length, and not a frame after it is moved */
	for (int late = 0; late <= 50; late += late == 10 ? 20 : late ? 20 : 10) {
		const int gap = 480 + late * 48, lost = gap - (int)EAR_AHEAD;
		const int64_t missed = e.missed;
		long moved = 0, runs = 0;
		bool quiet = false;

		silent = wrong = 0;
		K.slip = 0;
		for (int i = 0; i < 40; i++) {
			K.p += i == 20 ? gap : 480;
			n = ear_turn(&e, &c, &from, got, &at);
			if (i < 10) { next = from + n; continue; }
			moved += from != next;
			next = from + n;
			for (int k = 0; k < n; k++) {
				const bool q = !got[2 * k] && !got[2 * k + 1];

				runs += q && !quiet;
				quiet = q;
				silent += q;
				wrong += !q && (got[2 * k] != (int16_t)((from + k) | 1) || got[2 * k + 1] != (int16_t)((from + k) >> 15 | 1));
			}
		}
		snprintf(what, sizeof what, "a turn %d ms late: %s", late, lost > 0 ? "one hole of what it lost, all else in its place" : "nothing lost");
		ck(!wrong && !moved && silent == (lost > 0 ? lost : 0) && runs == (lost > 0) && e.missed - missed == silent, what,
		   "%ld wrong, %ld moved, %ld silent in %ld holes, %lld missed, %d expected", wrong, moved, silent, runs, (long long)(e.missed - missed), lost > 0 ? lost : 0);
	}
	K.p -= 5000;
	K.was = K.p;
	ck(ear_turn(&e, &c, &from, got, &at) < 0, "a codec that began again is said", "not");
	K.gone = true;
	ear_start(&e, RING);
	ck(ear_turn(&e, &c, &from, got, &at) < 0, "and one that is gone", "not");
}

static void clocks(void)
{
	ear_clock c = { 0 };
	double worst = 0, back = 0;
	int64_t was = 0;

	printf("the clock\n");
	/* The codec is 90 parts in a million slow, and tells its place a period
	 * at a time */
	for (int i = 1; i <= 60000; i++) {
		const int64_t ns = (int64_t)i * 10 * MS + rand() % (3 * MS);
		const double is = (double)ns / 1e9 * 48000 * 0.99991;
		int64_t at;

		ear_clock_said(&c, ns, (int64_t)is / 512 * 512, 48000);
		at = ear_clock_at(&c, ns, 48000);
		if (i > 200 && fabs((double)at - is) > worst) worst = fabs((double)at - is);
		if (at < was) back++;
		was = at;
	}
	ck(worst < 240 && !back, "within 5 ms of the codec for ten minutes, and never back", "%.0f frames, %.0f times back", worst, back);
}

/* ---- the memory ---------------------------------------------------------- */

static share g_mem;
static atomic_bool g_done;

/* The launcher's card in the picture: a file with a white middle on near black */
static void cards(const char *dir)
{
	enum { W = 200, H = 100 };
	static uint8_t px[W * H * 4];
	const uint8_t head[8] = { 'D', 'T', 'O', 'V', W, 0, H, 0 };
	const cap_slot like[] = {
		{ .w = 640, .h = 480, .fmt = CAP_NV12, .aspect = 65536 * 4 / 3 },
		{ .w = 320, .h = 240, .fmt = CAP_NV12, .aspect = 65536 * 4 / 3 },
		{ .w = 1280, .h = 720, .fmt = CAP_I420, .aspect = 65536 * 16 / 9 },
		{ .w = 720, .h = 720, .fmt = CAP_XRGB8888, .aspect = 65536 },
		{ .w = 640, .h = 480, .fmt = CAP_RGB565, .aspect = 65536 * 4 / 3 },
	};
	char file[200];
	capcard c;
	const uint8_t *p;
	FILE *f;
	int bad = 0;

	printf("the card\n");
	for (int i = 0; i < W * H; i++) {
		const bool in = i % W >= 50 && i % W < 150 && i / W >= 25 && i / W < 75;

		px[4 * i] = in ? 255 : 16;
		px[4 * i + 1] = in ? 255 : 19;
		px[4 * i + 2] = in ? 255 : 17;
		px[4 * i + 3] = 255;
	}
	snprintf(file, sizeof file, "%s/card", dir);
	if (!(f = fopen(file, "wb"))) return ck(false, "a file for it", "%s", strerror(errno));
	fwrite(head, 1, sizeof head, f);
	fwrite(px, 1, sizeof px, f);
	fclose(f);
	ck(capcard_open(&c, file), "it is read", "not");
	for (size_t k = 0; k < sizeof like / sizeof *like; k++) {
		const cap_slot *is = &like[k];
		const uint32_t bytes = is->fmt == CAP_XRGB8888 ? 4 : is->fmt == CAP_RGB565 ? 2 : 1;
		const uint32_t cx = is->w / 2, cy = is->h / 2;
		/* The last pixel with none of the white in it, whose edge is 50
		 * units from the middle, and one well inside */
		const uint32_t out = cx - (50 * is->h + 767) / 768 - 1, in = cx - 47 * is->h / 768;
		const uint8_t white = is->fmt == CAP_NV12 || is->fmt == CAP_I420 ? 235 : 255;
		uint8_t mid, edge, corner, inner;

		if (!(p = capcard_get(&c, is))) { bad++; continue; }
		/* Of two bytes the second says how bright it is */
		mid = p[(cy * is->w + cx) * bytes + bytes / 2 % 2];
		inner = p[(cy * is->w + in) * bytes + bytes / 2 % 2];
		edge = p[(cy * is->w + out) * bytes + bytes / 2 % 2];
		corner = p[bytes / 2 % 2];
		bad += mid != white || inner != white || edge != corner || corner > 32;
		if (is->fmt == CAP_NV12 || is->fmt == CAP_I420)
			bad += abs(p[(size_t)is->w * is->h + (size_t)(is->h / 4) * (is->fmt == CAP_NV12 ? is->w : is->w / 2)] - 128) > 2;
		bad += capcard_get(&c, is) != p;
	}
	ck(!bad, "in the middle at its size, on its own color, in each format", "%d faults", bad);
	capcard_close(&c);
	/* A file cut short is none */
	if (truncate(file, 1000) != 0) return ck(false, "a file cut short", "%s", strerror(errno));
	ck(!capcard_open(&c, file), "a file cut short is no card", "it is");
	p = capcard_get(&c, &like[0]);
	ck(p && p[0] == 16 && p[640 * 240 + 320] == 16 && p[640 * 480] == 128, "with none it is plain black", "%d", p ? p[0] : -1);
	capcard_close(&c);
	ck(!capcard_open(&c, "/nowhere/card"), "and so it is with no file at all", "not");
	unlink(file);
}

/* The formats a mix can have, and a volume in front of it taken off */
static void mixes(void)
{
	static const int16_t in[4] = { 12000, -12000, 1, -32768 };
	static const struct { const char *name; tap_fmt f; unsigned bytes, low; } F[] = {
		{ "S16_LE", TAP_S16, 2, 0 }, { "S24_3LE", TAP_S24_3, 3, 1 }, { "S24_LE", TAP_S24, 4, 1 }, { "S32_LE", TAP_S32, 4, 2 },
	};
	int bad = 0, off = 0;
	tap_level l = { 0 };

	printf("what is read of a mix\n");
	for (size_t k = 0; k < sizeof F / sizeof *F; k++) {
		uint8_t b[16] = { 0 };
		int16_t out[4];

		for (int i = 0; i < 4; i++) memcpy(b + (size_t)i * F[k].bytes + F[k].low, &in[i], 2);
		tap_frames(F[k].f, b, out, 2, TAP_ONE);
		bad += memcmp(in, out, sizeof in) != 0 || tap_named(F[k].name) != F[k].f || tap_bytes(F[k].f) != 2 * F[k].bytes;
	}
	ck(!bad && tap_named("MU_LAW") == TAP_NONE && !tap_bytes(TAP_NONE), "each format comes as it was played", "%d of 4 do not", bad);
	/* 24 bits, turned down as softvol does it, in three bytes */
	for (int step = 128; step <= 255; step++)
		for (int s = -32000; s <= 32000; s += 1600) {
			const int32_t v = (int32_t)lrint(s * 256.0 * pow(10, -0.375 * (255 - step) / 20));
			const uint8_t b[6] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16) };
			int16_t out[2];

			tap_frames(TAP_S24_3, b, out, 1, tap_gain(step));
			if (abs(out[0] - s) > off) off = abs(out[0] - s);
		}
	ck(off <= 2, "a quiet DAC is recorded as loud as the speaker is", "%d off", off);
	ck(tap_gain(0) == TAP_ONE && tap_gain(255) == TAP_ONE && tap_gain(1) == TAP_MOST, "silence stays silence, and there is a most", "%u %u %u",
	   tap_gain(0), tap_gain(255), tap_gain(1));
	{
		const uint8_t loud[4] = { 0xff, 0x7f, 0x00, 0x80 };
		int16_t out[2];

		tap_frames(TAP_S16, loud, out, 1, 4 * TAP_ONE);
		ck(out[0] == INT16_MAX && out[1] == INT16_MIN, "too loud stops at the top", "%d %d", out[0], out[1]);
	}
	tap_level_turn(&l, 4 * TAP_ONE, 0);
	ck(l.is == 4 * TAP_ONE && tap_level_turn(&l, 2 * TAP_ONE, 50) == 2 * TAP_ONE, "volume up: taken off at once", "%u", l.is);
	for (int ms = 50; ms < TAP_RING_MS; ms += 50) bad += tap_level_turn(&l, 8 * TAP_ONE, 50) != 2 * TAP_ONE;
	ck(!bad && tap_level_turn(&l, 8 * TAP_ONE, 50) == 8 * TAP_ONE, "volume down: once the ring has none of the louder sound", "%u", l.is);
}

static void *reads(void *slow)
{
	long torn = 0, got = 0, wrong = 0;
	uint8_t *px = malloc(CAP_SLOT_BYTES);
	int16_t pcm[2 * 1024];
	uint64_t have = 0;
	int64_t at = 0, lost;
	cap_slot is;

	while (!atomic_load(&g_done)) {
		uint32_t n;

		if (cap_frame(g_mem.base, have, px, CAP_SLOT_BYTES, &is)) {
			const uint8_t v = (uint8_t)is.frame;

			have = is.frame;
			got++;
			for (size_t i = 0; i < cap_bytes(&is); i++)
				if (px[i] != v) { torn++; break; }
		}
		while ((n = cap_sound(g_mem.base, &at, pcm, 1024, &lost)) > 0)
			for (uint32_t i = 0; i < n; i++) wrong += pcm[2 * i] != (int16_t)(at - n + i);
		if (slow) nap(60);
	}
	ck(got > 5 && !torn && !wrong, slow ? "a slow reader: no torn picture, no sound out of place" : "a quick one: the same",
	   "%ld pictures, %ld torn, %ld wrong", got, torn, wrong);
	free(px);
	return NULL;
}

static void memory(void)
{
	pthread_t a, b;
	int16_t pcm[2 * 800];
	int64_t at = 0;
	cap_slot is = { .w = 640, .h = 480, .fmt = CAP_NV12, .aspect = 87381 };

	printf("the shared memory\n");
	if (!share_open(&g_mem, 48000)) { ck(false, "is there", "%s", strerror(errno)); return; }
	pthread_create(&a, NULL, reads, NULL);
	for (int i = 1; i <= 1500; i++) {
		uint8_t *to = share_begin(&g_mem, &is);

		if (i == 400) pthread_create(&b, NULL, reads, (void *)1);
		memset(to, (uint8_t)i, cap_bytes(&is));
		share_commit(&g_mem, at);
		for (int k = 0; k < 800; k++) pcm[2 * k] = pcm[2 * k + 1] = (int16_t)(at + k);
		share_sound(&g_mem, at, pcm, 800);
		at += 800;
		nap(1);
	}
	atomic_store(&g_done, true);
	pthread_join(a, NULL);
	pthread_join(b, NULL);
	{
		void *w = mmap(NULL, CAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, g_mem.ro, 0);

		ck(w == MAP_FAILED, "a reader cannot write it", "it can");
		if (w != MAP_FAILED) munmap(w, CAP_SIZE);
	}
	is.w = 1281;
	ck(!share_begin(&g_mem, &is), "a size it has no room for is none", "taken");
	{
		const cap_head *h = (const cap_head *)(const void *)g_mem.base;
		const int16_t *ring = (const int16_t *)(const void *)(g_mem.base + CAP_SOUND_AT);
		const int64_t end = h->sound_end;
		long loud = 0;

		pcm[0] = 77;
		share_sound(&g_mem, end + 300, pcm, 1);
		for (int i = 0; i < 300; i++) loud += ring[2 * ((end + i) % CAP_RING)] != 0;
		ck(!loud && ring[2 * ((end + 300) % CAP_RING)] == 77 && h->sound_end == end + 301, "a hole in the sound is silence", "%ld loud", loud);
		share_sound(&g_mem, end + 100, pcm, 1);
		ck(h->sound_end == end + 301 && ring[2 * ((end + 100) % CAP_RING)] == 0, "what is there already stays", "moved");
	}
	share_close(&g_mem);
}

/* ---- the program --------------------------------------------------------- */

static void program(void)
{
	cap_welcome w;
	const void *b, *b2;
	int r, r2, s, s2, st;
	int64_t t;
	seen v;
	pid_t pid = start("xrgb", "0", false), other;

	printf("the program\n");
	r = come(CAP_READER, 60, CAP_WHOLE);
	b = welcomed(r, &w);
	ck(b && w.ok && w.fps == 60 && w.size == CAP_WHOLE, "a reader is let in", "%d %u %u", r, w.fps, w.size);
	if (!b) { kill(pid, SIGKILL); waitpid(pid, NULL, 0); return; }
	ck(((const cap_head *)b)->frames > 0, "and what shows is there with its welcome", "no picture");
	v = look(b, 1300);
	ck(v.pictures > 0 && v.hidden == v.pictures && !v.marked && !v.loud, "hidden is the start: a card, and silence", "%d of %d hidden, %d marked, %d loud",
	   v.hidden, v.pictures, v.marked, v.loud);
	s = come(CAP_SCREEN, 0, 0);
	v = look(b, 100);
	ck(!v.marked, "a screen that has not said is hidden", "%d marked", v.marked);
	ck(says(s, CAP_CLEAR), "it says it may be seen, and is answered", "not");
	v = look(b, 2200);
	ck(v.marked == v.pictures && !v.hidden && v.marked > 2 && v.loud > 80000, "and it is seen and heard", "%d of %d, %d loud", v.marked, v.pictures, v.loud);
	ck(v.pictures < 20, "a picture that stands still is given once a second, no more", "%d in 2.2 s", v.pictures);
	/* Any picture, any sound made after the answer is a card, and silence */
	ck(says(s, CAP_HIDE), "it says it hides", "not");
	v = look(b, 700);
	ck(!v.marked && !v.loud, "from the answer on nothing of it comes", "%d marked, %d loud", v.marked, v.loud);
	says(s, CAP_CLEAR);
	s2 = come(CAP_SCREEN, 0, 0);
	says(s2, CAP_HIDE);
	v = look(b, 200);
	ck(!v.marked && !v.loud, "two screens: one that hides is enough", "%d marked, %d loud", v.marked, v.loud);
	close(s2);
	nap(60);
	v = look(b, 200);
	ck(!v.marked, "it goes, and what it drew may still be up: hidden", "%d marked", v.marked);
	says(s, CAP_CLEAR);
	v = look(b, 1200);
	ck(v.marked > 0 && v.marked == v.pictures, "until the other says so anew", "%d of %d", v.marked, v.pictures);
	/* Two words at once are answered twice, in their order */
	{
		const cap_say two[2] = { { CAP_HIDE }, { CAP_CLEAR } };
		cap_say one = { 0 }, other_one = { 0 };
		struct pollfd p = { s, POLLIN, 0 };

		send(s, &two[0], sizeof two[0], 0);
		send(s, &two[1], sizeof two[1], 0);
		if (poll(&p, 1, 1000) == 1) (void)!recv(s, &one, sizeof one, 0);
		if (poll(&p, 1, 1000) == 1) (void)!recv(s, &other_one, sizeof other_one, 0);
		ck(one.say == CAP_HIDE && other_one.say == CAP_CLEAR, "two words at once: two answers", "%u %u", one.say, other_one.say);
	}
	close(s);
	/* The programs' own side of it (src/capsay.h) */
	ck(capsay_take(knock(), "a program"), "a program joins as it does on a handheld", "not");
	v = look(b, 200);
	ck(!v.marked && capsay_on(), "hidden until it says", "%d marked", v.marked);
	ck(capsay_clear(), "it clears", "not");
	nap(60);
	v = look(b, 1200);
	ck(v.marked > 0 && v.marked == v.pictures, "and is seen", "%d of %d", v.marked, v.pictures);
	ck(capsay_hide(CAPSAY_WAIT_MS) == CAPSAY_HIDDEN, "it hides, and knows it is hidden", "not");
	v = look(b, 300);
	ck(!v.marked && !v.loud, "which it is", "%d marked, %d loud", v.marked, v.loud);
	capsay_clear();
	/* As portkeys does with the menu over a port */
	s2 = come(CAP_SCREEN, 0, 0);
	nap(60);
	close(s2);
	nap(60);
	v = look(b, 200);
	ck(!v.marked, "a menu that crashed over it hides", "%d marked", v.marked);
	capsay_again();
	nap(60);
	v = look(b, 1200);
	ck(v.marked > 0 && v.marked == v.pictures, "and it says so again with its picture back", "%d of %d", v.marked, v.pictures);
	capsay_close();
	nap(60);
	v = look(b, 1200);
	ck(!v.marked && v.pictures > 0 && !v.loud, "a screen that crashed hides", "%d marked, %d loud", v.marked, v.loud);
	/* Another reader, and what they ask for */
	r2 = come(CAP_READER, 15, CAP_HALF);
	b2 = welcomed(r2, &w);
	ck(b2 && w.fps == 60 && w.size == CAP_WHOLE, "a second reader: one size, the most pictures", "%u %u", w.fps, w.size);
	close(r);
	nap(60);
	{
		const cap_want want = { 20, CAP_HALF };
		cap_note n = { 0 };

		send(r2, &want, sizeof want, 0);
		t = now_ns();
		fcntl(r2, F_SETFL, O_NONBLOCK);
		while (n.what != CAP_CHANGED && now_ns() - t < 1000 * MS)
			if (recv(r2, &n, sizeof n, 0) != (ssize_t)sizeof n) nap(1);
		ck(n.what == CAP_CHANGED && n.fps == 20 && n.size == CAP_HALF, "and alone it gets what it wants", "%u: %u %u", n.what, n.fps, n.size);
		v = look(b2, 1200);
		ck(v.w == FAKE_W / 2, "half of each side", "%u wide", v.w);
	}
	other = start("nv12", "0", false);
	waitpid(other, &st, 0);
	ck(WIFEXITED(st) && WEXITSTATUS(st) == 1, "a second capture has no place", "%x", st);
	close(r2);
	t = now_ns();
	waitpid(pid, &st, 0);
	t = (now_ns() - t) / MS;
	ck(WIFEXITED(st) && !WEXITSTATUS(st) && t > 2500 && t < 4000, "no reader: it leaves in three seconds", "%x after %lld ms", st, (long long)t);
	ck(access(g_sock, F_OK) != 0, "and takes its door along", "still there");

	/* One that begins as the last one leaves waits for its place */
	pid = start("nv12", "0", false);
	r = come(CAP_READER, 30, CAP_WHOLE);
	welcomed(r, &w);
	other = start("nv12", "0", false);
	nap(50);
	kill(pid, SIGTERM);
	waitpid(pid, &st, 0);
	close(r);
	nap(400);
	r = come(CAP_READER, 30, CAP_WHOLE);
	ck(welcomed(r, &w) != NULL && waitpid(other, &st, WNOHANG) == 0, "one that begins as the last one leaves has its place", "not");
	close(r);
	kill(other, SIGTERM);
	waitpid(other, &st, 0);

	/* One that asked and was told that the door has a capture: that one does not
	 * leave under the reader that comes behind it */
	pid = start("nv12", "0", false);
	r = come(CAP_READER, 30, CAP_WHOLE);
	welcomed(r, &w);
	close(r);
	nap(2600);
	other = start("nv12", "0", false);
	nap(1000);
	r = come(CAP_READER, 30, CAP_WHOLE);
	ck(r >= 0 && welcomed(r, &w) != NULL, "a reader a moment behind a second capture: one is there, as the last one was to leave", "none");
	if (r >= 0) close(r);
	kill(pid, SIGTERM);
	kill(other, SIGTERM);
	waitpid(pid, &st, 0);
	waitpid(other, &st, 0);

	/* One that was killed leaves its door behind */
	pid = start("nv12", "9", true);
	r = come(CAP_READER, 30, CAP_WHOLE);
	welcomed(r, &w);
	kill(pid, SIGKILL);
	waitpid(pid, &st, 0);
	close(r);
	ck(access(g_sock, F_OK) == 0, "one that was killed leaves its door", "gone");
	pid = start("nv12", "9", true);
	nap(100);
	r = come(CAP_READER, 30, CAP_WHOLE);
	b = welcomed(r, &w);
	ck(b != NULL, "and the next has it", "not");
	if (b) {
		s = come(CAP_SCREEN, 0, 0);
		says(s, CAP_CLEAR);
		t = now_ns();
		v = look(b, 2500);
		ck(((const cap_head *)b)->sound_end > 48000 * 2 && !v.loud, "no codec: silence, and the clock goes on", "%lld", (long long)((const cap_head *)b)->sound_end);
		ck(fabs((double)(v.last - v.first) / 48000 - 2) < 0.6, "the pictures on it", "%.2f s", (double)(v.last - v.first) / 48000);
		{
			cap_note n;
			uint32_t fps = 0;

			fcntl(r, F_SETFL, O_NONBLOCK);
			while (recv(r, &n, sizeof n, 0) == (ssize_t)sizeof n)
				if (n.what == CAP_CHANGED) fps = n.fps;
			ck(fps == 15 || fps == 20, "a full GPU: fewer pictures, and the reader is told", "%u", fps);
		}
		kill(pid, SIGTERM);
		waitpid(pid, &st, 0);
		ck(WIFEXITED(st) && !WEXITSTATUS(st), "told to go, it goes", "%x", st);
		{
			cap_note n = { 0 };
			bool over = false;

			while (recv(r, &n, sizeof n, 0) == (ssize_t)sizeof n) over |= n.what == CAP_END;
			ck(over, "and says so", "not");
		}
	} else {
		kill(pid, SIGKILL);
		waitpid(pid, NULL, 0);
	}
}

/* It hangs in the middle of a picture, before it read the panel. A page with a
 * secret waited, and went up without it (src/private.h): awake again, it reads
 * that page, and gives it to nobody. With `other` a second screen is there,
 * which said before that it may be seen: its word does not count for that page */
static void hangs(const char *dir, bool other)
{
	const void *b;
	const cap_head *h;
	const uint8_t *px;
	cap_welcome w;
	char f[200], in[210];
	uint64_t frames;
	int r, s, s2 = -1, st, marked = 0, hidden = 0, new = 0;
	pid_t pid;

	printf(other ? "it hangs, and another screen may be seen\n" : "it hangs\n");
	snprintf(f, sizeof f, "%s/hang", dir);
	snprintf(in, sizeof in, "%s.in", f);
	unlink(f);
	unlink(in);
	setenv("ZYCAP_FAKE_HANG", f, 1);
	setenv("ZYCAP_FAKE_NOISE", "1", 1);
	pid = start("nv12", "0", false);
	unsetenv("ZYCAP_FAKE_HANG");
	unsetenv("ZYCAP_FAKE_NOISE");
	r = come(CAP_READER, 30, CAP_WHOLE);
	b = welcomed(r, &w);
	s = come(CAP_SCREEN, 0, 0);
	if (!b || !says(s, CAP_CLEAR)) {
		ck(false, "a reader is let in", "not");
		kill(pid, SIGKILL);
		waitpid(pid, NULL, 0);
		return;
	}
	if (other) {
		s2 = come(CAP_SCREEN, 0, 0);
		ck(says(s2, CAP_CLEAR), "the other says it may be seen", "not");
	}
	ck(look(b, 200).marked > 0, "it is seen", "not");
	fclose(fopen(f, "w"));
	for (int i = 0; i < 1000 && access(in, F_OK) != 0; i++) nap(2);
	ck(access(in, F_OK) == 0, "a look at the panel hangs", "not");
	h = b;
	frames = h->frames;
	{
		const cap_say hide = { CAP_HIDE };

		(void)!send(s, &hide, sizeof hide, 0);
	}
	close(s);
	unlink(f);
	nap(300);
	for (uint32_t i = 0; i < CAP_SLOTS; i++) {
		bool mark = true;

		if (h->slot[i].frame <= frames) continue;
		px = cap_pixels(b, i);
		for (int k = 0; k < 64; k++) mark &= px[k] == FAKE_MARK(k);
		marked += mark;
		hidden += (h->slot[i].flags & CAP_HIDDEN) != 0;
		new++;
	}
	ck(new > 0 && !marked, "awake again it gives no picture of what went up without it", "%d of %d", marked, new);
	/* The hide and the end of the connection were both in the queue behind that look */
	if (other) ck(new > 0 && hidden == new, "and what it gives is hidden, though the other may be seen", "%d of %d", hidden, new);
	if (s2 >= 0) close(s2);
	close(r);
	kill(pid, SIGTERM);
	waitpid(pid, &st, 0);
	unlink(in);
}

/* The sound goes to another card in the middle: a DAC plugged in, or pulled out */
static void moves(void)
{
	static int16_t pcm[2 * 4096];
	const void *b;
	cap_welcome w;
	int64_t at, lost, quiet = 0, run = 0, first, n_all = 0;
	double phase_off = 0;
	int r, s, st;
	pid_t pid;

	printf("the sound moves\n");
	setenv("ZYCAP_FAKE_MOVE", "1.5", 1);
	pid = start("nv12", "0", false);
	unsetenv("ZYCAP_FAKE_MOVE");
	r = come(CAP_READER, 30, CAP_WHOLE);
	b = welcomed(r, &w);
	s = come(CAP_SCREEN, 0, 0);
	if (!b || !says(s, CAP_CLEAR)) {
		ck(false, "a reader is let in", "not");
		kill(pid, SIGKILL);
		waitpid(pid, NULL, 0);
		return;
	}
	nap(200);
	at = first = ((const cap_head *)b)->sound_end;
	for (const int64_t until = now_ns() + 4000 * MS; now_ns() < until; nap(5)) {
		const uint32_t n = cap_sound(b, &at, pcm, 4096, &lost);

		for (uint32_t i = 0; i < n; i++, n_all++) {
			/* The tone crosses zero for a frame or two: longer is a hole */
			run = pcm[2 * i] ? 0 : run + 1;
			if (run > 8) quiet = quiet > run ? quiet : run;
		}
	}
	phase_off = fabs((double)(at - first) / 48000 - 4);
	ck(quiet < 48000 / 4, "a quarter of a second without it, at the most", "%lld frames", (long long)quiet);
	ck(n_all > 48000 * 3 && phase_off < 0.2, "and the clock goes on over it", "%.3f s off, %lld frames", phase_off, (long long)n_all);
	close(r);
	close(s);
	kill(pid, SIGTERM);
	waitpid(pid, &st, 0);
}

/* ---- a Bluetooth headset --------------------------------------------------- */

/* The daemon's file with time made here: pieces of `PIECE` frames at `rate`,
 * each taken as the one before has played, or up to `late` ms after that */
#define PIECE 640
typedef struct {
	struct heard *h;
	double  ppm;                      /* its clock against ours */
	int     late;
	double  hz;                       /* a tone; 0 for each frame's own number */
	int64_t t0, next;
	uint64_t n;                       /* pieces since t0 */
} sender;

static struct heard *heard_new(const char *path)
{
	const int fd = (unlink(path), open(path, O_RDWR | O_CREAT | O_EXCL, 0600));
	void *m = fd >= 0 && ftruncate(fd, HEARD_BYTES) == 0 ? mmap(NULL, HEARD_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;

	if (fd >= 0) close(fd);
	return m == MAP_FAILED ? NULL : m;
}

static int16_t sent(const sender *s, uint64_t i)
{
	return s->hz > 0 ? (int16_t)(12000 * sin(2 * 3.14159265358979 * s->hz * (double)i / s->h->rate)) : (int16_t)(i % 30000 + 1);
}

static void sends(sender *s, int64_t now)
{
	while (s->next <= now) {
		int16_t *ring = (int16_t *)(void *)((uint8_t *)s->h + HEARD_HEAD);

		for (uint64_t i = s->h->written; i < s->h->written + PIECE; i++)
			ring[2 * (i % HEARD_FRAMES)] = ring[2 * (i % HEARD_FRAMES) + 1] = sent(s, i);
		s->h->seq += 2;
		s->h->piece = s->h->written;
		s->h->piece_ns = s->next;
		s->h->written += PIECE;
		s->h->magic = HEARD_MAGIC;
		s->n++;
		s->next = s->t0 + (int64_t)((double)s->n * PIECE * 1e9 / s->h->rate / (1 + s->ppm / 1e6)) + rand() % (s->late * MS + 1);
	}
}

static void headsets(const char *dir)
{
	static int16_t got[2 * 4096];
	char path[200];
	headset e = { 0 };
	int64_t t = 7000 * MS, end;
	long wrong = 0, quiet = 0, heard = 0;
	int16_t was = 0;
	sender s = { .late = 8 };

	printf("a Bluetooth headset's sound\n");
	snprintf(path, sizeof path, "%s/heard", dir);
	ck(HEADSET_MAGIC == HEARD_MAGIC && HEADSET_FRAMES == HEARD_FRAMES && HEADSET_HEAD == HEARD_HEAD && !strcmp(HEADSET_PATH, HEARD_PATH) &&
	   sizeof(struct heard) <= HEARD_HEAD, "the daemon and the capture mean the same file", "not");
	memset(got, 0, sizeof got);
	unlink(path);
	headset_add(&e, path, got, 480, t, t);
	ck(!got[0], "none was ever connected: nothing", "%d", got[0]);
	if (!(s.h = heard_new(path))) return ck(false, "a file for it", "%s", strerror(errno));
	s.h->rate = 48000;
	t = s.t0 = s.next = t + 2000 * MS;
	/* A minute, looked at every 3 to 25 ms */
	for (const int64_t until = t + 60000 * MS; t < until;) {
		const unsigned n = 48 * (unsigned)(3 + rand() % 23);

		t += (int64_t)n * 1000000000 / 48000;
		sends(&s, t);
		memset(got, 0, sizeof got);
		headset_add(&e, path, got, n, t, t);
		for (unsigned i = 0; i < n; i++) {
			if (!got[2 * i]) { quiet++; continue; }
			wrong += got[2 * i] != was % 30000 + 1 || got[2 * i + 1] != got[2 * i];
			was = got[2 * i];
			heard++;
		}
	}
	ck(!wrong && quiet < 1920 && heard > 59 * 48000, "every frame, once and as it was, from its first on", "%ld wrong, %ld silent, %ld heard", wrong, quiet, heard);
	/* It stops: to its last frame, and not one of them again */
	quiet = 0;
	for (int k = 0; k < 100; k++) {
		t += 10 * MS;
		memset(got, 0, sizeof got);
		headset_add(&e, path, got, 480, t, t);
		for (int i = 0; i < 480; i++) {
			if (!got[2 * i]) { quiet++; continue; }
			wrong += got[2 * i] != was % 30000 + 1;
			was = got[2 * i];
		}
	}
	ck(!wrong && was == sent(&s, s.h->written - 1) && quiet > 40000, "it stops with its last frame, then silence", "%ld wrong, %d", wrong, was);
	s.t0 = s.next = t;
	s.n = 0;
	for (int k = 0; k < 100; k++) {
		t += 10 * MS;
		sends(&s, t);
		memset(got, 0, sizeof got);
		headset_add(&e, path, got, 480, t, t);
		for (int i = 0; i < 480; i++) {
			if (!got[2 * i]) continue;
			wrong += got[2 * i] != was % 30000 + 1;
			was = got[2 * i];
		}
	}
	ck(!wrong, "and goes on with the next one", "%ld wrong", wrong);
	/* On top of the menu's own sound on the codec, and never round the top */
	for (int i = 0; i < 960; i++) got[i] = 32000;
	t += 10 * MS;
	sends(&s, t);
	headset_add(&e, path, got, 480, t, t);
	ck(got[0] == INT16_MAX || got[0] > 32000, "on top of what the codec plays", "%d", got[0]);
	munmap(s.h, HEARD_BYTES);

	/* During a restart a new, empty file cannot stand for the old stream. */
	{
		const int fresh = (unlink(path), open(path, O_WRONLY | O_CREAT | O_EXCL, 0600));

		ck(fresh >= 0, "a new empty headset file", "%s", strerror(errno));
		if (fresh >= 0) close(fresh);
		memset(got, 0, sizeof got);
		t += 2000 * MS;
		headset_add(&e, path, got, 480, t, t);
		ck(!e.map && !e.on, "a short replacement drops the previous headset mapping", "mapping retained");
	}

	/* Bluetooth off and on: another daemon, another file. Its clock is 300
	 * parts in a million fast or slow, a hundred times a computer's */
	for (int k = 0; k < 4; k++) {
		const double most = 12000 * 2 * 3.14159265358979 * 440 / 48000 * 1.02 + 2;
		double off = 0;
		long clicks = 0, zero = 0;
		int64_t cross = 0, frames = 0;

		s = (sender){ .h = heard_new(path), .late = 8, .hz = 440, .ppm = k & 1 ? 300 : -300 };
		if (!s.h) return ck(false, "another file", "%s", strerror(errno));
		s.h->rate = k & 2 ? 44100 : 48000;
		s.t0 = s.next = t += 3000 * MS;
		was = 0;
		for (int i = 0; i < 12000; i++) {
			t += 10 * MS;
			sends(&s, t);
			memset(got, 0, sizeof got);
			headset_add(&e, path, got, 480, t, t);
			if (i < 10) { was = got[958]; continue; }
			for (int j = 0; j < 480; j++, frames++) {
				clicks += fabs((double)got[2 * j] - was) > most;
				zero = got[2 * j] ? 0 : zero + 1;
				if (zero == 4) clicks++;
				cross += was < 0 && got[2 * j] >= 0;
				was = got[2 * j];
			}
		}
		end = frames;
		off = (double)cross / ((double)end / 48000) - 440;
		ck(!clicks && fabs(off) < 1, k & 2 ? "one at 44100 Hz: the same"
		   : "two minutes on a clock of its own: no click, its own pitch", "%ld clicks, %.2f Hz off", clicks, off);
		munmap(s.h, HEARD_BYTES);
	}
	headset_close(&e);
	unlink(path);
}

/* The daemon's own code, at its own pace, until it is stopped */
static atomic_bool g_plays;
static char g_heard[200];

static void *daemon_plays(void *unused)
{
	static int16_t pcm[2 * PIECE];
	int64_t next = now_ns(), i = 0;

	while (atomic_load(&g_plays)) {
		for (int k = 0; k < PIECE; k++, i++) pcm[2 * k] = pcm[2 * k + 1] = (int16_t)(9000 * sin(2 * 3.14159265358979 * 440 * (double)i / 48000));
		heard_put(g_heard, &g_plays, pcm, PIECE, 2, 48000);
		next += PIECE * 1000000000ll / 48000;
		if (next > now_ns()) nanosleep(&(struct timespec){ 0, (long)(next - now_ns()) % 1000000000 }, NULL);
	}
	return NULL;
}

/* A game on a headset, and everything on it: the codec plays silence */
static void plays(const char *dir)
{
	const void *b;
	cap_welcome w;
	pthread_t by;
	int r, s, st;
	pid_t pid;
	seen is;

	printf("a game on a headset\n");
	snprintf(g_heard, sizeof g_heard, "%s/heard-game", dir);
	setenv("ZYCAP_FAKE_HEADSET", g_heard, 1);
	pid = start("nv12", "0", false);
	unsetenv("ZYCAP_FAKE_HEADSET");
	r = come(CAP_READER, 30, CAP_WHOLE);
	b = welcomed(r, &w);
	s = come(CAP_SCREEN, 0, 0);
	if (!b || !says(s, CAP_CLEAR)) {
		ck(false, "a reader is let in", "not");
		kill(pid, SIGKILL);
		waitpid(pid, NULL, 0);
		return;
	}
	is = look(b, 400);
	ck(!is.loud, "nothing plays yet: silence", "%d", is.loud);
	/* It is connected in the middle of the recording */
	atomic_store(&g_plays, true);
	pthread_create(&by, NULL, daemon_plays, NULL);
	nap(1200);
	is = look(b, 1000);
	ck(is.loud > 48000 * 8 / 10, "the recording has its sound", "%d frames of 48000", is.loud);
	ck(says(s, CAP_HIDE) && (nap(100), look(b, 400)).loud == 0, "none while the screen is hidden", "some");
	ck(says(s, CAP_CLEAR) && (nap(100), look(b, 1000)).loud > 48000 * 8 / 10, "and after that again", "not");
	atomic_store(&g_plays, false);
	pthread_join(by, NULL);
	nap(100);
	is = look(b, 400);
	ck(!is.loud, "it is switched off: silence", "%d", is.loud);
	close(r);
	close(s);
	kill(pid, SIGTERM);
	waitpid(pid, &st, 0);
	unlink(g_heard);
}

/* ---- what it says as it ends ---------------------------------------------- */

typedef struct { double s, read_s, given_s, apart, longest, busy, most; unsigned read, given; long cores; char end[160]; } cost;

/* The next line about what the pictures cost; how many lines came before it */
static int cost_line(FILE *log, cost *c)
{
	char line[300];

	*c = (cost){ 0 };
	for (int n = 0; fgets(line, sizeof line, log); n++)
		if (sscanf(line, "zycap: %lf s, %u pictures read and %u given (%lf and %lf a second), %lf ms from one to the next, %lf at most%159[^\n]",
		           &c->s, &c->read, &c->given, &c->read_s, &c->given_s, &c->apart, &c->longest, c->end) >= 7) {
			int at = 0;

			if (sscanf(c->end, "; %lf of %ld cores busy, %lf at most%n", &c->busy, &c->cores, &c->most, &at) == 3 && at)
				memmove(c->end, c->end + at, strlen(c->end + at) + 1);
			return n;
		}
	return -1;
}

/* The time between two pictures is the whole time shared among them; the cores
 * are said where the kernel counts them */
static bool cost_apart(const cost *c)
{
	return c->read > 1 && c->apart * (c->read - 1) / 1000 <= c->s + 0.1 && c->apart * (c->read + 6) / 1000 >= c->s - 0.35 && c->longest >= c->apart;
}

static bool cost_cores(const cost *c)
{
	uint64_t t;

	if (!busy_read(&t)) return !c->cores;
	return c->cores == sysconf(_SC_NPROCESSORS_ONLN) && c->busy >= 0 && c->most >= c->busy && c->most <= (double)c->cores * 1.1 + 0.1;
}

static void cores(void)
{
	uint64_t t = 0;
	char say[64];
	busy b;

	printf("how many cores were busy\n");
	ck(busy_ticks("cpu  100 20 30 5000 700 4 6 8 90 1\ncpu0 1 2 3", &t) && t == 168, "the kernel's count without idle and iowait", "%llu", (unsigned long long)t);
	ck(!busy_ticks("intr 1 2 3 4 5 6 7 8 9", &t) && !busy_ticks("", &t), "no such line: nothing counted", "%llu", (unsigned long long)t);
	busy_from(&b, 1000000000, 500);
	busy_add(&b, 2000000000, 650, 100);
	busy_add(&b, 3000000000, 1000, 100);
	busy_add(&b, 5000000000, 1200, 100);
	ck(fabs(b.most - 3.5) < 0.001, "the second with the most, whatever came after it", "%.2f", b.most);
	ck(fabs(busy_cores(b.last - b.first, b.at - b.from, 100) - 1.75) < 0.001, "and the mean of all", "%.2f", busy_cores(b.last - b.first, b.at - b.from, 100));
	b.on = false;
	ck(!*busy_say(&b, 6000000000, say, sizeof say), "not counted: not said", "\"%s\"", say);
}

static bool cost_adds(const cost *c)
{
	return c->s > 0 && fabs(c->read_s - c->read / c->s) < 2 && fabs(c->given_s - c->given / c->s) < 2 && !strcmp(c->end, FAKE_SPENT);
}

/* Two readers one after the other, the second one there as it is told to go */
static pid_t two_readers(FILE **log)
{
	cap_welcome w;
	int p[2], err, r, s;
	pid_t pid;

	if (pipe(p)) return -1;
	err = dup(2);
	dup2(p[1], 2);
	pid = start("nv12", "0", true);
	dup2(err, 2);
	close(err);
	close(p[1]);
	*log = fdopen(p[0], "r");
	s = come(CAP_SCREEN, 0, 0);
	says(s, CAP_CLEAR);
	for (int i = 0; i < 2; i++) {
		r = come(CAP_READER, 30, CAP_WHOLE);
		welcomed(r, &w);
		nap(i ? 700 : 1500);
		if (i) kill(pid, SIGTERM);
		else close(r);
		nap(300);
	}
	close(r);
	close(s);
	return pid;
}

static void costs(void)
{
	FILE *log;
	pid_t pid;
	cost a, b, c;
	int st;

	printf("what the pictures cost\n");
	pid = two_readers(&log);
	waitpid(pid, &st, 0);
	ck(cost_line(log, &a) >= 0 && cost_adds(&a), "one line as the last reader goes, with what the source counted", "%.1f s, %u read, %u given, \"%s\"", a.s, a.read, a.given, a.end);
	ck(a.read > 8 && a.given > 0 && a.given < a.read / 2, "pictures that stood still are read and not given", "%u read, %u given", a.read, a.given);
	ck(cost_line(log, &b) >= 0 && cost_adds(&b), "and one as it is told to go with a reader there", "%.1f s, %u read, %u given, \"%s\"", b.s, b.read, b.given, b.end);
	ck(b.s < a.s && b.read < a.read, "counted from its own first reader on", "%.1f s after %.1f, %u after %u", b.s, a.s, b.read, a.read);
	ck(cost_apart(&a) && cost_apart(&b), "how long from one picture to the next, and the longest", "%.1f ms and %.1f, %.1f and %.1f", a.apart, a.longest, b.apart, b.longest);
	ck(cost_cores(&a) && cost_cores(&b), "and the cores that were busy, where the kernel counts them", "%.1f of %ld, %.1f; %.1f of %ld, %.1f", a.busy, a.cores, a.most, b.busy, b.cores, b.most);
	ck(cost_line(log, &c) < 0, "and no other", "%.1f s", c.s);
	fclose(log);

	setenv("ZYCAP_FAKE_NOISE", "1", 1);
	pid = two_readers(&log);
	unsetenv("ZYCAP_FAKE_NOISE");
	waitpid(pid, &st, 0);
	ck(cost_line(log, &a) >= 0 && a.read > 8 && a.given == a.read, "each one new: each one given", "%u read, %u given", a.read, a.given);
	fclose(log);
}

int main(int argc, char **argv)
{
	if (argc != 3) return 2;
	g_zycap = argv[1];
	snprintf(g_sock, sizeof g_sock, "%s/s", argv[2]);
	signal(SIGPIPE, SIG_IGN);
	setvbuf(stdout, NULL, _IOLBF, 0);
	rates();
	cards(argv[2]);
	sounds();
	mixes();
	clocks();
	memory();
	hangs(argv[2], false);
	hangs(argv[2], true);
	program();
	cores();
	costs();
	headsets(argv[2]);
	plays(argv[2]);
	moves();
	printf(fails ? "%d FAILED\n" : "all ok\n", fails);
	return fails != 0;
}
