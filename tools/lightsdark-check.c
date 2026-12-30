/* SPDX-License-Identifier: GPL-3.0-only */
/* Every LED light dark at once (src/lightsdark.h), with the FN switch that
 * holds it (src/fnswitch_run.c) on a switch, a database and a gauge of this
 * file's: kept from a press and said again at a start, what the switch does
 * over it and leaves behind, and no dark on a handheld whose one light has
 * none. No SDL, no device. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../src/db.h"
#include "../src/device.h"
#include "../src/fnswitch.h"
#include "../src/lightsdark.h"
#include "../src/nightkeep.h"
#include "../src/platform.h"
#include "../src/sidelights.h"
#include "../src/wifi.h"

static int checks, fails;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("  FAIL %s\n", what);
	}
}

/* ---- the handheld -------------------------------------------------------- */

static unsigned parts = LIGHTS_ALL;
static bool one_light;
static bool tree_dark;
static int sw = -1, kept, writes;
static char job[16], said[64];
static int says;
static bool card_full;
static char file[64];

db *db_dev(void) { return NULL; }
int db_get_int(db *d, const char *key, int fallback)
{
	(void)d;
	return strcmp(key, LIGHTS_DARK_KEY) ? fallback : kept;
}
bool db_set_int(db *d, const char *key, int v)
{
	(void)d;
	if (strcmp(key, LIGHTS_DARK_KEY) || card_full) return false;
	kept = v;
	writes++;
	return true;
}
bool db_get_str(db *d, const char *key, char *out, size_t n, const char *fallback)
{
	(void)d;
	snprintf(out, n, "%s", !strcmp(key, FNS_KEY) && job[0] ? job : fallback);
	return job[0] != 0;
}
bool db_set_str(db *d, const char *key, const char *v)
{
	(void)d;
	if (strcmp(key, FNS_KEY)) return false;
	snprintf(job, sizeof job, "%s", v);
	return true;
}
bool db_write_boot_env(void) { return true; }

unsigned plat_side_light_parts(void) { return parts; }
bool plat_one_light(void) { return one_light; }
bool side_one_read(const char *root, side_one *out)
{
	(void)root;
	*out = (side_one){ .high = 1, .low = tree_dark ? 0 : 2, .dark = tree_dark };
	return true;
}
void plat_side_lights_say(const char *line)
{
	snprintf(said, sizeof said, "%s", line);
	says++;
}
bool plat_has_fn_switch(void) { return true; }
int plat_fn_switch(void) { return sw; }
int plat_fn_switch_job(void) { return FNS_LIGHTS; }
bool plat_mute_poll(bool own_volume) { (void)own_volume; return false; }
bool plat_night_here(void) { return true; }
void plat_night(const night_cfg *n) { (void)n; }
bool plat_has_wifi(void) { return true; }
bool plat_resident_tell(const char *fmt, ...) { (void)fmt; return true; }
night_cfg night_load(void) { return (night_cfg){ 0 }; }
void wifi_turn(bool on) { (void)on; }
bool hotspot_restore_wifi(bool on) { (void)on; return false; }

/* The file a gauge that starts again reads: this check's own */
const char *plat_flag(const char *path)
{
	(void)path;
	return file;
}
static bool noted(void) { return access(file, F_OK) == 0; }

/* Said since the last flip or press, and the file of the same state */
static bool told(const char *line) { return !strcmp(said, line) && noted() == !strcmp(line, SIDE_LIGHTS_DARK_ON); }

/* The launcher's start, or its second after a port: this file is one run, so
 * the start is said again over what is kept */
static void flip(int to)
{
	said[0] = '\0';
	sw = to;
	fns_poll(true);
}

