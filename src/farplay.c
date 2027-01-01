/* SPDX-License-Identifier: GPL-3.0-only */
/* See farplay.h. */
#include "farplay.h"

#include "farvid.h"
#include "mp4c.h"
#include "platform.h"

#include <stdio.h>
#include <string.h>

/* `held` for want of more of it, or let `go` again and not told yet, and
 * whether it `stood` since; `still` by A until it is heard to stand, and
 * whether it was `told` to; and it `waits`, not here to play, since when */
static struct {
	bool on, held, go, stood, still, told, waits;
	double len;
	unsigned wait_at;
} f;

/* A's hold: true while it is on its way */
static bool stands_soon(const mu_now *n)
{
	if (!f.still) return false;
	/* One that is not open yet takes it at once, and opens without a sound */
	if (!f.told && (mp4c_opening() || (!mp4c_waiting() && n->state == MU_PLAYING))) {
		mp4c_toggle();
		f.told = true;
	} else if (!mp4c_waiting() && n->state != MU_PLAYING) {
		f.still = f.told = false;
	}
	return f.still;
}

static void tick(void)
{
	const mu_now *n = mp4c_now();
	bool lack, stands;

	if (!f.on || farvid_now() == FARVID_TIMEOUT) return;
	if (stands_soon(n)) {
		f.waits = false;
		farvid_playback(true, false);
		return;
	}
	lack = farvid_short(n->len > 0 ? n->len : f.len, f.held);
	if ((f.held || f.go) && !mp4c_waiting()) {
		/* Another key than the player's let go of it: the headset's */
		if (f.stood && n->state == MU_PLAYING) f.held = f.go = false;
		f.stood = n->state == MU_PAUSED;
	}
	if (f.held && !lack && !farvid_waits()) {
		f.held = false;
		f.go = true;
	} else if (!f.held && !f.go && lack && n->state == MU_PLAYING && !mp4c_waiting()) {
		mp4c_toggle();
		f.held = true;
		f.stood = false;
		fprintf(stderr, "mp4: the video waits for the server\n");
	}
	if (f.go && n->state == MU_PAUSED && !mp4c_waiting()) {
		mp4c_toggle();
		f.go = false;
	}
	/* The transfer's deadline rests for a hold of the player's own alone: a
	 * RESUME that has no answer yet still reads as paused */
	stands = !f.held && !f.go && !mp4c_waiting() && n->state == MU_PAUSED;
	farvid_playback(stands, f.held);
	/* A jump to a place that has not come says nothing until it is there */
	if (stands || (!f.held && !mp4c_waiting() && !farvid_waits())) f.waits = false;
	else if (!f.waits) { f.waits = true; f.wait_at = plat_now_ms(); }
}

void farplay_begin(double len)
{
	memset(&f, 0, sizeof f);
	f.on = true;
	f.len = len;
	mp4c_polled_by(tick);
}

void farplay_end(void)
{
	memset(&f, 0, sizeof f);
	mp4c_polled_by(NULL);
}

bool farplay_on(void) { return f.on; }

bool farplay_moves(void)
{
	return !f.still && (f.held || f.go || mp4c_to_play() || (mp4c_named() && mp4c_waiting()));
}

void farplay_hold(void)
{
	if (!farplay_moves()) return;
	f.still = true;
	/* Held for want of more, it was told already */
	f.told = f.held || f.go;
	f.held = f.go = false;
}

void farplay_go(void)
{
	if (farplay_moves()) return;
	if (!f.still) { mp4c_toggle(); return; }
	/* After the PAUSE, if that is on its way */
	f.go = f.told;
	f.stood = f.still = f.told = false;
}

unsigned farplay_waits(void)
{
	const unsigned since = plat_now_ms() - f.wait_at;

	return !f.waits ? 0 : since ? since : 1;
}

void farplay_shot(unsigned waits)
{
	memset(&f, 0, sizeof f);
	f.on = f.held = f.waits = true;
	f.wait_at = plat_now_ms() - waits;
}
