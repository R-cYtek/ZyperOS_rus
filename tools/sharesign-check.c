/* SPDX-License-Identifier: GPL-3.0-only */
/* Who watches the screen live (src/sharesign.h): what its two files say, and
 * who is believed. And the pill that says it (src/recpill.h's `share`): its
 * size, its mark and its count, and a recording's pill as it was before there
 * was another kind, to the byte. */
#include <stdbool.h>

static const char *stream_file(void);
static const char *tv_file(void);
#define SHARESIGN_STREAM stream_file()
#define SHARESIGN_TV     tv_file()
static bool tv_here = true;      /* the image has zycast */
#define SHARESIGN_TV_HERE tv_here
#include "../src/sharesign.h"

/* Its parts too: the old drawing below is made of the same ones */
#include "../src/recpill.c"

#include <stdlib.h>
#include <sys/stat.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

static int fails;

static void ck(bool ok, const char *name)
{
	if (ok) return;
	printf("FAIL: %s\n", name);
	fails++;
}

static void ckat(bool ok, const char *name, float scale)
{
	if (ok) return;
	printf("FAIL at %.3f: %s\n", scale, name);
	fails++;
}

/* ---- the files ------------------------------------------------------------ */

static char dir[] = "/tmp/sharesign-check.XXXXXX", at_stream[64], at_tv[64];
static const char *stream_file(void) { return at_stream; }
static int tv_opened;            /* how often the TV's file was asked for */
static const char *tv_file(void) { tv_opened++; return at_tv; }

static bool says(const char *text, int pid, int viewers, bool watching)
{
	const sharesign_said f = sharesign_parse(text);

	return f.pid == pid && f.viewers == viewers && f.watching == watching;
}

static void parsing(void)
{
	ck(says("pid 812\nport 8088\nviewers 3\npin open\nsize 640x480\n", 812, 3, false), "zystream's file");
	ck(says("pid 91\nstate watching\nwhy -\nslow 0\nrtt 12\nwaiting 0\nsound 1\nbeat 4\n", 91, 0, true), "zycast's file");
	ck(says("pid 91\nstate connecting\nwhy -\n", 91, 0, false), "a TV that connects does not watch");
	ck(says("pid 91\nstate ended\nwhy gone\n", 91, 0, false), "nor one that ended");
	ck(says("pid 91\nstate watching2\n", 91, 0, false) && says("pid 91\nstate watch\n", 91, 0, false), "another word is not watching");
	ck(says("pid 812\nviewers 0\n", 812, 0, false), "nobody");
	ck(says("pid 812\nviewers 4\n", 812, 4, false) && says("pid 812\nviewers 40\n", 812, 4, false), "four at the most");
	ck(says("", 0, 0, false) && says("\n\n", 0, 0, false), "nothing in it");
	ck(says("viewers 2\n", 0, 2, false), "no pid");
	ck(says("pid 812\nport 8088\n", 812, 0, false), "no viewers");
	ck(says("viewers 2\npid 812", 812, 2, false), "in another order, and with no last line's end");
	ck(says("pid 0\nviewers 2\n", 0, 2, false) && says("pid 1\nviewers 2\n", 0, 2, false), "0 and 1 are no sender's");
	ck(says("pid -812\nviewers -2\n", 0, 0, false), "nor is one under 0, which is a group");
	ck(says("pid 99999999999999\nviewers 4294967298\n", 0, 0, false), "nor a number larger than one");
	ck(says("pid 81x\nviewers 2 3\n", 0, 0, false) && says("pid \nviewers \nstate \n", 0, 0, false), "numbers that are none");
	ck(says("xpid 812\nmypid 5\npidfile 7\nviewersx 3\n", 0, 0, false), "words that are others");
	ck(says("\x01\xff\xfe pid 812\n\x80\n=viewers 3", 0, 0, false), "garbage");
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	ck(f && fputs(text, f) >= 0, "a file to look at");
	if (f) fclose(f);
}

static void put_pid(const char *path, long pid, const char *rest)
{
	char text[256];

	snprintf(text, sizeof text, "pid %ld\n%s", pid, rest);
	put(path, text);
}

/* This program is called that now, where a name is looked at */
static void called(const char *name)
{
#ifdef __linux__
	prctl(PR_SET_NAME, name);
#else
	(void)name;
#endif
}

static volatile sig_atomic_t terms;
static void on_term(int s) { (void)s; terms++; }

