/* A tape's sound; see tapesound.h. The faults' numbers are the ones settled
 * by ear in the design's mockup, at its slider's 60 percent. */
#include "tapesound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Past the rewind's length: what an undo can still want back (rewind.h's
 * RW_UNDO_SECONDS), and a moment more */
#define SPARE_SECONDS 12.0
/* A core at 131 kHz (a Game Boy Advance's) is kept at half or a third */
#define KEEP_RATE 50000.0

typedef struct { uint64_t from; uint32_t n; } span;   /* a frame's, counted in pairs ever kept */

static struct {
	int16_t (*pcm)[2];
	size_t   cap;                /* pairs */
	uint64_t made, open;         /* pairs ever kept; where the frame now began */
	span    *at, *kept;          /* frames, a ring of `frames` */
	long     frames, now, first; /* now: the frame that runs, first: the oldest known */
	long     kept_now, kept_first;
	bool     has_kept;
	double   rate;               /* as kept */
	int      thin, thinned;      /* pairs made one, and how many are in `sum` */
	int32_t  sum[2];
	/* the head */
	long     hf;
	double   hs;
} S;

void ts_close(void)
{
	free(S.pcm);
	free(S.at);
	free(S.kept);
	memset(&S, 0, sizeof S);
}

bool ts_open(double seconds, double fps, double rate)
{
	ts_close();
	if (!(seconds > 0) || !(fps > 0) || !(rate > 0)) return false;
	S.thin = (int)ceil(rate / KEEP_RATE);
	S.rate = rate / S.thin;
	S.cap = (size_t)((seconds + SPARE_SECONDS) * S.rate);
	S.frames = (long)((seconds + SPARE_SECONDS) * fps) + 2;
	S.pcm = malloc(S.cap * sizeof *S.pcm);
	S.at = calloc((size_t)S.frames, sizeof *S.at);
	S.kept = calloc((size_t)S.frames, sizeof *S.kept);
	if (!S.pcm || !S.at || !S.kept) {
		ts_close();
		return false;
	}
	return true;
}

void ts_put(const int16_t *f, size_t n)
{
	size_t i;

	if (!S.pcm) return;
	if (S.thin == 1) {
		while (n) {
			const size_t to = (size_t)(S.made % S.cap), k = n < S.cap - to ? n : S.cap - to;

			memcpy(S.pcm + to, f, k * sizeof *S.pcm);
			S.made += k;
			f += 2 * k;
			n -= k;
		}
		return;
	}
	for (i = 0; i < n; i++) {
		S.sum[0] += f[2 * i];
		S.sum[1] += f[2 * i + 1];
		if (++S.thinned < S.thin) continue;
		S.pcm[S.made % S.cap][0] = (int16_t)(S.sum[0] / S.thin);
		S.pcm[S.made % S.cap][1] = (int16_t)(S.sum[1] / S.thin);
		S.made++;
		S.thinned = 0;
		S.sum[0] = S.sum[1] = 0;
	}
}

void ts_frame(void)
{
	span *s;

	if (!S.pcm) return;
	s = &S.at[S.now % S.frames];
	s->from = S.open;
	s->n = (uint32_t)(S.made - S.open);
	S.open = S.made;
	S.now++;
	if (S.now - S.first > S.frames) S.first = S.now - S.frames;
}

void ts_keep(void)
{
	if (!S.pcm) return;
	memcpy(S.kept, S.at, (size_t)S.frames * sizeof *S.at);
	S.kept_now = S.now;
	S.kept_first = S.first;
	S.has_kept = true;
}

void ts_land(long back)
{
	if (!S.pcm) return;
	S.now -= back < 0 ? 0 : back;
	if (S.now < S.first) S.now = S.first;
}

void ts_undo(void)
{
	if (!S.pcm || !S.has_kept) return;
	memcpy(S.at, S.kept, (size_t)S.frames * sizeof *S.at);
	S.now = S.kept_now;
	S.first = S.kept_first;
	S.has_kept = false;
	S.open = S.made;
}

