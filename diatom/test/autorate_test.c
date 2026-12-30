/* The frame loop calls autorate_pause on every fast-forward turn, and on
 * turns with no sound. Count the actual requests to read GPU counters, with
 * the rule and the shared words of the PSP core in place. */
#include <stdio.h>

#include "autorate.h"
#include "diatom.h"
#include "gpubusy.h"

static int reads, starts, stops, changes, failures;
static bool counting;
static double gpu;
static diatom_rate *rate;

static void check(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failures++;
}

void gpubusy_begin(void) { starts++; counting = true; }
void gpubusy_end(void) { stops++; counting = false; }
double gpubusy_take(void)
{
	if (!counting) failures++;
	reads++;
	return gpu;
}
void diatom_proto_send(const char *fmt, ...) { (void)fmt; changes++; }

static void start(int fps)
{
	reads = starts = stops = changes = 0;
	autorate_load(fps);
	rate = autorate_shared();
	rate->judged = 1;
	autorate_begin(60);
}

/* Exactly 30 turns add up to a second. A game held at 30 leaves out a
 * picture each turn. A film shows 30 pictures itself. */
static void play(int secs, bool film)
{
	for (int i = 0; i < secs * 30; i++) {
		if (rate->limit && !film) rate->left_out++;
		autorate_turn(33334, 11000, 33334, false);
	}
}

static void fast(void)
{
	const int before = reads;

	for (int i = 0; i < 600; i++) {
		rate->left_out++;
		autorate_pause();
	}
	printf("  600 excluded turns: %d GPU reads\n", reads - before);
	check(reads == before, "no GPU reads during fast forward");
}

int main(void)
{
	start(60);
	for (int i = 0; i < 1200; i++) autorate_turn(16667, 9000, 16667, false);
	printf("  1200 turns at 60: %d GPU reads\n", reads);
	check(!starts && !reads && !changes, "no profiling to decide a drop to 30");
	fast();
	for (int i = 0; i < 300; i++) autorate_turn(25000, 25000, 16667, false);
	check(rate->limit && changes == 1 && counting, "a drop starts GPU measurement");
	gpu = 600000;
	play(70, false);
	check(rate->limit && changes == 1, "a busy GPU prevents a climb");
	gpu = 0;
	play(30, false);
	fast();
	play(10, true);
	play(29, false);
	check(rate->limit && changes == 1, "fast forward leaves no skipped pictures in the film's count");
	play(3, false);
	check(!rate->limit && changes == 2 && !counting, "a minute of room ends profiling at 60");
	for (int i = 0; i < 300; i++) autorate_turn(25000, 25000, 16667, false);
	check(rate->limit && changes == 3 && !counting, "a failed climb stays at 30 without profiling");
	autorate_end();
	check(starts == stops, "every profiling switch restored once");

	start(30);
	play(5, false);
	check(starts == 1 && counting, "a new game can start at 30");
	rate->judged = 0;
	play(1, false);
	check(!counting && stops == 1, "leaving Auto restores profiling");
	autorate_end();

	gpu = -1;
	start(30);
	play(70, false);
	check(!rate->limit && changes == 1 && !counting, "a minute of room climbs where the GPU's time is not known");
	autorate_end();
	return failures ? 1 : 0;
}