static void looking(void)
{
	sharesign s = { 0 };
	bool tv = true;

	if (!mkdtemp(dir)) {
		ck(false, "a folder to look in");
		return;
	}
	snprintf(at_stream, sizeof at_stream, "%s/share", dir);
	snprintf(at_tv, sizeof at_tv, "%s/tv", dir);
	signal(SIGTERM, on_term);

	ck(sharesign_now(&tv) == 0 && !tv && !sharesign_on(), "no files, nobody");
	sharesign_stop();
	put(at_stream, "pid 1\nviewers 2\n");
	put(at_tv, "pid 0\nstate watching\n");
	ck(sharesign_now(&tv) == 0 && !tv && !sharesign_on(), "init sends nothing, and neither does 0");
	sharesign_stop();
	put_pid(at_stream, 999999999, "viewers 2\n");
	ck(sharesign_now(&tv) == 0 && !sharesign_on(), "a sender that is gone");
	ck(!terms, "none of those is asked to end");

	put_pid(at_stream, getpid(), "viewers 2\n");
	put(at_tv, "");
#ifdef __linux__
	called("sharesign-check");
	ck(sharesign_now(&tv) == 0 && !sharesign_on(), "its number is another program's now");
	sharesign_stop();
	ck(!terms, "which is not asked to end");
	called("zycast");
	ck(sharesign_now(&tv) == 0 && !sharesign_on(), "nor is the other sender this one");
#else
	puts("  skipped: a pid given again, no /proc here");
#endif
	called("zystream");
	ck(sharesign_now(&tv) == 2 && !tv && sharesign_on(), "two browsers");
	/* Once a quarter second while somebody watches, whatever the file says meanwhile */
	ck(sharesign_look(&s, 5000, &tv) == 2 && !tv, "the first look is one");
	put_pid(at_stream, getpid(), "viewers 0\n");
	ck(sharesign_look(&s, 5249, &tv) == 2, "the last answer within the quarter second");
	ck(sharesign_look(&s, 5250, &tv) == 0, "and a new one after it");
	put_pid(at_stream, getpid(), "viewers 1\n");
	ck(sharesign_look(&s, 5499, &tv) == 0, "nobody a moment ago is nobody yet");
	ck(sharesign_look(&s, 5500, &tv) == 1, "and who comes is seen in a quarter of a second");
	ck(sharesign_look(&s, 100, &tv) == 1, "a clock that began again");
	put_pid(at_stream, getpid(), "viewers 1\nchange 3\n");
	ck(sharesign_look(&s, 1100, &tv) == 1 && sharesign_motion(&s, 1100, 300) == 1, "a viewer replaced another");
	ck(sharesign_motion(&s, 1200, 300) == 101 && !sharesign_motion(&s, 1400, 300), "the join ends on time");
	put_pid(at_stream, getpid(), "viewers 0\nchange -4\n");
	ck(sharesign_look(&s, 2100, &tv) == 0 && sharesign_motion(&s, 2100, 300) == -1, "last viewer left");
	put_pid(at_stream, getpid(), "viewers 0\nchange -6\n");
	ck(!sharesign_look(&s, 2350, &tv) && !sharesign_motion(&s, 2350, 300), "no empty exit when both counts were zero");
	put_pid(at_stream, getpid(), "viewers 1\nchange -9\n");
	ck(sharesign_look(&s, 2600, &tv) == 1 && sharesign_motion(&s, 2600, 300) == 1, "two joins and a leave are a net join");
	{
		sharesign restored = { 0 };
		ck(sharesign_look(&restored, 2700, &tv) == 1 && !sharesign_motion(&restored, 2700, 300), "handover is silent");
		put_pid(at_stream, getpid(), "viewers 2\nchange 10\n");
		ck(sharesign_look(&restored, 2950, &tv) == 2 && sharesign_motion(&restored, 2950, 300) == 1, "join within a quarter second");
		put_pid(at_stream, getpid(), "viewers 1\nchange -11\n");
		ck(sharesign_look(&restored, 3200, &tv) == 1 && sharesign_motion(&restored, 3200, 300) == -1, "departure replaces join");
	}
	ck(!recpill_live(RECPILL_EXIT) && !recpill_live(0) && recpill_live(1), "an exit never signs a picture");
	put_pid(at_stream, getpid(), "viewers 0\n");
	ck(sharesign_on(), "shared, with nobody watching");
	sharesign_stop();
	ck(terms == 1, "asked to end, once");
	/* A recording's hold */
	{
		int64_t said = 0;

		ck(sharesign_first(&said, 20000) && terms == 1, "a hold while it is shared only says so");
		ck(sharesign_first(&said, 28000) && terms == 1, "one long after says it again");
		ck(!sharesign_first(&said, 35999) && terms == 2, "one soon after ends the share, and records");
		ck(sharesign_first(&said, 36000) && terms == 2, "and what comes after that is a first one");
		ck(sharesign_first(&said, 100) && terms == 2, "a clock that began again ends nothing");
		put(at_stream, "");
		ck(!sharesign_first(&said, 200) && terms == 2, "with none shared it records at once");
	}

	put(at_stream, "");
	put_pid(at_tv, getpid(), "state watching\n");
	called("zycast");
	ck(sharesign_now(&tv) == 0 && tv && sharesign_on(), "a TV");
	put_pid(at_tv, getpid(), "state connecting\n");
	ck(sharesign_now(&tv) == 0 && !tv && sharesign_on(), "a TV that connects: shared, and not watched");

	/* An image with no zycast: the TV's file is not even opened, whatever is in it */
	put_pid(at_tv, getpid(), "state watching\n");
	tv_here = false;
	tv_opened = 0;
	tv = true;
	ck(sharesign_now(&tv) == 0 && !tv && !sharesign_on() && !tv_opened, "with no zycast on the card there is no TV, and no look for one");
	sharesign_stop();
	ck(terms == 2 && !tv_opened, "nor is one asked to end");
	tv_here = true;
	ck(sharesign_now(&tv) == 0 && tv && tv_opened == 1, "and with it there is");
	{
		char at[96];

		ck(!sharesign_tv_in(dir), "a folder with no zycast");
		snprintf(at, sizeof at, "%s/zycast", dir);
		put(at, "");
		chmod(at, 0600);
		ck(!sharesign_tv_in(dir), "nor one that cannot be started");
		chmod(at, 0700);
		ck(sharesign_tv_in(dir), "a folder with zycast");
		unlink(at);
	}

	/* A long file: its first lines count, and one cut in two is not one */
	{
		static char text[4096], cut[16];
		int n = snprintf(text, sizeof text, "pid %ld\nviewers 3\n", (long)getpid());

		memset(text + n, 'x', sizeof text - 1 - (size_t)n);
		put(at_stream, text);
		called("zystream");
		ck(sharesign_now(&tv) == 3, "a long file's first lines");
		put(at_stream, "pid 812\nviewers 31\n");
		sharesign_read(at_stream, cut, sizeof cut);
		ck(!strcmp(cut, "pid 812\n"), "a line that did not fit whole is not read");
		put(at_stream, "pid 81234567890123\n");
		sharesign_read(at_stream, cut, sizeof cut);
		ck(!cut[0], "nor the first");
	}
	unlink(at_stream);
	unlink(at_tv);
	rmdir(dir);
}

