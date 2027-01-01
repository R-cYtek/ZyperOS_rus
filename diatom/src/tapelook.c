/* A rewind's picture; see tapelook.h. The numbers are for a picture of 320 x
 * 240, the size its look was settled at. */
#include "tapelook.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tapefont.h"
#include "tapewords.h"

/* Rows of the dark gap between two pictures, 45 of 525 lines */
#define GAP 21
#define NOISE 8192
/* A letter is 5 x 7 dots of 2 x 2, 12 to the next */
#define LETTER 12

static struct {
	uint32_t *raw, *out;
	float    *text;
	size_t    cap;
	uint8_t   noise[NOISE];            /* 0 to 255 */
	bool      noisy;
	uint32_t  rnd;
	/* The vertical hold as it slips */
	bool   slip, roll;
	double from, lasts, by, at[10], next;
	unsigned slips;
} T;

static double unit(void)
{
	T.rnd = T.rnd * 1664525u + 1013904223u;
	return (double)(T.rnd >> 8) / 16777216.0;
}

static double hash(int a, int b)
{
	uint32_t h = ((uint32_t)a * 374761393u + (uint32_t)b * 668265263u) * 1274126177u;

	return (double)(h ^ (h >> 13)) / 4294967296.0;
}

static double mod(double a, double n)
{
	a = fmod(a, n);
	return a < 0.0 ? a + n : a;
}