/* The frame's samples, none once newer ones are in their place */
static uint32_t count(long f)
{
	const span *s;

	if (f < S.first || f >= S.now) return 0;
	s = &S.at[f % S.frames];
	return S.made - s->from > S.cap ? 0 : s->n;
}

void ts_cue(double back)
{
	double f = (double)S.now - (back < 0 ? 0 : back);

	if (f < (double)S.first) f = (double)S.first;
	S.hf = (long)floor(f);
	S.hs = (f - (double)S.hf) * count(S.hf);
}

double ts_behind(void)
{
	const uint32_t n = count(S.hf);

	return (double)(S.now - S.hf) - (n ? S.hs / n : 0.0);
}

double ts_frame_samples(void)
{
	double n = 0;
	long f, of = 0;

	for (f = S.now - 1; f >= S.first && of < 8; f--, of++) n += count(f);
	return of ? n / of : 0;
}

double ts_frames_of(double n)
{
	const double a = ts_frame_samples();

	return a > 0 ? n / a : 0;
}

void ts_last(int16_t (*out)[2], size_t n)
{
	long f = S.now - 1;
	uint32_t at = 0;

	while (n--) {
		while (!at && f >= S.first) at = count(f--);
		if (at) memcpy(out[n], S.pcm[(S.at[(f + 1) % S.frames].from + --at) % S.cap], sizeof *out);
		else out[n][0] = out[n][1] = 0;
	}
}

/* The head `by` samples on, over the frames; false at an end, where it stays */
static bool move(double by)
{
	S.hs += by;
	while (S.hs < 0) {
		if (S.hf <= S.first) { S.hf = S.first; S.hs = 0; return false; }
		S.hf--;
		S.hs += count(S.hf);
	}
	while (S.hf < S.now && S.hs >= count(S.hf)) {
		S.hs -= count(S.hf);
		S.hf++;
	}
	if (S.hf >= S.now) { S.hf = S.now; S.hs = 0; return false; }
	return true;
}

static void sample(float out[2])
{
	const uint64_t i = S.at[S.hf % S.frames].from + (uint64_t)S.hs;
	const int16_t *a = S.pcm[i % S.cap], *b = a;
	const float t = (float)(S.hs - floor(S.hs));

	if (S.hs + 1 < count(S.hf)) b = S.pcm[(i + 1) % S.cap];
	out[0] = a[0] + (b[0] - a[0]) * t;
	out[1] = a[1] + (b[1] - a[1]) * t;
}

/* Faster than its own speed a sample out is the mean of those it stands for,
 * which is the dulling that keeps them from folding back as noise */
void ts_play(int16_t *out, size_t n, double speed, double rate)
{
	const double step = S.pcm && rate > 0 ? speed * S.rate / rate : 0;
	const int taps = (int)ceil(fabs(step) - 1e-9) < 1 ? 1 : (int)ceil(fabs(step) - 1e-9);
	size_t i;

	for (i = 0; i < n; i++) {
		float l = 0, r = 0, s[2];
		int k;

		for (k = 0; step != 0 && k < taps; k++) {
			if (speed < 0 && !move(step / taps)) continue;
			if (S.hf >= S.now || S.hf < S.first || !count(S.hf)) {
				if (speed > 0 && !move(0)) continue;
			}
			sample(s);
			l += s[0];
			r += s[1];
			if (speed > 0) move(step / taps);
		}
		out[2 * i] = (int16_t)(l / taps);
		out[2 * i + 1] = (int16_t)(r / taps);
	}
}

/* ---- the faults ---- */

#define DELAY 4096          /* pairs, past the longest: 12 ms and its waver, at 96 kHz */
#define BLOCK 32            /* the pairs one set of filter figures serves */

typedef struct { float b0, b1, b2, a1, a2; } biquad;
typedef struct { float x1, x2, y1, y2; } mem;