/* ---- the pill ------------------------------------------------------------- */

/* A display that takes no sign ends the share, and one that was only not asked does not */
static void refusing(void)
{
	sharesign_no r = { 0 };
	int64_t t = 1000;
	int ends = 0;

	/* Asked at each turn of a loop, 60 a second */
	for (; t < 1000 + SHARESIGN_REFUSED_MS; t += 16) ends += sharesign_refused(&r, true, t);
	ck(!ends, "refused for less than five seconds is no end");
	ck(sharesign_refused(&r, true, t), "and for five it is");
	for (int64_t from = t; t < from + SHARESIGN_REFUSED_MS; t += 16) ends += sharesign_refused(&r, true, t + 16);
	ck(!ends, "said once, and not at the next turns");
	/* A game that loads: there is no sign, and the display was not asked for one */
	r = (sharesign_no){ 0 };
	for (t = 0; t < 60000; t += 16) ends += sharesign_refused(&r, false, t);
	ck(!ends, "a sign that is missing and was never refused, for a minute: no end");
	/* Taken in between, once */
	for (t = 0; t < 20000; t += 16) ends += sharesign_refused(&r, t % 4000 >= 16, t);
	ck(!ends, "a display that takes it now and then: no end");
	/* A menu, a game, and the menu again: the display was another's between them */
	r = (sharesign_no){ 0 };
	ck(!sharesign_refused(&r, true, 1000) && !sharesign_refused(&r, true, 60000), "refused before a game and after it is not refused all the while");
	ck(!sharesign_refused(&r, true, 100), "nor is a clock that began again");
}

