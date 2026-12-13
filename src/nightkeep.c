/* SPDX-License-Identifier: GPL-3.0-only */
/* Night Mode's settings in the database. See src/nightkeep.h. */
#include "nightkeep.h"

#include <stdio.h>

#include "db.h"
#include "theme.h"

/* platform.h's, without its SDL: the kept settings on the display */
void plat_night(const struct night_cfg *n);
/* src/fnswitch.h's: the FN switch holds Night Mode on */
bool fns_night_held(void);

night_cfg night_load(void)
{
	night_cfg n = night_default();
	char w[16];

	db_get_str(db_dev(), "night.mode", w, sizeof w, night_mode_id(NIGHT_OFF));
	n.mode = night_mode_parse(w);
	n.warmth = db_get_int(db_dev(), "night.warmth", NIGHT_WARMTH_DEFAULT);
	n.from = db_get_int(db_dev(), "night.from", NIGHT_FROM_DEFAULT);
	n.until = db_get_int(db_dev(), "night.until", NIGHT_UNTIL_DEFAULT);
	night_cfg_clamp(&n);
	return n;
}

void night_theme_hours(const night_cfg *in)
{
	night_cfg n = *in;

	night_cfg_clamp(&n);
	theme_set_hours(n.until, n.from);
}

void night_keep(const night_cfg *in)
{
	night_cfg n = *in;

	night_cfg_clamp(&n);
	db_set_str(db_dev(), "night.mode", night_mode_id(n.mode));
	db_set_int(db_dev(), "night.warmth", n.warmth);
	db_set_int(db_dev(), "night.from", n.from);
	db_set_int(db_dev(), "night.until", n.until);
	{
		/* Kept as chosen, and shown On while the FN switch holds Night
		 * Mode (src/fnswitch.h): a warmth chosen then shows at once */
		night_cfg shown = n;

		if (fns_night_held()) shown.mode = NIGHT_ON;
		plat_night(&shown);
	}
	night_theme_hours(&n);
}

void night_migrate_db(void)
{
	db *d = db_dev();
	char ap[16];
	bool have_ap, have_light, have_dark;
	night_migration m;

	if (!d || db_get_int(d, AUTO_MIGRATED_KEY, 0) == 1) return;
	have_ap = db_has(d, "appearance");
	have_light = db_has(d, "auto.light");
	have_dark = db_has(d, "auto.dark");
	db_get_str(d, "appearance", ap, sizeof ap, "");
	m = night_migrate(have_ap ? ap : NULL, have_light, db_get_int(d, "auto.light", -1),
	                  have_dark, db_get_int(d, "auto.dark", -1),
	                  db_has(d, "night.from") || db_has(d, "night.until"));
	if (m.hours) {
		db_set_int(d, "night.from", m.from);
		db_set_int(d, "night.until", m.until);
		fprintf(stderr, "night: Auto's hours kept as Night Hours, %02d:%02d to %02d:%02d\n",
		        m.from / 60, m.from % 60, m.until / 60, m.until % 60);
	}
	if (m.drop_auto) {
		db_del(d, "auto.light");
		db_del(d, "auto.dark");
	}
	db_set_str(d, AUTO_MIGRATED_KEY, "1");
}
