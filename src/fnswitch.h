/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_FNSWITCH_H
#define ZYPEROS_FNSWITCH_H
/* The FN switch: a switch on the handheld with two positions, and the one
 * job MENU > System > FN Switch gives it (DESIGN.md 11.82). The TrimUI Brick's
 * and Brick Pro's side switch and the Smart Pro's switch on its bottom edge,
 * all PH19 (gpio243): the profile's fn_switch says a handheld has one, and
 * its fn_switch_job what it does on a new card.
 *
 *   Mute          every output silent, as the Brick's switch always was
 *   Fast Forward  a game at Fast Forward's speed (Diatom's SETFFWD)
 *   Night Mode    Night Mode on, whatever its own row says (plat_night)
 *   Lights Off    the LED lights dark, L2+R2 aside (the gauge's "dark")
 *   Wi-Fi Off     the radio off; back on after if Wi-Fi was on (its
 *                 setting, the device database's "wifi")
 *   Nothing       the switch does nothing
 *
 * The job holds while the switch is on, and the switch is read where the
 * mute switch always was: once a frame on every screen, and every 100 ms
 * while a game runs (src/resident.c). So it acts on the position at the
 * start and at each flip, and a job changed in MENU with the switch on
 * lets go of the old one and takes the new one at once. The handheld's own
 * file reads the position (plat_fn_switch); what it means is decided here,
 * in shared code, so a new handheld with a switch gives its reading and
 * its profile's two fields and nothing else. Its mute stays its own (the
 * codec is the device's): plat_mute_poll asks fns_mute_held.
 *
 * TrimUI's own system does the same with its switch: a daemon reads the
 * pin and runs the action the player picked for it, one way at each change
 * (an LED off, quiet, silent, a CPU mode, a turbo button).
 *
 * Over a port the launcher is not running: portkeys honours Mute (it reads
 * the job from the database as it starts, tools/pkdev_brick.c), and the other
 * jobs keep the state they had as the port started until the launcher is
 * back, which reads the switch again.
 *
 * The words, the names and the decisions are pure (fnswitch.c), so
 * tools/fnswitch-check.c holds them on the host; the database, the poll and
 * the jobs' effects are fnswitch_run.c's. */
#include <stdbool.h>
#include <string.h>

typedef enum {
	FNS_MUTE,
	FNS_FFWD,
	FNS_NIGHT,
	FNS_LIGHTS,
	FNS_WIFI,
	FNS_NOTHING,
	FNS_JOBS
} fns_job;

/* The device database's key, and its words in fns_job's order */
#define FNS_KEY "fnswitch"

static inline const char *fns_job_id(fns_job j)
{
	static const char *const ids[FNS_JOBS] = { "mute", "ffwd", "night", "lightsoff", "wifioff", "nothing" };

	return (unsigned)j < FNS_JOBS ? ids[j] : "nothing";
}

/* `id` as a job; `fallback` for NULL, "" or a word this release does not
 * know (a newer release's job read by an older one) */
static inline fns_job fns_job_parse(const char *id, fns_job fallback)
{
	int j;

	if (id && id[0])
		for (j = 0; j < FNS_JOBS; j++)
			if (!strcmp(id, fns_job_id((fns_job)j))) return (fns_job)j;
	return fallback;
}

/* ---- pure: fnswitch.c ------------------------------------------------------ */

/* What the handheld can do, for which jobs MENU offers: Mute where the
 * switch is (every handheld with one mutes), Fast Forward always (Diatom's),
 * Night Mode where the display has a table (plat_night_here), Lights Off
 * where there are lights (plat_side_light_parts), Wi-Fi Off where there is
 * a radio (plat_has_wifi), Nothing always */
typedef struct {
	bool night, lights, wifi;
} fns_caps;

bool fns_offered(fns_job j, fns_caps c);
/* The jobs MENU lists, in fns_job's order: their number, into out */
int fns_jobs_offered(fns_caps c, fns_job *out);

/* Its name in the list and as the row's value; and its note, the list's
 * line for the choice under the cursor */
const char *fns_job_name(fns_job j);
const char *fns_job_note(fns_job j);

/* One step of the switch: the job that holds now (`held`, FNS_NOTHING for
 * none, FNS_JOBS before the first reading), the switch's position read
 * (`on`: 1 on, 0 off, -1 not read, which changes nothing) and the job
 * chosen (`job`). The job to let go of (*drop) and the one to take (*take),
 * FNS_NOTHING for none of either; the new held job is the answer. The first
 * reading acts as a flip to where the switch is: the job taken when on, let
 * go of when off, so a start puts right what was left before it. Mute is a
 * job like the others here, its effect the device's (fns_mute_held). */
fns_job fns_step(fns_job held, int on, fns_job job, fns_job *drop, fns_job *take);

/* ---- the launcher's: fnswitch_run.c ---------------------------------------- */

/* The job chosen: the device database's FNS_KEY, else the profile's
 * fn_switch_job; FNS_NOTHING where the handheld has no switch */
fns_job fns_job_get(void);
/* Chosen in MENU: kept, and the switch's hold moved to it at once */
void fns_job_set(fns_job j);

/* The handheld's capabilities, as fns_offered takes them */
fns_caps fns_caps_here(void);

/* Read the switch and act on a change: once a frame on the launcher's
 * screens (`own_volume` true) and every turn of the game's wait (false,
 * Diatom owns the level then). The mute is the device's plat_mute_poll,
 * called from here with the same flag. True on the call the position or
 * the job changed. Nothing where there is no switch. */
bool fns_poll(bool own_volume);

/* The switch holds Mute now: the device's mute follows this */
bool fns_mute_held(void);
/* The switch holds Fast Forward now: RUN's SETFFWD (src/resident.c) */
bool fns_ffwd_held(void);
/* The switch holds Night Mode now: n as the display shows it (Night Mode
 * On while it does), for plat_night */
bool fns_night_held(void);

#endif