static struct {
	ts_worn  to;
	unsigned slips;
	bool     on;
	uint32_t rnd;
	/* gains on their way to what is asked, and the dull filter's hertz */
	double hiss, buzz, wow, flutter, squeal, much, hz;
	double squeal_to, squeal_hz, squeal_wait;
	mem    dull[2], soft, sharp;
	float  last;
	float  line[DELAY][2];
	unsigned at;
	double pw, pf, pb, ps, pv;    /* phases, 0 to 1 */
	/* a gap in the sound: how deep, how long still, and its crackle */
	double gap, gap_to, gap_left, crack, crack_loud;
	double clunk;                 /* seconds into it; under 0 for none */
	float  clunk_p;
} F = { .clunk = -1, .hz = 20000 };

static float noise(void)
{
	F.rnd = F.rnd * 1664525u + 1013904223u;
	return (float)(int32_t)F.rnd / 2147483648.0f;
}
static double unit(void) { return noise() * .5 + .5; }

static void lowpass(biquad *q, double hz, double rate)
{
	const double w = 2 * M_PI * fmin(hz, rate * .45) / rate, a = sin(w), c = cos(w), d = 1 + a;

	q->b0 = q->b2 = (float)((1 - c) / 2 / d);
	q->b1 = (float)((1 - c) / d);
	q->a1 = (float)(-2 * c / d);
	q->a2 = (float)((1 - a) / d);
}

static float run(const biquad *q, mem *m, float x)
{
	const float y = q->b0 * x + q->b1 * m->x1 + q->b2 * m->x2 - q->a1 * m->y1 - q->a2 * m->y2;

	m->x2 = m->x1;
	m->x1 = x;
	m->y2 = m->y1;
	m->y1 = y;
	return y;
}

void ts_fault_reset(void)
{
	const uint32_t r = F.rnd;

	memset(&F, 0, sizeof F);
	F.rnd = r ? r : 1;
	F.clunk = -1;
	F.hz = 20000;
}

static void gap(double ms, double deep, double loud)
{
	F.gap_to = deep;
	F.gap_left = ms / 1000;
	F.crack = 0;
	F.crack_loud = loud;
}

void ts_wear(const ts_worn *w)
{
	if (!F.rnd) F.rnd = 1;
	F.to = *w;
	if (w->much > .02 && w->slips != F.slips) gap(70 + unit() * 60, .9, .5 * w->much);
	F.slips = w->slips;
	if (w->much > 0) F.on = true;
}

void ts_clunk(void) { F.clunk = 0; F.clunk_p = 0; }

bool ts_faulty(void) { return F.on || F.clunk >= 0; }

static float clunked(double rate)
{
	const double u = F.clunk / .11;
	float v;

	if (F.clunk < 0) return 0;
	F.clunk_p += (float)((120 - 60 * u) / rate);
	F.clunk_p -= floorf(F.clunk_p);
	v = (float)(((F.clunk_p < .5f ? 1 : -1) * .5 + noise() * .5) * .14 * (1 - u));
	F.clunk += 1 / rate;
	if (F.clunk >= .11) F.clunk = -1;
	return v;
}

/* The heads' changeover: a click with its tail, every other one louder, as
 * two heads are never quite alike */
static float buzzed(void)
{
	const double h = F.pb * 2, t = (h - floor(h)) / 60;

	return (float)((t < .0006 ? 1 : -.35 * exp(-t / .0012)) * (h >= 1 ? .65 : 1) * exp(-t / .003));
}