static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double ease(double x) { x = clamp(x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }

double tape_speed(uint64_t ms)
{
	const double t = (double)ms;

	return 1.5 + 2.5 * ease((t - 1000.0) / 2000.0) + 2.0 * ease((t - 3000.0) / 2500.0);
}

double tape_worn(double speed) { return clamp((speed - 2.5) / 3.5, 0.0, 1.0); }

void tape_begin(void)
{
	T.slip = false;
	T.next = 0.0;
	if (!T.rnd) T.rnd = 1;
}

unsigned tape_slips(void) { return T.slips; }

/* How far down the picture has slipped at `t` seconds, in rows. A roll is not
 * even: it catches, slips on by uneven steps, and now and then falls back. */
static double hold_at(double t, double worn, int h)
{
	double u, f;
	int i;

	if (worn < 0.12) { T.slip = false; T.next = t + 0.35; return 0.0; }
	if (T.next == 0.0) T.next = t;
	if (!T.slip && t >= T.next) {
		const double dir = unit() < 0.5 ? -1.0 : 1.0;

		T.slip = true;
		T.slips++;
		T.from = t;
		T.roll = unit() >= 0.5;
		if (T.roll) {
			T.lasts = 0.95 - 0.2 * worn;
			T.by = dir;
			T.at[0] = 0.0;
			for (i = 1; i < 10; i++)
				T.at[i] = T.at[i - 1] + (i > 1 && unit() < 0.2 ? -0.35 : 0.35 + unit() * 1.5);
			for (i = 0; i < 10; i++) T.at[i] /= T.at[9] > 0.0 && i < 9 ? T.at[9] : 1.0;
			T.at[9] = 1.0;
		} else {
			T.lasts = 0.1 + unit() * 0.12;
			T.by = dir * (50.0 + unit() * 110.0) * h / 240.0;
		}
	}
	if (!T.slip) return 0.0;
	u = (t - T.from) / T.lasts;
	if (u >= 1.0 || u < 0.0) {
		T.slip = false;
		T.next = t + (1.5 - 0.8 * worn) * (0.6 + unit() * 0.8);
		return 0.0;
	}
	if (!T.roll) return T.by;
	i = (int)(u * 9.0);
	if (i > 8) i = 8;
	f = fmin(1.0, (u * 9.0 - i) * 1.7);
	return T.by * (h + GAP) * (T.at[i] + (T.at[i + 1] - T.at[i]) * f);
}

/* A line is letters of tapefont.h, a drawn one (tapewords.h), or both */
typedef struct {
	const char *s;
	int n;
	const tape_word *m;
} run;
#define RUNS 3

/* The drawn line for `t`, the same words in English: all of it, but for a
 * number at its end ("TRY 3") or the keys at its start ("SELECT+L2 TO GO
 * BACK"). `with` is the other line of the two, whose words go with it. */
static int runs_of(const char *t, const char *with, int line, bool plain, run *r)
{
	const size_t n = strlen(t);
	const char *sp;
	const tape_word *m;
	char both[64];

	r[0] = (run){ t, (int)n, NULL };
	if (!n || !tapewords_on()) return 1;
	if (with && *with && (size_t)snprintf(both, sizeof both, "%s\n%s", line ? with : t, line ? t : with) < sizeof both &&
	    (m = tapewords_find(both, strlen(both), line, plain))) {
		r[0].m = m;
		return 1;
	}
	if ((m = tapewords_find(t, n, 0, plain))) {
		r[0].m = m;
		return 1;
	}
	if ((sp = strrchr(t, ' ')) && isdigit((unsigned char)sp[1]) && (m = tapewords_find(t, (size_t)(sp - t), 0, plain))) {
		r[0].m = m;
		r[1] = (run){ sp, (int)strlen(sp), NULL };
		return 2;
	}
	if (!strncmp(t, "SELECT+", 7) && (sp = strchr(t, ' ')) && (m = tapewords_find(sp + 1, strlen(sp + 1), 0, plain))) {
		r[0].n = (int)(sp + 1 - t);
		r[1] = (run){ sp + 1, (int)strlen(sp + 1), m };
		return 2;
	}
	return 1;
}

/* How wide a drawn line is with its capitals `cap` high */
static int drawn_w(const tape_word *m, double cap) { return (int)ceil(m->w * cap / m->cap_h); }

static int runs_w(const run *r, int n, int s, double cap)
{
	int i, w = 0;

	for (i = 0; i < n; i++) w += r[i].m ? drawn_w(r[i].m, cap) : r[i].n * LETTER * s;
	return w;
}

/* A drawn line put in `to` at a size of its own, each dot the mean of what it
 * covers, its capitals' top at `y` */
static void put_drawn(float *to, int W, int H, const tape_word *m, int left, int y, double cap)
{
	const double z = (double)m->cap_h / cap;
	const int w = drawn_w(m, cap), top = y - (int)lround(m->cap_y / z), h = (int)ceil(m->h / z);
	int i, j;

	for (j = 0; j < h; j++) {
		const double b0 = j * z, b1 = fmin(m->h, (j + 1) * z);

		if (top + j < 0 || top + j >= H) continue;
		for (i = 0; i < w; i++) {
			const double a0 = i * z, a1 = fmin(m->w, (i + 1) * z);
			double sum = 0.0;
			int u, v;

			if (left + i < 0 || left + i >= W || a1 <= a0 || b1 <= b0) continue;
			for (v = (int)b0; v < m->h && v < b1; v++)
				for (u = (int)a0; u < m->w && u < a1; u++)
					sum += m->px[v * m->w + u] * (fmin(a1, u + 1) - fmax(a0, u)) * (fmin(b1, v + 1) - fmax(b0, v));
			to[(top + j) * W + left + i] = fmaxf(to[(top + j) * W + left + i], (float)(sum / ((a1 - a0) * (b1 - b0) * 255.0)));
		}
	}
}

/* A recap has at most 24 letters on a line (last_time, tape_name).
 * A six-dot advance and seven rows match the native 12 x 14 cell.
 * Only a bitmap line that would run off the picture needs a mask.
 * put_drawn then averages its dots exactly as for a translation. */
#define RECAP_CHARS 24
#define DOTS_PER_LETTER (6 * 7)
static void recap_mask(run *r, tape_word *m, uint8_t *alpha)
{
	const int width = r->n * 6;

	for (int y = 0; y < 7; y++)
		for (int i = 0; i < r->n; i++) {
			const unsigned bits = FONT[r->s[i] & 127][y];

			for (int x = 0; x < 6; x++)
				alpha[y * width + 6 * i + x] = x < 5 && (bits & (16u >> x)) ? 255 : 0;
		}
	*m = (tape_word){ width, 7, 0, 7, alpha };
	r->m = m;
}

/* ---- the recorder's words ----
 *
 * Never crisp: a tape holds little detail across, so each line of them is
 * smeared sideways, its red and blue lie a little to each side, a faint ghost
 * follows and there is grain. A dark edge around them, and the bright
 * parts of the picture behind them dimmed, keep them readable on a white
 * game (a Game Boy's); a dark picture is left as it is. Put in the picture before the lines, which
 * bend them with it. */
static void words(run *r, int n, bool right, int y, int s, int w, int h, uint64_t ms, double gone, bool recap)
{
	const int tick = (int)(ms / 50), shake = (int)(ms / 70);
	const int f = T.noise[shake & (NOISE - 1)];
	const float a = (f < 31 ? 0.45f : 0.8f + 0.2f * (float)f / 255.0f) * (float)(1.0 - clamp(gone, 0.0, 1.0));
	int i, j, q, u, v, x, yy, ch, drawn = 0, wide, left, at;
	double cap = 14.0 * s;

	/* In Last Time On the search bar can pull a row 20 pixels to the
	 * left (k=.7, worn=0). Leave room for the color split, outline,
	 * shake and trailing ghost too. Use the picture after its own upscale. */
	const int start = recap ? 28 : 14, end = recap ? 18 : 14;
	const int room = w - start - end;
	uint8_t alpha[RECAP_CHARS * DOTS_PER_LETTER];
	tape_word masks[RUNS];

	if (recap && runs_w(r, n, s, cap) > room) {
		int used = 0;

		for (i = 0; i < n; i++) {
			if (r[i].m || !r[i].n) continue;
			if (r[i].n > RECAP_CHARS - used) return;
			recap_mask(&r[i], &masks[i], alpha + used * DOTS_PER_LETTER);
			used += r[i].n;
		}
	}
	for (i = 0; i < n; i++) drawn += r[i].m != NULL;
	while (drawn && cap > (recap ? .5 : 7.0) && runs_w(r, n, s, cap) > room) cap -= .5;
	wide = runs_w(r, n, s, cap);
	if (recap && wide > room) return;
	left = right ? w - end - wide + (drawn || recap ? 0 : 2 * s) : start;

	/* Below the native cell height the normal five-pixel blur spans
	 * adjacent letters. Keep a sharper center while retaining tape grain,
	 * the dark outline and the moving color fringe. */
	const bool narrow = recap && cap < 12;
	const int over = drawn ? 7 * s : 0;
	const int x1 = left + wide, X0 = left - 8 < 8 ? 8 : left - 8;
	const int X1 = x1 + 10 > w - 8 ? w - 8 : x1 + 10, Y0 = y - 3 - over, Y1 = y + 14 * s + 3 + over;

	if (a < .01f || Y0 < 1 || Y1 >= h - 1 || X1 <= X0) return;
	for (yy = Y0 - 2 < 0 ? 0 : Y0 - 2; yy <= Y1 + 1 && yy < h; yy++) memset(T.text + (size_t)yy * (size_t)w, 0, (size_t)w * sizeof *T.text);
	for (at = left; n > 0; n--, r++) {
		if (r->m) {
			put_drawn(T.text, w, h, r->m, at, y, cap);
			at += drawn_w(r->m, cap);
			continue;
		}
		for (i = 0; i < r->n; i++)
			for (j = 0; j < 7; j++)
				for (q = 0; q < 5; q++) {
					if (!((FONT[r->s[i] & 127][j] >> (4 - q)) & 1)) continue;
					for (v = 0; v < 2 * s; v++)
						for (u = 0; u < 2 * s; u++) {
							x = at + (i * LETTER + q * 2) * s + u;
							if (x >= 0 && x < w) T.text[(y + j * 2 * s + v) * w + x] = 1.0f;
						}
				}
		at += r->n * LETTER * s;
	}
	for (yy = Y0; yy < Y1; yy++) {
		const float *r = T.text + (size_t)yy * (size_t)w, *up = r - w, *dn = r + w;
		const float *up2 = yy >= 2 ? up - w : up, *dn2 = yy + 2 < h ? dn + w : dn;
		const int g = T.noise[(yy * 31 + tick * 197) & (NOISE - 1)], sh = g < 26 ? -1 : g > 229 ? 1 : 0;

#define SOFT(X) (r[(X) - 2] * .1f + r[(X) - 1] * .18f + r[X] * .22f + r[(X) + 1] * .18f + r[(X) + 2] * .1f + (up[X] + dn[X]) * .11f)
		for (x = X0; x < X1; x++) {
			const int X = x + sh;
			const float edge = X >= 6 && X < w - 6 ? SOFT(X - 3) + SOFT(X - 1) + SOFT(X + 1) + SOFT(X + 3) + (up2[X] + dn2[X] + up2[X - 2] + dn2[X + 2]) * .3f : SOFT(X);
			const float dark = 1.0f - fminf(.85f, edge * .9f) * a;
			const float one = narrow ? r[x] * 1.1f + SOFT(X) * .12f :
			                  SOFT(X) * .95f + (X >= 10 ? SOFT(X - 6) * .2f : 0.0f);
			const float grain = (.76f + .24f * (float)T.noise[((x >> 1) + yy * 131 + tick * 613) & (NOISE - 1)] / 255.0f) * a;
			uint32_t c = T.raw[yy * w + x], o = 0;
			const float lum = (float)((c >> 16 & 255) + 2 * (c >> 8 & 255) + (c & 255)) / 1020.0f;
			const int in = (x - X0 < X1 - 1 - x ? x - X0 : X1 - 1 - x), down = (yy - Y0 < Y1 - 1 - yy ? yy - Y0 : Y1 - 1 - yy);
			const float shade = 1.0f - .72f * lum * lum * fminf(1.0f, (float)(in + 1) / 7.0f) * fminf(1.0f, (float)(down + 1) / 4.0f) * a;

			for (ch = 0; ch < 3; ch++) {
				const float k = fminf(.96f, SOFT(X + (ch - 1) * 2) * (narrow ? .25f : .7f) + one) * grain;

				o |= (uint32_t)((float)((c >> (ch * 8)) & 255) * dark * shade * (1.0f - k) + (ch ? 238.0f : 250.0f) * k) << (ch * 8);
			}
			T.raw[yy * w + x] = o;
		}
#undef SOFT
	}
}

static int plain_width(const tape_word *const *m, int n, double cap, int space)
{
	int wide = 0;

	for (int i = 0; i < n; i++) wide += m[i] ? drawn_w(m[i], cap) : space;
	return wide;
}

/* A recap that does not fit on one line can break before the footer.
 * Keep the title and the skip instruction whole, with the same edge. */
static void recap_row(const tape_word *const *m, int n, int s, int w, int y)
{
	double cap = 10.0 * s;
	int wide, space, x;

	for (;;) {
		space = (int)ceil(cap * .4);
		wide = plain_width(m, n, cap, space);
		if (wide <= w - 20) break;
		if (cap <= .5) return;
		cap -= .5;
	}
	x = w - 10 - wide;
	for (int i = 0; i < n; i++) {
		if (m[i]) put_drawn(T.text, w, 52 * s, m[i], x, y, cap);
		x += m[i] ? drawn_w(m[i], cap) : space;
	}
}

/* The same words with VHS Effect off, white with a dark edge. */
static void plainly(const tape_look *l, int s, int w, int h)
{
	const char *part[3] = { l->gone < .5 ? l->top : NULL, l->gone < .5 ? l->under : NULL, l->foot_gone < .5 ? l->foot : NULL };
	const tape_word *m[48];
	int n = 0, i, k, x, y, wide = 0, separator = -1, bottom = 32 * s;
	double cap = 10.0 * s;
	const int space = 4 * s;

	for (i = 0; i < 3; i++) {
		run r[RUNS];
		int got, had = n;

		if (!part[i] || !*part[i]) continue;
		/* The second line of two that are one */
		got = runs_of(part[i], i == 0 ? l->under : i == 1 ? l->top : NULL, i == 1, true, r);
		if (i == 2 && n && n < 48) separator = n;
		if (n && n < 48) m[n++] = i == 2 ? tapewords_find("|", 1, 0, true) : NULL;
		for (k = 0; k < got; k++) {
			int c;

			if (r[k].m) {
				if (n < 48) m[n++] = r[k].m;
				continue;
			}
			/* What has no drawing (an arrow) is left out */
			for (c = 0; c < r[k].n && n < 48; c++) {
				const tape_word *one = tapewords_find(r[k].s + c, 1, 0, true);

				if (one || r[k].s[c] == ' ') m[n++] = one;
			}
		}
		if (n == had + 1 && had) n = had;
	}
	if (!n || h < 40 * s) return;
	if (l->recap) {
		bottom = 52 * s;
		if (h <= bottom) return;
		memset(T.text, 0, (size_t)w * (size_t)(bottom + 1) * sizeof *T.text);
		if (separator > 0 && separator + 1 < n && plain_width(m, n, 7.0 * s, 3 * s) > w - 20) {
			recap_row(m, separator, s, w, 12 * s);
			recap_row(m + separator + 1, n - separator - 1, s, w, 32 * s);
		} else {
			recap_row(m, n, s, w, 12 * s);
		}
	} else {
		for (;; cap -= .5) {
			wide = plain_width(m, n, cap, space);
			if (wide <= w - 20 || cap <= 6.0) break;
		}
		memset(T.text, 0, (size_t)w * (size_t)(34 * s) * sizeof *T.text);
		for (x = w - 10 - wide, i = 0; i < n; i++) {
			if (m[i]) put_drawn(T.text, w, bottom, m[i], x, 12 * s, cap);
			x += m[i] ? drawn_w(m[i], cap) : space;
		}
	}
	for (y = 1; y < bottom; y++)
		for (x = 1; x < w - 1; x++) {
			const float *t = T.text + (size_t)y * (size_t)w + x, one = fminf(1.0f, *t);
			const float edge = fminf(1.0f, t[-1] + t[1] + t[-w] + t[w] + t[-w - 1] + t[w + 1] + t[-w + 1] + t[w - 1] + one);
			uint32_t c = T.raw[y * w + x], o = 0;

			if (edge <= 0.0f) continue;
			for (i = 0; i < 24; i += 8)
				o |= (uint32_t)((float)((c >> i) & 255) * (1.0f - .8f * edge) * (1.0f - one) + 240.0f * one) << i;
			T.raw[y * w + x] = o;
		}
}

/* ---- the tape ---- */

static void lines(int w, int h, const tape_look *l, double sec)
{
	const double k = l->k, worn = l->worn, wk = worn * k, t = l->forward ? -sec : sec;
	const int tick = (int)floor(sec * 30.0), H2 = h + GAP, foot = 9 + (int)lrint(13.0 * worn);
	const double bend = 56.0 * worn, dim = 1.0 - .14 * wk;
	const int split = (int)lrint((2.0 + 3.0 * worn) * k), drain = (int)(256.0 * fmin(1.0, .3 * k + .6 * wk));
	const double bar[4][3] = {
		{ mod(-t * 150.0, h + 60) - 30.0, 13.0, 1.0 },
		{ mod(-t * 95.0 + 140.0, h + 60) - 30.0, 8.0, .8 },
		{ mod(-t * 210.0 + 70.0, h + 60) - 30.0, 6.0 + 9.0 * worn, worn },
		{ mod(-t * 125.0 + 215.0, h + 60) - 30.0, 5.0 + 8.0 * worn, worn * .9 },
	};
	const double slipped = hold_at(sec, worn, h);
	const int vy = (int)lrint(slipped + (hash(tick, 9) - .5) * 3.0 * wk);
	const int tears = (int)lrint(5.0 * worn), drops = (int)lrint(7.0 * wk);
	int x, y, i;

	for (y = 0; y < h; y++) {
		const int sy = (int)mod(y + vy, H2);
		const bool gap = sy >= h;
		const uint32_t *src = T.raw + (size_t)(gap ? 0 : sy) * (size_t)w;
		uint32_t *dst = T.out + (size_t)y * (size_t)w;
		double m = 0.0, d, near = 0.0, speck = 0.0;
		int dx, light, ragged = 0, sp;

		for (i = 0; i < 4; i++) m = fmax(m, bar[i][2] - (bar[i][2] > 0.0 ? fabs(y - bar[i][0]) / bar[i][1] * bar[i][2] : 0.0));
		d = sin(y * .045 + t * 7.0) * (1.6 + 4.5 * worn) + sin(y * .11 - t * 11.0) * 3.0 * worn + sin(y * .4 + t * 31.0) * .5 +
		    m * (10.0 + hash(y >> 1, tick) * (16.0 + 14.0 * worn));
		if (!gap && sy > h - foot) d += (sy - h + foot) * 3.2;
		if (sy < bend) { const double q = 1.0 - sy / bend; d += q * q * 34.0 * worn * sin(sy * .13 + t * 9.0); }
		/* Beside the gap the lines have not settled: thrown about, more the
		 * nearer they are, and the gap's edges are ragged */
		if (T.slip) near = fmax(0.0, 1.0 - (gap ? 0.0 : fmin(sy, h - 1 - sy)) / 16.0);
		if (near > 0.0) d += near * near * (hash(y, tick) - .35) * 70.0;
		for (i = 0; i < tears; i++) {
			const double a = hash(i + 120, tick >> 1) * h;

			if (y >= a && y < a + 2.0 + hash(i + 160, tick >> 1) * 7.0) d += (hash(i + 200, tick >> 1) - .5) * 50.0 * worn;
		}
		dx = (int)lrint(d * k);
		if (near > .2 || gap) speck = gap ? fmax(0.0, 1.0 - fmin(sy - h, H2 - 1 - sy) / 5.0) * .3 : near * near * .3;
		if (m > .25) speck = fmax(speck, m * .3 * k);
		if (worn > 0.0 && !gap && sy > h - foot * .55) speck = fmax(speck, .35 * wk);
		sp = (int)(speck * 256.0);
		light = (int)(256.0 * ((y & 1) ? 1.0 - .2 * k : 1.0) * dim);

		for (x = 0; x < w; x++) {
			const int nz = T.noise[((x >> 2) + y * 83 + tick * 977) & (NOISE - 1)];
			int r, g, b;

			if (near > 0.0 && !(x & 15)) ragged = (int)(hash(x >> 4, tick + 7) * 6.0 * near);
			if (gap || (near > 0.0 && (sy < ragged || sy >= h - ragged))) {
				r = g = 8 + (nz * 26 >> 8);
				b = r + 4;
				if (nz < 5) r = g = b = 110;
			} else {
				const int p = x + dx, lo = p - split, hi = p + split;
				int even;

				r = (int)(src[hi < 0 ? 0 : hi >= w ? w - 1 : hi] >> 16) & 255;
				g = (int)(src[p < 0 ? 0 : p >= w ? w - 1 : p] >> 8) & 255;
				b = (int)src[lo < 0 ? 0 : lo >= w ? w - 1 : lo] & 255;
				even = (r + 2 * g + b) >> 2;
				r += ((even - r) * drain) >> 8;
				g += ((even - g) * drain) >> 8;
				b += ((even - b) * drain) >> 8;
			}
			if (nz < sp) r = g = b = 225;
			dst[x] = (uint32_t)((r * light) >> 8) << 16 | (uint32_t)((g * light) >> 8) << 8 | (uint32_t)((b * light) >> 8);
		}
	}
	/* White dropouts: the tape's signal lost for a moment, fading along it */
	for (i = 0; i < drops; i++) {
		const int at = (int)(hash(i, tick) * h), from = (int)(hash(i + 40, tick) * w), n = 14 + (int)(hash(i + 80, tick) * 60.0);

		for (x = from; x < from + n && x < w; x++) {
			uint32_t *p = &T.out[at * w + x], c = *p, o = 0;
			const int f = 256 - (x - from) * 256 / n;
			int ch;

			for (ch = 0; ch < 24; ch += 8) {
				const int v = (int)(c >> ch) & 255;

				o |= (uint32_t)(v + (((240 - v) * f) >> 8)) << ch;
			}
			*p = o;
		}
	}
}

/* Slow motion, as the recorders' own manuals tell of it: a noise bar until the
 * tracking settles (Hitachi), and a picture that shakes up and down (Sharp).
 * The bar drifts off the bottom within two seconds. */
static void slowed(int w, int h, const tape_look *l, uint64_t ms)
{
	static const int shakes[8] = { 0, 1, 0, -1, 0, 1, 1, 0 };
	const double t = (double)l->slow_ms, past = l->still ? clamp((t - l->still) / 400.0, 0.0, 1.0) : 0.0;
	const double k = l->k * (1.0 - clamp(l->still ? past : l->gone, 0.0, 1.0));
	const int tick = (int)(ms % 3600000u / 33), vy = k < .05 ? 0 : shakes[(tick >> 1) & 7];
	const double by = l->still ? h * l->still_y + pow(fmin(1.0, t / l->still), 1.6) * h * (1.15 - l->still_y)
	                           : h * .45 + pow(fmin(1.0, t / 1700.0), 1.6) * h * .75;
	/* A still picture's colors come back together as its noise goes */
	const int slip = l->still ? (int)(256.0 * (1.0 - past)) : 256;
	int x, y;

	for (y = 0; y < h; y++) {
		const int sy = y + vy < 0 ? 0 : y + vy >= h ? h - 1 : y + vy;
		const double m = fmax(0.0, 1.0 - fabs(y - by) / 11.0) * k, foot = y > h - 4 ? .5 * k : 0.0;
		const int dx = (int)lrint(m * (6.0 + hash(y >> 1, tick) * 22.0) + foot * 8.0);
		const int light = (int)(256.0 * ((y & 1) ? 1.0 - .14 * k : 1.0)), drain = (int)(256.0 * (.16 * k + .5 * m));
		const int sp = (int)((m * .45 + foot * .4) * 256.0);
		const uint32_t *src = T.raw + (size_t)sy * (size_t)w;
		uint32_t *dst = T.out + (size_t)y * (size_t)w;

		for (x = 0; x < w; x++) {
			const int p = x + dx < w ? x + dx : w - 1, hi = p + 1 < w ? p + 1 : p, lo = p ? p - 1 : 0;
			const int r0 = (int)(src[p] >> 16) & 255, b0 = (int)src[p] & 255;
			int r = r0 + ((((int)(src[hi] >> 16) & 255) - r0) * slip) / 256, g = (int)(src[p] >> 8) & 255;
			int b = b0 + ((((int)src[lo] & 255) - b0) * slip) / 256;
			const int even = (r + 2 * g + b) >> 2;

			r += ((even - r) * drain) >> 8;
			g += ((even - g) * drain) >> 8;
			b += ((even - b) * drain) >> 8;
			if (sp && T.noise[((x >> 2) + y * 83 + tick * 977) & (NOISE - 1)] < sp) r = g = b = 225;
			dst[x] = (uint32_t)((r * light) >> 8) << 16 | (uint32_t)((g * light) >> 8) << 8 | (uint32_t)((b * light) >> 8);
		}
	}
}

/* The time bar: straight whatever the tape does, and lit as the words are
 * (words): smeared sideways, red and blue to each side, a ghost,
 * grain, and their flicker at the same moment */
#define BAR_H 24
static void lit_bar(uint32_t *px, int w, int Y, int x0, int x1, double a0, double a1, double a2, double on, uint64_t ms)
{
	/* The words' own page, which nothing else is on by now */
	float *m = T.text;
	const int tick = (int)(ms / 50), f = T.noise[(int)(ms / 70) & (NOISE - 1)], len = x1 - x0;
	const float a = (f < 31 ? .6f : .82f + .18f * (float)f / 255.f) * (float)on;
	const int at = x0 + (int)(clamp(a0, 0, 1) * len);
	const int from = x0 + (int)(clamp(a1, 0, 1) * len), to = x0 + (int)(clamp(a2, 0, 1) * len);
	int x, y, c;

	if (on < .01) return;
	for (y = 0; y < BAR_H; y++)
		for (x = 0; x < w; x++) {
			const bool part = a2 > 0 && x >= from && x <= to;
			float one = 0;

			if (y >= 9 && y < 15 && x >= x0 && x < x1) one = x < at ? .9f : part ? .58f : .27f;
			if (a2 > 0 && ((x >= from && x < from + 2) || (x >= to && x < to + 2)) && y >= 5 && y < 19) one = .95f;
			if (x >= at - 3 && x <= at + 3 && y >= 3 && y < 21) one = 1.15f;
			m[y * w + x] = one;
		}
#define B(Q, P) ((P) < 0 || (P) >= w || (Q) < 0 || (Q) >= BAR_H ? 0.f : m[(Q) * w + (P)])
#define SOFTLY(P) (B(y, (P) - 4) * .1f + B(y, (P) - 2) * .18f + B(y, P) * .26f + B(y, (P) + 2) * .18f + B(y, (P) + 4) * .1f + (B(y - 2, P) + B(y + 2, P)) * .12f)
	/* A soft dark bed, so what is not played yet shows on a bright picture */
	for (y = 0; y < BAR_H; y++)
		for (x = x0 - 16; x < x1 + 16; x++) {
			const float in = fminf(1, fminf((float)(y + 1), (float)(BAR_H - y)) / 7.f) * fminf(1, fminf((float)(x - x0 + 17), (float)(x1 + 16 - x)) / 14.f);
			const float d = 1 - .78f * in * (float)on;
			uint32_t *q = &px[(Y + y) * w + x], p = *q;

			*q = (uint32_t)((float)(p >> 16 & 255) * d) << 16 | (uint32_t)((float)(p >> 8 & 255) * d) << 8 | (uint32_t)((float)(p & 255) * d);
		}
	for (y = 0; y < BAR_H; y++)
		for (x = 8; x < w - 4; x++) {
			const float e = fminf(1, SOFTLY(x - 6) + SOFTLY(x) + SOFTLY(x + 6) + B(y - 4, x) * .3f + B(y + 4, x) * .3f);
			uint32_t p, o = 0;
			float dark, grain;

			if (e < .01f && B(y, x - 12) <= 0) continue;
			p = px[(Y + y) * w + x];
			dark = 1 - fminf(.8f, e * .85f) * a;
			grain = (.74f + .26f * (float)T.noise[((x >> 2) + (y >> 1) * 131 + tick * 613) & (NOISE - 1)] / 255.f) * a * ((y >> 1) & 1 ? .84f : 1.f);
			for (c = 0; c < 3; c++) {
				const float k = fminf(.96f, (SOFTLY(x + (c - 1) * 4) * .75f + SOFTLY(x) * .4f + SOFTLY(x - 12) * .18f) * grain);

				o |= (uint32_t)((float)(p >> (c * 8) & 255) * dark * (1 - k) + (c ? 238.f : 250.f) * k) << (c * 8);
			}
			px[(Y + y) * w + x] = o;
		}
#undef SOFTLY
#undef B
}

/* A time bar: dark, what is played lighter, and a mark where it is */
static void timebar(uint32_t *px, int w, int h, int s, const tape_look *l)
{
	const int x0 = 14 * s, x1 = w - 14 * s, tall = 3 * s, y0 = h - 10 * s, len = x1 - x0;
	const double on = clamp(l->bar, 0.0, 1.0);
	const int at = x0 + (int)lrint(clamp(l->at, 0.0, 1.0) * len);
	int x, y;

	if (on <= 0.0 || len < 20 || y0 < tall + 3 * s) return;
	for (y = y0 - 3 * s; y < y0 + tall + 3 * s; y++)
		for (x = x0 - 2 * s; x < x1 + 2 * s; x++) {
			const bool mark = x >= at - s && x <= at + s, track = y >= y0 && y < y0 + tall && x >= x0 && x < x1;
			const bool rim = y >= y0 - s && y < y0 + tall + s && x >= x0 - s && x < x1 + s;
			double to_v, much;
			uint32_t c, o = 0;
			int ch;

			if (mark) { to_v = 255.0; much = 1.0; }
			else if (track) { to_v = x < at ? 225.0 : 90.0; much = .85; }
			else if (rim) { to_v = 0.0; much = .55; }
			else continue;
			c = px[y * w + x];
			for (ch = 0; ch < 24; ch += 8)
				o |= (uint32_t)((double)((c >> ch) & 255) * (1.0 - much * on) + to_v * much * on) << ch;
			px[y * w + x] = o;
		}
}

const uint32_t *tape_draw(const void *px, int w, int h, size_t pitch, int bpp, const tape_look *l,
                          uint64_t ms, int *ow, int *oh)
{
	const int up = h >= 200 ? 1 : (200 + h - 1) / h, W = w * up, H = h * up;
	const size_t need = (size_t)W * (size_t)H;
	const int s = H >= 400 ? 2 : 1;
	int x, y, i;

	if (need > T.cap) {
		uint32_t *a = realloc(T.raw, need * sizeof *a), *b;
		float *c;

		if (a) T.raw = a;
		b = realloc(T.out, need * sizeof *b);
		if (b) T.out = b;
		c = realloc(T.text, need * sizeof *c);
		if (c) T.text = c;
		if (!a || !b || !c) return NULL;
		T.cap = need;
	}
	if (!T.noisy) {
		if (!T.rnd) T.rnd = 1;
		for (i = 0; i < NOISE; i++) T.noise[i] = (uint8_t)(unit() * 256.0);
		T.noisy = true;
	}
	for (y = 0; y < h; y++) {
		uint32_t *d = T.raw + (size_t)(y * up) * (size_t)W;
		const uint8_t *row = (const uint8_t *)px + (size_t)y * pitch;

		for (x = 0; x < w; x++) {
			uint32_t c;

			if (bpp == 2) {
				const uint32_t v = ((const uint16_t *)(const void *)row)[x];
				const uint32_t r = v >> 11, g = v >> 5 & 63, b = v & 31;

				c = (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
			} else {
				c = ((const uint32_t *)(const void *)row)[x] & 0xffffffu;
			}
			for (i = 0; i < up; i++) d[x * up + i] = c;
		}
		for (i = 1; i < up; i++) memcpy(d + (size_t)i * (size_t)W, d, (size_t)W * 4);
	}
	if (l->plain) {
		plainly(l, s, W, H);
	} else {
		run r[RUNS];

		if (l->top && *l->top) words(r, runs_of(l->top, l->under, 0, false, r), true, 14 * s, s, W, H, ms, l->gone, l->recap);
		if (l->under && *l->under) words(r, runs_of(l->under, l->top, 1, false, r), true, 36 * s, s, W, H, ms, l->gone, l->recap);
		if (l->foot && *l->foot) words(r, runs_of(l->foot, NULL, 0, false, r), false, H - 34 * s, s, W, H, ms, l->foot_gone, l->recap);
	}
	*ow = W;
	*oh = H;
	if (l->k < .01) {
		timebar(T.raw, W, H, s, l);
		return T.raw;
	}
	if (l->slow) {
		slowed(W, H, l, ms);
		timebar(T.out, W, H, s, l);
		return T.out;
	}
	/* Within the hour, so the waves' sines keep their precision */
	lines(W, H, l, (double)(ms % 3600000u) / 1000.0);
	timebar(T.out, W, H, s, l);
	return T.out;
}

/* ---- the video player's controls ---- */

/* The look is settled for 320 x 240. It is run on every second dot of the
 * page, four times, and is itself with twice the detail: a video is seen on a
 * whole screen, not in a game's picture. */
#define HALF_W      (DECK_W / 2)
#define HALF_H      (DECK_H / 2)
#define DECK_STOOD  1000         /* how long a still picture's noise goes on */
#define DECK_FADE   400
#define DECK_WORD   96
#define DECK_COL    (14 * LETTER)
#define DECK_ROW    28           /* dots of the page, no place on the screen */

const char *const DECK_KEY[DECK_KEYS] = { "B", "A", "Y", "X", "< / >", "L1/R1", "L2/R2", NULL };

static uint32_t *g_page, *g_hi, *g_sub, *g_done;  /* the picture with its words, in halves, and done */

static struct {
	deck_kind   kind;
	bool        begun, still;
	uint64_t    since, at;           /* the kind began; the last picture */
	double      worn, show;          /* eased */
	const char *cut;
	bool        en;                  /* the view's */
	const tape_word *(*word)(const char *s);
} D;

/* `s` in the interface's own face, for what the recorder's letters have not */
static const tape_word *deck_drawn(const char *s) { return D.word ? D.word(s) : NULL; }

/* The first of `s` that the recorder's letters have not. The middle dot is one */
#define MID_DOT "\xc2\xb7"
static const char *foreign(const char *s)
{
	for (; *s; s++)
		if (!strncmp(s, MID_DOT, 2)) s++;
		else if ((unsigned char)*s >= 128) return s;
	return NULL;
}

/* `s` as a run: the recorder's capitals, kept in `up`, or drawn. A letter
 * that differs only by its case is the same recorder's letter. */
static run line_of(const char *s, char up[DECK_WORD], int most)
{
	run r = { up, 0, NULL };
	char *dot;

	snprintf(up, DECK_WORD, "%s", s ? s : "");
	if (foreign(up) && (r.m = deck_drawn(up))) { r.n = (int)strlen(up); return r; }
	while ((dot = strstr(up, MID_DOT))) { *dot = 1; memmove(dot + 1, dot + 2, strlen(dot + 1)); }
	for (r.n = 0; up[r.n]; r.n++) up[r.n] = (unsigned char)up[r.n] < 128 ? (char)toupper((unsigned char)up[r.n]) : ' ';
	if (most > 3 && r.n > most) { memcpy(up + most - 3, "...", 4); r.n = most; }
	return r;
}

/* In the interface's face where the recorder's letters have not all of it: a
 * language's whole page, so that its lines are alike */
static bool recorders(const char *s) { return D.en && !foreign(s); }

/* The same for a line with a word in it: a number alone is the recorder's */
static run words_of(const char *s, char up[DECK_WORD], int most)
{
	const char *p = s ? s : "";

	while (*p && !isalpha((unsigned char)*p)) p++;
	if (*p && !recorders(s)) {
		const tape_word *m = deck_drawn(s);

		if (m) return (run){ s, (int)strlen(s), m };
	}
	return line_of(s, up, most);
}

/* Small letters lose most of their light in the smear: put twice */
static void small(run *r, int n, bool right, int y, uint64_t ms, double gone)
{
	if (n < 1 || (n == 1 && !r[0].n)) return;
	words(r, n, right, y, 1, DECK_W, DECK_H, ms, gone, false);
	words(r, n, right, y, 1, DECK_W, DECK_H, ms, gone, false);
}
static void small_line(const char *s, bool right, int y, int most, uint64_t ms, double gone)
{
	char up[DECK_WORD];
	run r = words_of(s, up, most);

	small(&r, 1, right, y, ms, gone);
}

/* `px` of nothing in a line */
static run space_of(int px, tape_word *w)
{
	static const char SPACE[] = "                                                    ";
	static const uint8_t none[DECK_W];

	if (px % LETTER == 0) return (run){ SPACE, px / LETTER, NULL };
	*w = (tape_word){ px, 1, 0, 14, none };
	return (run){ SPACE, 0, w };
}

/* Four keys and their words in a row, and in a second one under it in the
 * same four places: a fourth of the line each, moved only as far as a longer
 * word needs. Where a language's words are too long for that too, all of them
 * are smaller, as little as it takes. */
static void small_keys(const char *const *key, const char *const *say, int rows, int y, uint64_t ms, double gone)
{
	const int room = DECK_W - 28, gap = 8;
	const tape_word *m[8] = { NULL };
	int x[4], wide[4], i, k;
	double cap = 14.5;

	for (i = 0; i < 4 * rows; i++)
		if (key[i] && say[i] && say[i][0] && !recorders(say[i])) m[i] = deck_drawn(say[i]);
	do {
		cap -= .5;
		for (k = 0; k < 4; k++) {
			for (wide[k] = 0, i = k; i < 4 * rows; i += 4) {
				int w;

				if (!key[i] || !say[i] || !say[i][0]) continue;
				w = (int)strlen(key[i]) * LETTER + (m[i] ? gap + drawn_w(m[i], cap) : (int)(1 + strlen(say[i])) * LETTER);
				if (w > wide[k]) wide[k] = w;
			}
			x[k] = k * DECK_COL;
			if (k && wide[k] && x[k] < x[k - 1] + wide[k - 1] + gap) x[k] = x[k - 1] + wide[k - 1] + gap;
		}
		for (k = 3, i = room; k >= 0; k--) {
			if (!wide[k]) continue;
			if (x[k] > i - wide[k]) x[k] = i - wide[k];
			i = x[k] - gap;
		}
	} while (x[0] < 0 && cap > 9);
	if (x[0] < 0) {
		D.cut = say[0];
		x[0] = 0;
	}

	for (int row = 0; row < rows; row++) {
		char up[8][DECK_WORD];
		tape_word w[4], pad[8];
		run r[16];
		int n = 0, at = 0;

		for (k = 0; k < 4; k++) {
			i = 4 * row + k;
			if (!key[i] || !say[i] || !say[i][0]) continue;
			if (x[k] > at) { r[n++] = space_of(x[k] - at, &pad[2 * k]); at = x[k]; }
			r[n] = line_of(key[i], up[2 * k], 0);
			at += r[n++].n * LETTER;
			if (m[i]) {
				/* words() puts every drawn one at capitals of 14 */
				w[k] = *m[i];
				w[k].cap_h = (int)lround(m[i]->cap_h * 14.0 / cap);
				w[k].cap_y = m[i]->cap_y - (w[k].cap_h - m[i]->cap_h) / 2;
				r[n++] = space_of(gap, &pad[2 * k + 1]);
				r[n] = (run){ say[i], 0, &w[k] };
				at += gap + drawn_w(r[n++].m, 14.0);
			} else {
				r[n++] = space_of(LETTER, &pad[2 * k + 1]);
				r[n] = line_of(say[i], up[2 * k + 1], 0);
				at += (1 + r[n].n) * LETTER;
				n++;
			}
		}
		small(r, n, false, y + row * DECK_ROW, ms, gone);
	}
}

static void box(int x0, int x1, int y0, int y1, int r, int g, int b, double a)
{
	const int k = (int)(a * 256.0);
	int x, y;

	for (y = y0 < 0 ? 0 : y0; y < y1 && y < DECK_H; y++)
		for (x = x0; x < x1; x++) {
			uint32_t *p = g_page + (size_t)y * DECK_W + x, c = *p;

			*p = ((c >> 16 & 255) * (uint32_t)(256 - k) + (uint32_t)(r * k)) >> 8 << 16 |
			     ((c >> 8 & 255) * (uint32_t)(256 - k) + (uint32_t)(g * k)) >> 8 << 8 |
			     ((c & 255) * (uint32_t)(256 - k) + (uint32_t)(b * k)) >> 8;
		}
}

uint32_t *deck_page(void)
{
	if (!g_page) g_page = calloc(DECK_W * DECK_H, sizeof *g_page);
	if (!g_hi) g_hi = malloc(DECK_W * DECK_H * sizeof *g_hi);
	if (!g_sub) g_sub = malloc(HALF_W * HALF_H * sizeof *g_sub);
	if (!g_done) g_done = malloc(DECK_W * DECK_H * sizeof *g_done);
	return g_hi && g_sub && g_done ? g_page : NULL;
}

void deck_reset(bool still, uint64_t now)
{
	const bool begun = D.begun;

	memset(&D, 0, sizeof D);
	D.begun = begun;
	D.still = still;
	D.since = D.at = now;
	tape_begin();
}

const char *deck_cut(void)
{
	const char *cut = D.cut;

	D.cut = NULL;
	return cut;
}

double deck_shown(void) { return D.show; }

double deck_ctl(double ctl, bool up, double dt)
{
	return up ? fmin(1, ctl + dt / DECK_IN_MS) : fmax(0, ctl - dt / DECK_OUT_MS);
}

/* Towards `to` over about `ms`, whatever the frame rate */
static double nearer(double v, double to, double dt, double ms)
{
	v += (to - v) * (1.0 - exp(-dt * 3.0 / ms));
	return fabs(v - to) < .004 ? to : v;
}

const uint32_t *deck_draw(const deck_view *v, uint64_t now)
{
	static const char *const TOP[] = { "PLAY >", "STILL", "JOG", "REW <<", "FF >>", "SLOW >", "SET START", "SET END" };
	const uint64_t ms = now % 3600000u;
	const double dt = now - D.at < 100 ? (double)(now - D.at) : 100;
	const bool winds = v->kind == DECK_REW || v->kind == DECK_FF, sets = v->kind >= DECK_SET_START;
	const bool stands = v->kind == DECK_STILL || v->kind == DECK_JOG || sets, other = v->top && !sets;
	double gone, ui_gone, k, passed;
	char under[16], top[DECK_WORD], name[40];
	tape_look l;
	uint32_t *raw;
	int i, j, x, y, ow, oh;

	if (!deck_page()) return NULL;
	D.en = v->en;
	D.word = v->word;
	if (v->kind != D.kind || !D.begun) {
		if (winds && D.kind != DECK_REW && D.kind != DECK_FF) tape_begin();
		D.kind = v->kind;
		D.since = D.still ? now - DECK_STOOD - DECK_FADE : now;
	}
	D.at = now;
	passed = (double)(now - D.since);
	if (D.still) {
		D.worn = v->kind == DECK_REW ? .6 : 0;
		D.show = 1;
	} else {
		D.worn = nearer(D.worn, v->kind == DECK_REW ? tape_worn(tape_speed((uint64_t)passed)) : 0, dt, 600);
		D.show = nearer(D.show, winds || v->kind == DECK_SLOW ? 1 : v->ctl, dt, DECK_IN_MS);
	}

	/* Every other line a little darker */
	if (!winds)
		for (y = 2; y < DECK_H; y += 4)
			for (i = 0; i < DECK_W * 2; i++) {
				uint32_t *p = &g_page[y * DECK_W + i];

				*p -= *p >> 3 & 0x1f1f1f;
			}

	if (!D.begun) {
		/* The noise and the memory of the look, made at its first picture */
		const tape_look none = { 0 };

		if (!tape_draw(g_page, HALF_W, HALF_H, DECK_W * 4, 4, &none, 0, &ow, &oh)) return NULL;
		D.begun = true;
	}
	/* words() puts them in T.raw, which is of the look's own size */
	if (T.cap < DECK_W * DECK_H) {
		float *t = realloc(T.text, DECK_W * DECK_H * sizeof *t);
		uint32_t *a = realloc(T.raw, DECK_W * DECK_H * sizeof *a), *b = realloc(T.out, DECK_W * DECK_H * sizeof *b);

		if (t) T.text = t;
		if (a) T.raw = a;
		if (b) T.out = b;
		if (!t || !a || !b) return NULL;
		T.cap = DECK_W * DECK_H;
	}
	raw = T.raw;
	T.raw = g_page;

	gone = winds || v->kind == DECK_SLOW || sets ? 0 : v->kind == DECK_JOG ? clamp((passed - DECK_STOOD) / DECK_FADE, 0, 1) : 1 - D.show;
	if (other) gone = v->top_gone;
	ui_gone = winds || (v->kind == DECK_JOG && v->ctl <= 0) ? 1 : fmax(1 - D.show, v->rise);
	small_line(v->title, false, 30, 36, ms, ui_gone);
	if (ui_gone < 1 && v->say[DECK_B]) {
		for (y = 0; y < 74; y++)
			box(0, DECK_W, 380 + y, 381 + y, 0, 0, 0, .72 * (1 - ui_gone) * (y < 10 ? y / 10. : y > 64 ? (74 - y) / 10. : 1));
		small_keys(DECK_KEY, v->say, DECK_KEYS / 4, 394, ms, ui_gone);
	}
	if (v->over) v->over(ms);
	memcpy(g_hi, g_page, DECK_W * DECK_H * sizeof *g_hi);
	T.raw = raw;

	if (other) snprintf(under, sizeof under, "%s", v->under ? v->under : "");
	else if (v->kind != DECK_SLOW && (v->kind != DECK_PLAY || fabs(v->rate - 1) <= .01)) snprintf(under, sizeof under, "%s", v->time ? v->time : "");
	else if (fabs(v->rate - .5) < .01) snprintf(under, sizeof under, "1/2X");
	else snprintf(under, sizeof under, "%gX", v->rate);
	k = winds ? .7 : v->kind == DECK_STILL || v->kind == DECK_JOG || v->kind == DECK_SLOW ? 1 : 0;
	tape_name(v->title ? v->title : "", name, sizeof name, 24);
	{
		char up[DECK_WORD];
		run said = line_of(v->top ? v->top : TOP[v->kind], up, 0);

		snprintf(top, sizeof top, "%s", up);
		if (said.m) {
			/* Drawn words, larger, on the page all four are taken from */
			T.raw = g_hi;
			words(&said, 1, true, 28, 2, DECK_W, DECK_H, ms, gone, false);
			T.raw = raw;
			top[0] = 0;
		}
	}
	l = (tape_look){ .k = k, .worn = D.worn, .forward = v->kind != DECK_REW, .top = top, .under = under,
	                 .foot = winds ? name : v->foot, .slow = !winds, .slow_ms = (uint64_t)passed, .gone = gone,
	                 .foot_gone = winds || v->foot ? 0 : 1, .still = stands ? DECK_STOOD : 0, .still_y = .5 };
	for (j = 0; j < 2; j++)
		for (i = 0; i < 2; i++) {
			const uint32_t *o;

			for (y = 0; y < HALF_H; y++) {
				const uint32_t *from = &g_hi[(2 * y + j) * DECK_W + i];

				for (x = 0; x < HALF_W; x++) g_sub[y * HALF_W + x] = from[2 * x];
			}
			if (!(o = tape_draw(g_sub, HALF_W, HALF_H, HALF_W * 4, 4, &l, ms, &ow, &oh))) return NULL;
			for (y = 0; y < HALF_H; y++) {
				uint32_t *to = &g_done[(2 * y + j) * DECK_W + i];

				for (x = 0; x < HALF_W; x++) to[2 * x] = o[y * HALF_W + x] | 0xff000000u;
			}
		}
	lit_bar(g_done, DECK_W, 450, 28, DECK_W - 28, v->len > 0 ? v->at / v->len : 0, v->len > 0 ? v->from / v->len : 0,
	        v->len > 0 ? v->to / v->len : 0, v->len > 0 ? fmax(0, 1 - v->rise * 3) * (winds || stands ? 1 : D.show) : 0, ms);
	for (i = 0; i < DECK_W * DECK_H; i++) g_done[i] |= 0xff000000u;
	return g_done;
}

void tape_free(void)
{
	free(T.raw);
	free(T.out);
	free(T.text);
	T.raw = T.out = NULL;
	T.text = NULL;
	T.cap = 0;
	free(g_page);
	free(g_hi);
	free(g_sub);
	free(g_done);
	g_page = g_hi = g_sub = g_done = NULL;
}

void tape_name(const char *path, char *out, size_t cap, int most)
{
	const char *b = strrchr(path, '/'), *dot;
	size_t n = 0;
	int deep = 0;

	b = b ? b + 1 : path;
	dot = strrchr(b, '.');
	if (!cap) return;
	for (; *b && b != dot && n + 1 < cap; b++) {
		const unsigned char c = (unsigned char)*b;

		if (c == '(' || c == '[') deep++;
		else if ((c == ')' || c == ']') && deep) deep--;
		else if (!deep && c < 128 && !(c == ' ' && (!n || out[n - 1] == ' '))) out[n++] = (char)toupper(c);
	}
	while (n && out[n - 1] == ' ') n--;
	out[n] = '\0';
	/* A longer one is its main title, or as much of it as there is room for */
	if ((int)n > most) {
		char *cut = strstr(out, " - ");

		if (cut) *cut = '\0';
		n = strlen(out);
	}
	if ((int)n > most && most > 3) {
		n = (size_t)most - 3;
		while (n && out[n - 1] == ' ') n--;
		memcpy(out + n, "...", 4);
	}
}
