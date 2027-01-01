/* SPDX-License-Identifier: GPL-3.0-only */
/* The order of Downloads' music lane (src/musicseq.h) with parts of the
 * check's own: the covers and then the lyrics as one run with one count; a
 * part with nothing to ask about passed over; no part with anything, no
 * run; busy covers can hand over to lyrics, a lost network stops both; and an end while a part runs cancels that part and no other. */
#include <stdio.h>
#include <string.h>

#include "../src/musicseq.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* A part: `n` to ask about, one a step, every other one found; it stops
 * with `stop_at` asked about, for `why`, when that is set */
typedef struct { int n, at, begun, cancelled, stop_at; const char *why; const char *name; bool busy; } fake;
static fake g_f[2];

static int begin_of(fake *f) { f->begun++; f->at = 0; return f->n; }
static void step_of(fake *f, musicseq_step_t *out)
{
	f->at++;
	out->covers_busy = f->busy;
	out->done = f->at;
	out->found = (f->at + 1) / 2;
	snprintf(out->now, sizeof out->now, "%s %d", f->name, f->at);
	if (f->why && f->at >= f->stop_at) { snprintf(out->problem, sizeof out->problem, "%s", f->why); out->going = false; return; }
	out->going = f->at < f->n;
}
static int  b0(void) { return begin_of(&g_f[0]); }
static int  b1(void) { return begin_of(&g_f[1]); }
static void s0(unsigned now, musicseq_step_t *o) { (void)now; step_of(&g_f[0], o); }
static void s1(unsigned now, musicseq_step_t *o) { (void)now; step_of(&g_f[1], o); }
static void c0(void) { g_f[0].cancelled++; }
static void c1(void) { g_f[1].cancelled++; }
static const musicseq_part PARTS[MUSICSEQ_PARTS] = { { b0, s0, c0 }, { b1, s1, c1 } };

static void set(int covers, int lyrics)
{
	memset(g_f, 0, sizeof g_f);
	g_f[0].n = covers; g_f[0].name = "album";
	g_f[1].n = lyrics; g_f[1].name = "song";
}

static int run(musicseq_status *st)
{
	int steps = 0;

	while (musicseq_step(0) && steps < 1000) steps++;
	musicseq_status_get(st);
	return steps + 1;
}