void ts_fault(int16_t *f, size_t n, double rate)
{
	biquad dull, soft, sharp;
	size_t i;

	lowpass(&soft, 7000, rate);
	lowpass(&sharp, 4500, rate);
	for (i = 0; i < n; i++) {
		const double a = F.to.much, w = F.to.worn;
		const double near = 1 - exp(-1 / (.05 * rate));
		float x[2], own, h, all;
		double d, back;
		unsigned p, q;
		float t;
		int c;

		if (i % BLOCK == 0) {
			const double hz = 20000 * pow((F.to.slow ? 1900 : 3600) / 20000.0, fmin(1, a));

			F.hz += (hz - F.hz) * (1 - exp(-BLOCK / (.05 * rate)));
			lowpass(&dull, F.hz, rate);
			/* the belt, now and then; and gaps where it is worn */
			F.squeal_wait -= BLOCK / rate;
			if (F.squeal_wait <= 0) {
				const bool on = F.to.back && w > .6 && unit() < .5;

				F.squeal_wait = on ? .16 + unit() * .26 : .5 + unit() * .9;
				F.squeal_hz = 1700 + unit() * 350;
				F.squeal_to = on ? .035 : 0;
			}
			if (!F.to.back || w <= .6) F.squeal_to = 0;
			if (a > .02 && F.gap_left <= 0 && unit() < w * w * 9 * BLOCK / rate)
				gap(15 + unit() * 45, .5 + .4 * w, (.15 + .35 * w) * a);
		}
		F.much += (a - F.much) * near;
		F.hiss += (a * (F.to.slow ? .09 : .11 + .1 * w) - F.hiss) * near;
		F.buzz += (a * (.05 + .3 * w) - F.buzz) * near;
		F.wow += (a * (F.to.slow ? .0035 : .0012) * (1 + w) - F.wow) * near;
		F.flutter += (a * (.00012 + .0003 * w) - F.flutter) * near;
		F.squeal += (F.squeal_to * a - F.squeal) * near;

		/* the game's sound through the tape: dull, and late by a time that
		 * wavers. The delay goes with the rest, so none is left after. */
		for (c = 0; c < 2; c++) x[c] = run(&dull, &F.dull[c], (float)f[2 * i + c] / 32768.0f);
		F.line[F.at % DELAY][0] = x[0];
		F.line[F.at % DELAY][1] = x[1];
		F.pw += 1.1 / rate; if (F.pw >= 1) F.pw -= 1;
		F.pf += 9.3 / rate; if (F.pf >= 1) F.pf -= 1;
		d = .012 * F.much + F.wow * sin(2 * M_PI * F.pw) + F.flutter * sin(2 * M_PI * F.pf);
		back = fmin(fmax(d, 0) * rate, DELAY - 2);
		p = F.at - (unsigned)back;
		q = p - 1;
		t = (float)(back - floor(back));
		for (c = 0; c < 2; c++) x[c] = F.line[p % DELAY][c] * (1 - t) + F.line[q % DELAY][c] * t;
		F.at++;

		/* a gap: down at once, up again a little slower */
		if (F.gap_left > 0) {
			F.gap += (F.gap_to - F.gap) * (1 - exp(-1 / (.002 * rate)));
			F.gap_left -= 1 / rate;
		} else F.gap += (0 - F.gap) * (1 - exp(-1 / (.006 * rate)));
		own = 0;
		if (F.crack_loud > 0) {
			if (unit() < .16) own = (float)(noise() * (1 - F.crack / .05) * F.crack_loud);
			F.crack += 1 / rate;
			if (F.crack >= .05) F.crack_loud = 0;
		}

		h = noise();
		all = run(&soft, &F.soft, (h - F.last * .6f) * .5f) * (float)F.hiss;
		F.last = h;
		F.pb += 30 / rate; if (F.pb >= 1) F.pb -= 1;
		own += run(&sharp, &F.sharp, buzzed()) * (float)F.buzz;
		if (F.squeal > .0002) {
			F.pv += 23 / rate; if (F.pv >= 1) F.pv -= 1;
			F.ps += (F.squeal_hz + 60 * sin(2 * M_PI * F.pv)) / rate;
			F.ps -= floor(F.ps);
			own += (float)(sin(2 * M_PI * F.ps) * F.squeal);
		}
		own += clunked(rate);
		for (c = 0; c < 2; c++) {
			const float v = ((x[c] + all) * (float)(1 - F.gap) + own) * 32767.0f;

			f[2 * i + c] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
		}
	}
	/* Gone: the sound goes by untouched again */
	if (F.to.much <= 0 && F.much < .0005 && F.hz > 19000 && F.clunk < 0) {
		const unsigned s = F.slips;

		ts_fault_reset();
		F.slips = s;
	}
}
