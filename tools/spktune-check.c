/* SPDX-License-Identifier: GPL-3.0-only */
/* Improved Speaker's setting and whose sound it is (src/spktune.c, built in
 * here), with the store's four calls beside it so that one can fail, and
 * tune_tell as src/aout_route.c has it (tune_tell.inc, taken out by
 * mk/checks/check-spktune.mk). The profiles are res/speaker's, the shared file
 * is a scratch one. No device, no sound. */
#include "../src/spktune.c"

#include "../src/audioout.h"
#include "../src/eq.h"

static int fails, checks;
static void ck(bool ok, const char *what)
{
	checks++;
	if (!ok) { fails++; printf("  FAIL %s\n", what); }
}

/* The card: one key's value, and whether it takes a write */
static char kept[8];
static bool full;
static int  a_db;

db *db_dev(void) { return (db *)&a_db; }
bool db_get_str(db *d, const char *key, char *out, size_t n, const char *fallback)
{
	(void)d;
	(void)fallback;
	if (strcmp(key, "speaker.tune") || !kept[0]) return false;
	snprintf(out, n, "%s", kept);
	return true;
}
bool db_set_str(db *d, const char *key, const char *val)
{
	(void)d;
	if (full || strcmp(key, "speaker.tune")) return false;
	snprintf(kept, sizeof kept, "%s", val);
	return true;
}
bool db_del(db *d, const char *key)
{
	(void)d;
	if (full || strcmp(key, "speaker.tune")) return false;
	kept[0] = '\0';
	return true;
}

/* What aout_route.c's tune_tell asks */
static unsigned g_port_levels;
static bool     unread;
bool plat_headphones_unread(void) { return unread; }
#include "tune_tell.inc"

/* What the output does with the sound: tuned, or as it came */
static bool tuned(void)
{
	tune_params p;
	uint32_t seen = 1, held = 2;

	return tune_share_take(g_share, &seen, &held, false, &p) && p.on;
}

static bool start(const char *id)
{
	spktune_init(".", id);
	return spktune_on();
}

int main(void)
{
	static const char *const with[] = { "smartpro", "rg35xxsp" };
	char file[] = "/tmp/spktune-check-XXXXXX";
	aout_state s = { 0 };
	int fd = mkstemp(file);

	if (fd < 0) { perror(file); return 1; }
	close(fd);
	setenv("ZYPEROS_EQTUNE_FILE", file, 1);

	for (size_t i = 0; i < 2; i++) {
		kept[0] = '\0';
		full = false;
		/* A new card and one from a ZyperOS before this both have no key */
		ck(!start(with[i]) && spktune_here() && !tuned(), "no key: the row is there, Off, and nothing is tuned");
		ck(spktune_set(true) && spktune_on() && tuned(), "turned on: On, and tuned");
		ck(start(with[i]) && tuned(), "and On at the next start");
		ck(spktune_set(false) && !spktune_on() && !tuned(), "turned off: Off, and not tuned");
		ck(!start(with[i]) && !kept[0], "and Off at the next start, with no key left");

		/* A card that does not take the change */
		full = true;
		ck(!spktune_set(true) && !spktune_on() && !tuned(), "On that was not kept is said, and stays Off");
		full = false;
		spktune_set(true);
		full = true;
		ck(!spktune_set(false) && spktune_on() && tuned(), "Off that was not kept is said, and stays On");
		full = false;
		ck(start(with[i]) == true, "as the next start has it");
	}

	/* On, by where the sound goes */
	s.policy = AOUT_AUTO;
	tune_tell(&s);
	ck(tuned(), "the speaker, its jack read and empty: tuned");
	s.wired = true;
	tune_tell(&s);
	ck(!tuned(), "headphones in the jack: not tuned");
	s.wired = false;
	unread = true;
	tune_tell(&s);
	ck(!tuned(), "a jack with no answer may have headphones in it: not tuned");
	/* Beside a port nothing here has the jack open; portkeys holds it */
	g_port_levels = EQ_PORT_VALID | 9;
	tune_tell(&s);
	ck(tuned(), "beside a port the word is portkeys', not this program's");
	g_port_levels = 0;
	unread = false;
	tune_tell(&s);
	ck(tuned(), "and read again: tuned");
	s.usb = true;
	tune_tell(&s);
	ck(!tuned(), "a USB-C adapter: not tuned");

	/* A handheld nobody made a tuning for */
	ck(!start("pixel2") && !spktune_here() && !spktune_set(true), "no profile: no row, and nothing to set");

	unlink(file);
	if (fails) { printf("spktune: %d of %d failed\n", fails, checks); return 1; }
	printf("spktune: %d checks passed\n", checks);
	return 0;
}