/* A recording's as src/recpill.c drew it while there was no other kind */
static float was_words_at(float scale, uint32_t secs)
{
	char t[16];

	time_of(secs, t, sizeof t);
	return (PAD + 2 * DOT_R + GAP) * scale + time_width(glyphs_for(scale), t);
}

static void was_size(float scale, const recpill_look *l, int ww, int *w, int *h)
{
	const float words = ww > 0 ? ((float)ww + WGAP) * scale * l->open : 0;

	*w = (int)ceilf(was_words_at(scale, l->secs) + words + PAD * scale);
	*h = (int)lroundf(H * scale);
}

/* `bare`: the pill with nothing in it */
static void was_render(uint32_t *px, int w, int h, int stride, float scale, const recpill_look *l,
                       const uint8_t *words, int ww, int wh, const ds_theme *t, bool bare)
{
	const hudglyph_size *s = glyphs_for(scale);
	const hudglyph *zero = glyph(s, '0');
	const float r = (float)h / 2, cx = (PAD + DOT_R) * scale, wx = was_words_at(scale, l->secs) + WGAP * scale;
	const float inner = (float)w - RIM * scale - 1;
	const int cell = cell_of(s), wy = (int)lroundf(((float)h - (float)wh * scale) / 2);
	const int top = zero ? (int)lroundf(r - ((float)zero->y + (float)zero->h / 2)) : 0;
	char time[16];
	int pen = (int)lroundf((PAD + 2 * DOT_R + GAP) * scale * 64);

	for (int y = 0; y < h; y++) memset(px + (size_t)y * (size_t)stride, 0, (size_t)w * 4);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			const float X = (float)x + 0.5f, Y = (float)y + 0.5f;
			/* Reference mask: two half planes and a circle at the lower left. */
			const float cr = DS_RADIUS_ROW * scale;
			const float d = X < cr && h - Y < cr ? hypotf(X - cr, Y - (h - cr)) - cr : -fminf(X, h - Y);
			uint32_t *o = &px[(size_t)y * (size_t)stride + (size_t)x];

			over_rgb(o, t->edge, cover(d));
			over_rgb(o, t->surface, cover(d + RIM * scale));
			if (bare) continue;
			if (l->hidden) over_rgb(o, t->text, cover(padlock((X - cx) / scale, (Y - r) / scale) * scale));
			else over_rgb(o, l->lit ? t->warning : t->track, cover(hypotf(X - cx, Y - r) - DOT_R * scale));
		}
	if (bare) return;

	time_of(l->secs, time, sizeof time);
	for (const char *p = time; *p; p++) {
		const hudglyph *g = glyph(s, (uint32_t)(unsigned char)*p);
		const int adv = *p == ':' ? (g ? g->adv64 : 0) : cell;

		for (int gy = 0; g && gy < g->h; gy++)
			for (int gx = 0; gx < g->w; gx++) {
				const int X = pen / 64 + g->x + (*p == ':' ? 0 : (cell - g->adv64) / 128) + gx, Y = top + g->y + gy;

				if (X >= 0 && X < w && Y >= 0 && Y < h)
					over_rgb(&px[(size_t)Y * (size_t)stride + (size_t)X], t->text, (float)s->alpha[g->off + gy * g->w + gx] / 255);
			}
		pen += adv;
	}

	if (!words || ww <= 0 || l->open <= 0) return;
	for (int y = 0; y < h; y++)
		for (int x = (int)lroundf(wx); (float)x < inner; x++) {
			float R = 0, G = 0, B = 0, a;

			words_pixel(words, ww, wh, scale, x - (int)lroundf(wx), y - wy, &R, &G, &B, &a);
			if (a > 0) over(&px[(size_t)y * (size_t)stride + (size_t)x], R, G, B, a * l->open);
		}
}

#define ROOM (1024 * 64)
static uint32_t now_px[ROOM], was_px[ROOM];

