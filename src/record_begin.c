/* SPDX-License-Identifier: GPL-3.0-only */
/* A recording begun from the screen, with no hold. See src/record.h. */
#include "record.h"

#include "ctl_channel.h"
#include "panel.h"
#include "platform.h"
#include "sysrec_screen.h"

#include <stdio.h>

static bool g_waits;   /* for the paused game or the port to go on */
static bool g_port;    /* the port's: portkeys begins it (PORT_MENU_RECORD) */
static bool g_shot;    /* a picture's own (record_shot) */
static long g_shot_ms;

void record_shot(long ms)
{
	g_shot = true;
	g_shot_ms = ms;
}

bool record_now(long *ms)
{
	*ms = g_shot ? g_shot_ms : sysrec_runs() ? sysrec_ms() : g_ctl_game.paused ? plat_resident_rec_ms() : -1;
	return g_shot ? g_shot_ms >= 0 : record_runs();
}

bool record_can_here(void)
{
	return g_shot || sysrec_can() || (g_ctl_game.paused && record_games_can());
}

bool record_begin(void)
{
	if (record_runs() || !record_can_here()) return false;
	if (g_port_menu) {
		g_waits = g_port = true;
		return true;
	}
	if (!g_ctl_game.paused) {
		sysrec_held();
		return true;
	}
	/* Diatom's to begin, or to hand on where it is the whole screen that is
	 * recorded for this game ("recwhole", as after a hold) */
	g_waits = plat_resident_begins() && plat_resident_line("SETREC\tbegin=1");
	if (!g_waits) {
		fprintf(stderr, "record: this Diatom cannot begin one from the pause\n");
		record_say_failed();
	}
	return g_waits;
}

bool record_waits(void)
{
	const bool was = g_waits;

	g_waits = false;
	return was;
}

bool record_port_asked(void) { return g_port; }