int main(void)
{
	musicseq_status st;

	/* Three albums and four songs: the covers, then the lyrics, one count */
	set(3, 4);
	CHECK(musicseq_begin(PARTS) && musicseq_running(), "a run of both parts did not begin");
	musicseq_status_get(&st);
	CHECK(st.part == 1 && st.n == 3 && st.done == 0 && g_f[1].begun == 0, "the covers first, the lyrics not begun: part %d of %d", st.part, st.n);
	CHECK(!musicseq_begin(PARTS), "a second run began beside the first");
	musicseq_step(0);
	musicseq_step(0);
	musicseq_status_get(&st);
	CHECK(st.part == 1 && st.done == 2 && !strcmp(st.now, "album 2"), "two albums asked about: %d, '%s'", st.done, st.now);
	musicseq_step(0);
	musicseq_status_get(&st);
	CHECK(st.part == 2 && st.n == 7 && st.done == 3 && g_f[1].begun == 1, "the lyrics after the covers, the count the two's: part %d, %d / %d",
	      st.part, st.done, st.n);
	run(&st);
	CHECK(!musicseq_running() && st.part == 3 && st.done == 7 && st.n == 7 && st.found[0] == 2 && st.found[1] == 2 && !st.problem[0],
	      "both parts over: %d / %d, %d covers, %d lyrics, '%s'", st.done, st.n, st.found[0], st.found[1], st.problem);
	CHECK(g_f[0].cancelled == 0 && g_f[1].cancelled == 0 && musicseq_step(0) == 0, "a part that ended by itself was cancelled");

	/* No album to ask about: the lyrics alone; no song either: no run */
	set(0, 2);
	CHECK(musicseq_begin(PARTS), "the lyrics alone did not begin");
	musicseq_status_get(&st);
	CHECK(st.part == 2 && st.n == 2, "the lyrics alone: part %d of %d", st.part, st.n);
	run(&st);
	CHECK(st.done == 2 && st.found[0] == 0 && st.found[1] == 1, "the lyrics alone: %d asked, %d found", st.done, st.found[1]);
	set(2, 0);
	CHECK(musicseq_begin(PARTS) && run(&st) && st.done == 2 && st.n == 2 && st.part == 3 && g_f[1].begun == 1, "the covers alone");
	set(0, 0);
	CHECK(!musicseq_begin(PARTS) && !musicseq_running(), "a run of nothing began");

	/* The same words can mean different causes. Only the flag decides. */
	set(5, 4);
	g_f[0].why = "The network stopped answering";
	g_f[0].busy = true;
	g_f[0].stop_at = 3;
	CHECK(musicseq_begin(PARTS), "busy covers");
	for (int i = 0; i < 3; i++) CHECK(musicseq_step(0), "handover step %d", i);
	musicseq_status_get(&st);
	CHECK(st.part == 2 && st.done == 3 && st.n == 7 && !st.problem[0] && !st.now[0], "handover counters");
	run(&st);
	CHECK(g_f[1].begun == 1 && st.done == 7 && st.found[0] == 2 && st.found[1] == 2 &&
	      !strcmp(st.problem, g_f[0].why), "lost cover warning or skipped lyrics");

	set(5, 0);
	g_f[0].why = "covers";
	g_f[0].busy = true;
	g_f[0].stop_at = 3;
	CHECK(musicseq_begin(PARTS) && run(&st) && st.done == 3 && st.n == 5 &&
	      !strcmp(st.problem, "covers"), "no lyrics available");

	set(5, 4);
	g_f[0].why = "covers";
	g_f[0].busy = true;
	g_f[0].stop_at = 3;
	g_f[1].why = "card";
	g_f[1].stop_at = 1;
	CHECK(musicseq_begin(PARTS) && run(&st) && st.done == 4 && !strcmp(st.problem, "card"), "card stop wins");

	/* Cancellation at the handover wins over the pending warning. */
	set(5, 4);
	g_f[0].why = "covers";
	g_f[0].busy = true;
	g_f[0].stop_at = 3;
	CHECK(musicseq_begin(PARTS), "cancel at handover");
	for (int i = 0; i < 3; i++) CHECK(musicseq_step(0), "cover step %d", i);
	musicseq_end();
	musicseq_status_get(&st);
	CHECK(!musicseq_running() && !musicseq_step(0) && !st.problem[0] && st.done == 3 &&
	      g_f[1].cancelled == 1 && !g_f[1].at, "cancelled handover still fetched lyrics");

	/* A rescan ended covers without an error. Count only the jobs it finished. */
	set(5, 4);
	g_f[0].why = "";
	g_f[0].stop_at = 2;
	CHECK(musicseq_begin(PARTS) && run(&st) && st.done == 6 && st.n == 6 && !st.problem[0],
	      "rescan credited unfinished covers or retained a warning");

	/* The covers stop for the network: the run ends there, no lyrics */
	set(5, 4);
	g_f[0].why = "The network stopped answering";
	g_f[0].stop_at = 3;
	CHECK(musicseq_begin(PARTS), "begin");
	run(&st);
	CHECK(!musicseq_running() && !strcmp(st.problem, "The network stopped answering") && st.done == 3 && st.n == 5 &&
	      g_f[1].begun == 0, "the covers stopped for a reason: '%s', %d / %d, the lyrics begun %d", st.problem, st.done, st.n, g_f[1].begun);

	/* A user cancellation while covers run must never start lyrics. */
	set(5, 4);
	CHECK(musicseq_begin(PARTS) && musicseq_step(0), "start covers before cancellation");
	musicseq_end();
	musicseq_end();
	musicseq_status_get(&st);
	CHECK(g_f[0].cancelled == 1 && !g_f[1].begun && !g_f[1].cancelled && !musicseq_running() &&
	      !musicseq_step(1) && st.done == 1 && !st.problem[0], "a cancellation started lyrics or lost the count");

	/* Stopped while the lyrics run: that part cancelled, and no other */
	set(1, 4);
	CHECK(musicseq_begin(PARTS), "begin");
	musicseq_step(0);
	musicseq_step(0);
	musicseq_end();
	musicseq_status_get(&st);
	CHECK(!musicseq_running() && g_f[1].cancelled == 1 && g_f[0].cancelled == 0 && st.part == 3 && st.done == 2,
	      "stopped in the lyrics: cancelled %d and %d, %d asked", g_f[0].cancelled, g_f[1].cancelled, st.done);
	musicseq_end();
	CHECK(g_f[1].cancelled == 1, "an end with nothing running cancelled a part");
	if (fails) { fprintf(stderr, "musicseq-check: %d failed\n", fails); return 1; }
	printf("musicseq-check: the covers then the lyrics as one count, a part with nothing passed over, no run of nothing, "
	       "busy covers yielding to lyrics, network loss stopping both, cancellation ending the active part\n");
	return 0;
}