int main(int argc, char **argv)
{
	int n;

	snprintf(file, sizeof file, "/tmp/lightsdark-check-%ld", (long)getpid());
	/* The one light whose tree says it goes dark, in a run of its own: the
	 * tree is read once */
	if (argc > 1 && !strcmp(argv[1], "one")) {
		one_light = tree_dark = true;
		ck(side_lights_dark_can() && side_lights_dark_set(true) && side_lights_dark() && told(SIDE_LIGHTS_DARK_ON),
		   "one light that goes dark: offered, and dark");
		ck(side_lights_dark_set(false) && told(SIDE_LIGHTS_DARK_OFF), "and lit again");
		unlink(file);
		printf("lightsdark: %d checks on one light, %d failed\n", checks, fails);
		return fails != 0;
	}
	printf("a press:\n");
	ck(side_lights_dark_can() && !side_lights_dark(), "lights that go dark, and lit on a new card");
	side_lights_dark_start();
	ck(!says, "a start with nothing kept says nothing");
	ck(side_lights_dark_set(true) && side_lights_dark() && told(SIDE_LIGHTS_DARK_ON), "dark, and the gauge told");
	ck(kept == 1 && writes == 1, "kept in the device's database");
	n = says;
	ck(side_lights_dark_set(true) && writes == 1 && says == n, "asked again: nothing written or said");
	said[0] = '\0';
	side_lights_dark_start();
	ck(told(SIDE_LIGHTS_DARK_ON), "the next start says it again, to a gauge that forgot");

	printf("the switch over it:\n");
	flip(0);
	ck(side_lights_dark() && told(SIDE_LIGHTS_DARK_ON), "a start with the switch off leaves them dark");
	flip(1);
	ck(side_lights_dark() && side_lights_dark_held() && told(SIDE_LIGHTS_DARK_ON), "on: dark, and held");
	flip(0);
	ck(side_lights_dark() && !side_lights_dark_held() && told(SIDE_LIGHTS_DARK_ON), "off: dark still, as they were");
	ck(side_lights_dark_set(false) && !side_lights_dark() && kept == 0 && told(SIDE_LIGHTS_DARK_OFF),
	   "a press lights them, kept");
	/* The card did not keep a dark that the gauge was told of */
	{
		FILE *f = fopen(file, "w");

		if (f) fclose(f);
	}
	side_lights_dark_start();
	ck(told(SIDE_LIGHTS_DARK_OFF), "a start that is lit, with a file that says dark: the gauge told");
	ck(side_lights_dark_set(true), "dark again");
	side_lights_dark_end();
	ck(!side_lights_dark() && kept == 0 && told(SIDE_LIGHTS_DARK_OFF), "a light changed on the page: lit, kept");
	n = says;
	side_lights_dark_end();
	ck(says == n, "another one: nothing more to say");
	ck(side_lights_dark_set(true), "dark again, and the switch on over it");
	flip(1);
	n = says;
	side_lights_dark_end();
	ck(side_lights_dark() && kept == 0 && says == n, "a light changed under the switch: dark still, the press's dark over");
	flip(0);
	ck(!side_lights_dark() && told(SIDE_LIGHTS_DARK_OFF), "so the switch off lights them");
	card_full = true;
	ck(side_lights_dark_set(true) && side_lights_dark() && !kept && told(SIDE_LIGHTS_DARK_ON),
	   "a card that takes no write: dark all the same, until the restart");
	card_full = false;
	ck(side_lights_dark_set(false) && !noted(), "and lit again");
	flip(1);
	ck(side_lights_dark() && kept == 0 && told(SIDE_LIGHTS_DARK_ON), "on over lit ones: dark, and nothing kept of it");
	n = says;
	ck(!side_lights_dark_set(false) && side_lights_dark() && says == n, "a press cannot light what the switch holds");
	ck(side_lights_dark_set(true) && kept == 0, "nor keep its dark for later");
	flip(0);
	ck(!side_lights_dark() && told(SIDE_LIGHTS_DARK_OFF), "off: lit again");
	flip(1);
	fns_job_set(FNS_NOTHING);
	ck(!side_lights_dark() && !side_lights_dark_held() && told(SIDE_LIGHTS_DARK_OFF),
	   "another job for the switch while it holds them: lit");

	printf("a handheld with no dark:\n");
	one_light = true;
	n = says;
	ck(!side_lights_dark_can() && !side_lights_dark_set(true) && !side_lights_dark() && !kept && says == n,
	   "one light, never dark: refused, nothing kept or said");
	one_light = false;
	parts = 0;
	ck(!side_lights_dark_can() && !side_lights_dark_set(true) && !kept && says == n, "no lights: the same");

	unlink(file);
	if (fails) {
		printf("lightsdark: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("lightsdark: %d checks passed\n", checks);
	return 0;
}
