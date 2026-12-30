/* The PSP's Frame Rate on Auto: the rule. See framerate.h. */
#include "framerate.h"

#include <stdlib.h>
#include <string.h>

/* The share of a pair of pictures (one left out, one drawn) that the drawn
 * one takes, before this game has shown it: Tekken 6's is 0.62 (17.5 of
 * 28.4 ms) */
#define DRAWN_SHARE 0.70

static void second_new(framerate *f)
{
	f->wall = f->sound = f->still = f->paired = 0.0;
	f->turns = f->flips = f->undrawn = f->limited = f->n = 0;
}

void framerate_begin(framerate *f, int rate, double period_us, bool own_wait)
{
	memset(f, 0, sizeof *f);
	f->rate = rate == 30 ? 30 : 60;
	f->period_us = period_us;
	f->own_wait = own_wait;
	f->why = "";
	f->up = -FR_FAIL_S;
	f->wait = FR_HALVED_S;
	f->settle = FR_SETTLE_S;
}

void framerate_pause(framerate *f) { second_new(f); }

void framerate_moved(framerate *f)
{
	second_new(f);
	f->bad = f->slow = 0;
	f->room = 0.0;
	f->halved = 0;
	f->settle = f->t + FR_SETTLE_S;
}

bool framerate_turn(framerate *f, const fr_turn *t)
{
	const bool still = t->sound_us > FR_STILL * f->period_us;
	const bool paired = t->limited && !still;
	double w = t->busy_us;

	if (t->wall_us > FR_STALL_US) { second_new(f); return false; }
	if (f->rate == 60) {
		/* What a drawn picture costs beside one left out, for later */
		if (t->undrawn) f->pair = f->pair > 0 ? f->pair + (w - f->pair) / 20 : w;
		else            f->drawn = f->drawn > 0 ? f->drawn + (w - f->drawn) / 20 : w;
	} else if (paired) {
		double share = f->pair > 0 && f->drawn > 0 ? f->drawn / f->pair : DRAWN_SHARE;

		w *= share < 0.5 ? 0.5 : share > 1.0 ? 1.0 : share;
	}
	f->turns++;
	f->flips += t->undrawn ? 2 : 1;
	f->undrawn += t->undrawn;
	f->limited += paired;
	if (still) f->still += t->sound_us;
	if (paired) f->paired += t->sound_us;
	f->wall += t->wall_us;
	f->sound += t->sound_us;
	if (f->n < FR_WORKS) f->work[f->n++] = (float)w;
	return f->wall >= 1e6;
}

static int smaller(const void *a, const void *b)
{
	const float x = *(const float *)a, y = *(const float *)b;

	return (x > y) - (x < y);
}

static bool to(framerate *f, int rate, const char *why)
{
	f->rate = rate;
	f->why = why;
	f->bad = f->slow = 0;
	f->room = 0.0;
	f->halved = 0;
	return true;
}

static int ones(unsigned v) { int n = 0; for (; v; v &= v - 1) n++; return n; }

static bool up(framerate *f, bool climbed, const char *why)
{
	f->up = f->t;
	f->climbed = climbed;
	return to(f, 60, why);
}

static bool down(framerate *f, const char *why)
{
	const double held = f->t - f->up;

	if (held < FR_FAIL_S) {
		if (f->climbed) f->stay = true;
		f->wait = f->wait * FR_AGAIN < FR_WAIT_S ? f->wait * FR_AGAIN : FR_WAIT_S;
	} else if (held >= FR_HELD_S && f->climbs) f->climbs--;
	return to(f, 30, why);
}

/* A second of the game's own 30 is no trouble, and parts what came before it
 * from what comes after: slow seconds minutes apart are not in a row */
static bool judge_60(framerate *f, double speed)
{
	const bool own = f->flips * 1e6 / f->sound <= FR_OWN_FPS;
	const bool slow = !own && speed < FR_SLOW_SPEED;
	const bool bad = !own && (speed < FR_BAD_SPEED || f->undrawn >= FR_BAD_SHARE * f->flips);

	f->bad = (f->bad << 1 | bad) & ((1u << FR_BAD_OF) - 1);
	f->slow = (f->slow << 1 | slow) & ((1u << FR_SLOW) - 1);
	if (ones(f->slow) >= FR_SLOW) return down(f, "too slow at up to 60");
	if (ones(f->bad) >= FR_BAD) return down(f, "too few pictures at up to 60");
	return false;
}

/* judge_60 leaves a game of its own 30 alone, and so must the limit. Told
 * from the sound, which is the game's time, so a slow handheld changes
 * nothing in it. A second that stands still for half of it says nothing */
static bool halved(framerate *f)
{
	const double moving = f->sound - f->still;

	if (moving < f->still) return false;
	if (f->paired >= FR_HALVED * moving && 2e6 * f->limited / f->paired <= FR_OWN_FPS) f->halved++;
	else f->halved = f->halved > FR_HALVED_S ? f->halved - FR_HALVED_S : 0;
	return f->halved >= f->wait;
}

static bool judge_30(framerate *f, double speed, double gpu_us)
{
	const double room = FR_ROOM * f->period_us, light = FR_LIGHT * f->period_us;
	/* Where the kernel does not say what the GPU did, the climb goes by the
	 * CPU's time and by even pictures at full speed, which prove 30, not 60.
	 * The limit makes that safe: a GPU that cannot keep 60 shows it within
	 * seconds, and a climb that fails so soon is the last (FR_FAIL_S). So such
	 * a game has one try a play */
	const double gpu = gpu_us < 0 ? 0.0 : gpu_us / f->turns;
	double work;

	/* No climb, and not counted as one: at up to 60 it is not judged */
	if (halved(f)) return up(f, false, "the game shows 30 or fewer by itself");
	if (!framerate_can_climb(f) || !f->n) return false;
	/* A 30 that is the game's own there (a film between two scenes), or a
	 * still screen: the limit left nothing out, and it says nothing of the
	 * 60's */
	if (!f->own_wait && !f->limited) return false;
	qsort(f->work, (size_t)f->n, sizeof f->work[0], smaller);
	work = f->work[(int)(f->n * 0.9)];
	if (f->undrawn || speed < 0.97 || work > room || gpu > room) {
		f->room = 0.0;
		return false;
	}
	if (f->own_wait && work < light && gpu < light) return false;
	f->room += f->wall / 1e6;
	if (f->room < FR_UP_S) return false;
	f->climbs++;
	return up(f, true, "room for 60 for a minute");
}

bool framerate_second(framerate *f, double gpu_us)
{
	bool changed = false;

	f->t += f->wall / 1e6;
	if (f->t > f->settle && f->sound > 0)
		changed = f->rate == 60 ? judge_60(f, f->sound / f->wall)
		                        : judge_30(f, f->sound / f->wall, gpu_us);
	second_new(f);
	return changed;
}
