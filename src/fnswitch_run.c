/* SPDX-License-Identifier: GPL-3.0-only */
/* The FN switch on the launcher's side: the job kept in the device database,
 * the switch read, and each job's effect (src/fnswitch.h). */
#include "fnswitch.h"

#include <stdio.h>

#include "db.h"
#include "device.h"       /* plat_resident_tell */
#include "nightkeep.h"
#include "platform.h"
#include "sidelights.h"
#include "wifi.h"

/* The job the switch holds now. Not known until the first reading: then
 * the switch's position is acted on as if it had just been flipped there,
 * so what a launcher before this one, or a port, left behind is put right
 * (fns_step) */
static fns_job g_held = FNS_JOBS;
/* The job chosen, read once and kept by fns_job_set */
static fns_job g_job = FNS_JOBS;
static int g_on = -1;

fns_job fns_job_get(void)
{
	char w[16];

	if (!plat_has_fn_switch()) return FNS_NOTHING;
	if (g_job == FNS_JOBS) {
		db_get_str(db_dev(), FNS_KEY, w, sizeof w, "");
		g_job = fns_job_parse(w, (fns_job)plat_fn_switch_job());
	}
	return g_job;
}

fns_caps fns_caps_here(void)
{
	return (fns_caps){ .night = plat_night_here(), .lights = plat_side_light_parts() != 0,
	                   .wifi = plat_has_wifi() };
}

bool fns_mute_held(void)  { return g_held == FNS_MUTE; }
bool fns_ffwd_held(void)  { return g_held == FNS_FFWD; }
bool fns_night_held(void) { return g_held == FNS_NIGHT; }

/* One job's effect, `on` taking it and !on letting go of it. Mute is the
 * device's own poll, which follows fns_mute_held. */
static void act(fns_job j, bool on)
{
	switch (j) {
	case FNS_FFWD:
		/* Over the game that runs; the next RUN says it too
		 * (src/resident.c), and Diatom starts every game at 1x */
		plat_resident_tell("SETFFWD\ton=%d", on ? 1 : 0);
		break;
	case FNS_NIGHT: {
		night_cfg n = night_load();

		if (on) n.mode = NIGHT_ON;
		plat_night(&n);
		/* And a game that runs reads the file again: it read it as it
		 * took the display */
		plat_resident_tell("SETSCREEN");
		break;
	}
	case FNS_LIGHTS:
		plat_side_lights_say(on ? SIDE_LIGHTS_DARK_ON : SIDE_LIGHTS_DARK_OFF);
		break;
	case FNS_WIFI:
		/* Off at once; back on only where Wi-Fi was on (its own row's
		 * setting, which launch.sh reads at the start too) */
		if (on) wifi_turn(false);
		else if (db_get_int(db_dev(), "wifi", 0) == 1) wifi_turn(true);
		break;
	case FNS_MUTE: case FNS_NOTHING: case FNS_JOBS:
		break;
	}
}

/* The position or the job changed: the old job let go of, the new taken */
static bool move(int on, fns_job job)
{
	fns_job drop, take, was = g_held;

	g_held = fns_step(was, on, job, &drop, &take);
	if (drop == FNS_NOTHING && take == FNS_NOTHING && was != FNS_JOBS) return false;
	if (drop != FNS_NOTHING) act(drop, false);
	if (take != FNS_NOTHING) act(take, true);
	fprintf(stderr, "fnswitch: the switch %s, %s%s\n", on ? "on" : "off", fns_job_id(job),
	        g_held == FNS_NOTHING ? "" : " held");
	return true;
}

bool fns_poll(bool own_volume)
{
	bool moved = false;
	int on;

	if (!plat_has_fn_switch()) return false;
	on = plat_fn_switch();
	if (on >= 0 && (on != g_on || g_held == FNS_JOBS)) {
		g_on = on;
		moved = move(on, fns_job_get());
	}
	/* The mute after the hold moved, so a flip mutes on the same frame */
	if (plat_mute_poll(own_volume)) moved = true;
	return moved;
}

void fns_job_set(fns_job j)
{
	if (!plat_has_fn_switch() || (unsigned)j >= FNS_JOBS) return;
	g_job = j;
	db_set_str(db_dev(), FNS_KEY, fns_job_id(j));
	/* launch.sh reads it before the launcher exists: Wi-Fi Off held at the
	 * start brings no Wi-Fi up (sd/brick/device.sh) */
	db_write_boot_env();
	if (g_on >= 0) move(g_on, j);
	plat_mute_poll(true);
}
