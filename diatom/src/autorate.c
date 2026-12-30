/* Frame Rate on Auto in a running game. See autorate.h. */
#include "autorate.h"

#include <stdio.h>

#include "diatom.h"
#include "framerate.h"
#include "gpubusy.h"

static diatom_rate g_shared;
static bool        g_asked;      /* this game's core asked for it */
static framerate   g_f;
static double      g_period_us;
static int         g_start = 60;
static bool        g_on;         /* judging: the player's Frame Rate is Auto */
static uint32_t    g_left_out;
static bool        g_profiling, g_resume;

static uint32_t get(uint32_t *v) { return __atomic_load_n(v, __ATOMIC_RELAXED); }

diatom_rate *autorate_shared(void)
{
	g_asked = true;
	return &g_shared;
}

void autorate_load(int rate)
{
	g_asked = false;
	g_on = false;
	g_start = rate == 30 ? 30 : 60;
	__atomic_store_n(&g_shared.judged, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&g_shared.own_wait, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&g_shared.left_out, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&g_shared.limit, g_start == 30, __ATOMIC_RELAXED);
}

void autorate_begin(double fps)
{
	g_period_us = fps > 0 ? 1e6 / fps : 1e6 / 60;
	g_on = false;
}

/* A drop uses only speed and skipped pictures. Keep the kernel's profiling
 * switch and the walk over /proc/self/fd for a possible climb from 30. */
static void profile(bool on)
{
	if (on == g_profiling) return;
	g_profiling = on;
	if (on) {
		gpubusy_begin();
		(void)gpubusy_take();
	} else gpubusy_end();
}

void autorate_end(void)
{
	profile(false);
	g_on = false;
	g_asked = false;
}

/* Auto picked, or left, in a running game: judged from its start again, at
 * the rate it was at */
static bool judging(void)
{
	const bool on = g_asked && get(&g_shared.judged);

	if (on == g_on) return on;
	g_on = on;
	if (!on) { profile(false); return false; }
	framerate_begin(&g_f, get(&g_shared.limit) ? 30 : 60, g_period_us, get(&g_shared.own_wait));
	g_left_out = get(&g_shared.left_out);
	g_resume = false;
	profile(framerate_can_climb(&g_f));
	printf("diatom: frame rate: Auto, from %s\n", g_f.rate == 30 ? "30" : "up to 60");
	return true;
}

void autorate_turn(double wall_us, double busy_us, double sound_us, bool undrawn)
{
	fr_turn t = { .wall_us = wall_us, .busy_us = busy_us, .sound_us = sound_us, .undrawn = undrawn };
	uint32_t left;

	if (!judging()) return;
	g_f.own_wait = get(&g_shared.own_wait);
	left = get(&g_shared.left_out);
	/* The fast turns made pictures, too. Start both counts together
	 * after the gap. The first sample is the new baseline, not a turn
	 * we can judge against work done before it. */
	if (g_resume) {
		g_resume = false;
		g_left_out = left;
		if (g_profiling) {
			(void)gpubusy_take();
			return;
		}
	}
	t.limited = (int)(left - g_left_out);
	g_left_out = left;
	if (!framerate_turn(&g_f, &t)) return;
	if (!framerate_second(&g_f, g_profiling ? gpubusy_take() : -1.0)) return;
	profile(framerate_can_climb(&g_f));
	__atomic_store_n(&g_shared.limit, g_f.rate == 30, __ATOMIC_RELAXED);
	printf("diatom: frame rate: at %.0f s, from %d to %d: %s\n",
	       g_f.t, g_f.rate == 30 ? 60 : 30, g_f.rate, g_f.why);
	diatom_proto_send("RATE\tfps=%d", g_f.rate);
}

void autorate_pause(void)
{
	if (!g_on) return;
	framerate_pause(&g_f);
	g_resume = true;
}

void autorate_moved(void)
{
	if (!g_on) return;
	framerate_moved(&g_f);
	g_resume = true;
}