static void as_before(float s)
{
	enum { WW = 330, WH = 40 };
	static uint8_t words[WW * WH * 4];
	/* Its words whole, closing and gone, the dot lit and out, each length */
	static const uint32_t MS[] = { 0, 700, 3020, 3090, 4000, 83400, 83900, 3599000, 3600000, 48600500 };

	for (size_t i = 0; i < sizeof words; i++) words[i] = (uint8_t)(i * 37 + i / 251);
	for (size_t m = 0; m < sizeof MS / sizeof *MS; m++)
		for (int k = 0; k < 2 * 2 * DS_THEMES; k++) {
			const uint8_t *say = k & 1 ? words : NULL;
			const ds_theme *t = &DS_THEME[k / 4];
			recpill_look l;
			int w, h, ow, oh;

			/* recpill_at says that it is no share's, whatever was there */
			memset(&l, 0xff, sizeof l);
			recpill_at(MS[m], &l);
			ckat(!l.share, "the clock's look is a recording's", s);
			l.hidden = k & 2;
			recpill_size(s, &l, say ? WW : 0, &w, &h);
			was_size(s, &l, say ? WW : 0, &ow, &oh);
			ckat(w == ow && h == oh, "a recording's pill is the size it was", s);
			if (w != ow || h != oh || (size_t)w * (size_t)h > ROOM) continue;
			recpill_render(now_px, w, h, w, s, &l, say, say ? WW : 0, WH, t);
			was_render(was_px, w, h, w, s, &l, say, say ? WW : 0, WH, t, false);
			ckat(!memcmp(now_px, was_px, (size_t)w * (size_t)h * 4), "a recording's pill is what it was, to the byte", s);
		}
}

static bool is(uint32_t p, ds_rgb c) { return (p & 0xffffff) == ((uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b); }

static void share_pill(float s, const ds_theme *t)
{
	static const uint8_t KIND[] = { 1, 2, 3, 4, RECPILL_TV };
	static uint32_t first[ROOM];
	const recpill_look rec = { .secs = 0 };
	const int sw = (int)lroundf(1024 * s), from = (int)floorf((PAD + DOT_R - LOCK / 2) * s), to = (int)ceilf((PAD + DOT_R + LOCK / 2) * s);
	int rw, rh, rx, ry, w1 = 0;

	recpill_size(s, &rec, 0, &rw, &rh);
	recpill_place(s, rw, sw, 0, false, &rx, &ry);
	for (size_t k = 0; k < sizeof KIND; k++) {
		const bool tv = KIND[k] == RECPILL_TV;
		recpill_look l = { .share = KIND[k] };
		int w, h, w2, h2, x, y, mark = 0, count = 0, outside = 0, red = 0;

		recpill_size(s, &l, 0, &w, &h);
		ckat(h == rh, "as high as a recording's", s);
		/* One digit, where the shortest time is three and a colon; a TV has
		 * not even that, and its pill is round: the mark between two ends */
		ckat(w < rw, "narrower than a recording's shortest", s);
		if (!k) w1 = w;
		ckat(tv ? w < w1 && abs(w - h) <= 1 : w == w1, "one width for each count, and a TV's is round", s);
		recpill_place(s, w, sw, 0, false, &x, &y);
		ckat(x + w == rx + rw && y == ry && x > rx, "its right end is a recording's", s);
		if ((size_t)w * (size_t)h > ROOM) continue;

		recpill_render(now_px, w, h, w, s, &l, NULL, 0, 0, t);
		was_render(was_px, w, h, w, s, &l, NULL, 0, 0, t, true);
		for (int j = 0; j < h; j++)
			for (int i = 0; i < w; i++) {
				const uint32_t p = now_px[j * w + i];
				const bool drawn = p != was_px[j * w + i];

				red += is(p, t->warning);
				if (!drawn) continue;
				/* In the padlock's box, with a pixel for its soft edge */
				if (i >= from - 1 && i <= to && fabsf((float)j + 0.5f - (float)h / 2) <= LOCK / 2 * s + 1) mark++;
				else if (i > to && (float)i < (float)w - PAD * s + 1) count++;
				else outside++;
			}
		ckat(mark > (int)(200 * s * s), "a mark on the dot's middle", s);
		ckat(tv ? !count : count > (int)(40 * s * s), "a count beside it, and none for a TV", s);
		ckat(!outside, "and nothing anywhere else", s);
		ckat(red, "its mark is red", s);
		if (!k) memcpy(first, now_px, (size_t)w * (size_t)h * 4);
		else if (!tv) ckat(memcmp(first, now_px, (size_t)w * (size_t)h * 4), "another count is another digit", s);

		/* It does not blink, and has no time, no padlock and no words */
		memcpy(was_px, now_px, (size_t)w * (size_t)h * 4);
		l.lit = l.hidden = true;
		l.secs = 4000;
		l.open = 1;
		recpill_size(s, &l, 330, &w2, &h2);
		ckat(w2 == w && h2 == h, "nothing else gives it another size", s);
		recpill_render(now_px, w, h, w, s, &l, (const uint8_t *)first, 16, 16, t);
		ckat(!memcmp(was_px, now_px, (size_t)w * (size_t)h * 4), "nor another look", s);
	}
	/* The same border moves in opposite directions. At rest and in motion
	 * its size and the count stay fixed. The final exit loses all alpha. */
	{
		recpill_look l = { .share = 2, .motion = 80 };
		int w, h;

		recpill_size(s, &l, 0, &w, &h);
		ckat(w == w1, "a join keeps the width", s);
		recpill_render(first, w, h, w, s, &l, NULL, 0, 0, t);
		l.motion = -80;
		recpill_render(now_px, w, h, w, s, &l, NULL, 0, 0, t);
		ckat(memcmp(first, now_px, (size_t)w * h * 4) != 0, "the two directions differ", s);
		l.share = RECPILL_EXIT;
		l.motion = -(DS_MS_TURN + 1);
		recpill_render(now_px, w, h, w, s, &l, NULL, 0, 0, t);
		for (int j = 0; j < w * h; j++) ckat(!(now_px[j] >> 24), "nothing left on the panel", s);
	}
	/* The recording's own dot is red, so the count of it above means something */
	{
		const recpill_look dot = { .lit = true };
		int red = 0;

		recpill_render(now_px, rw, rh, rw, s, &dot, NULL, 0, 0, t);
		for (int i = 0; i < rw * rh; i++) red += is(now_px[i], t->warning);
		ckat(red > 0, "a recording's dot is red", s);
	}
}

/* How far a pixel is from the pill's ground to `c`, 0 to 1 */
static float toward(uint32_t p, const ds_theme *t, ds_rgb c)
{
	return ((float)((p >> 8) & 255) - t->surface.g) / ((float)c.g - t->surface.g);
}

/* The mark's two arcs are two. There is a pixel between them that neither
 * covers by more than a third, and that is drawn at no more than two thirds of
 * the far arc's own color; and each arc has a pixel that is all but whole. */
static void arcs_apart(float s, const ds_theme *t)
{
	const recpill_look l = { .share = RECPILL_TV };
	const float k = MARK / LOCK;
	float near_most = 0, far_most = 0;
	int w, h, between = 0;

	recpill_size(s, &l, 0, &w, &h);
	recpill_render(now_px, w, h, w, s, &l, NULL, 0, 0, t);
	for (int j = 0; j < h; j++)
		for (int i = 0; i < w; i++) {
			const float x = ((float)i + 0.5f) / s - PAD - DOT_R, y = ((float)j + 0.5f - (float)h / 2) / s;
			/* From the arcs' middle, in the mark's units */
			const float ax = x * k + MARK / 2 - 19, ay = 11 - (y * k + MARK / 2), r = hypotf(ax, ay);
			const float n = cover(share_mark(x, y, false) * s), f = cover(share_mark(x, y, true) * s);

			if (ax < 0 || ay < 0) continue;
			if (fabsf(r - 5.5f) < 1) near_most = fmaxf(near_most, n);
			if (fabsf(r - 9.5f) < 1) far_most = fmaxf(far_most, f);
			between += r > 5.5f && r < 9.5f && n <= 1 / 3.0f && f <= 1 / 3.0f &&
			           toward(now_px[j * w + i], t, t->text_dim) <= 2 / 3.0f;
		}
	ckat(near_most > 0.85f && far_most > 0.85f, "each of the mark's arcs is there", s);
	ckat(between > 0, "and they do not run into one", s);
}

int main(void)
{
	static const float SCALE[] = { 0.625f, 0.789f, 1.0f };

	parsing();
	looking();
	refusing();
	for (size_t k = 0; k < sizeof SCALE / sizeof *SCALE; k++) {
		as_before(SCALE[k]);
		for (int t = 0; t < DS_THEMES; t++) {
			share_pill(SCALE[k], &DS_THEME[t]);
			arcs_apart(SCALE[k], &DS_THEME[t]);
		}
	}
	if (!fails) printf("sharesign: ok\n");
	return fails != 0;
}
