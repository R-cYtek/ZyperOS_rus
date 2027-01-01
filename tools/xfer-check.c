/* SPDX-License-Identifier: GPL-3.0-only */
/* Can the browser get out of the roots?
 *
 *     make check-xfer
 *
 * Hare puts a file manager on the LAN. Everything else in it is a
 * convenience; this is the part that decides whether a stranger on the same
 * Wi-Fi can write to /mnt/SDCARD/ZyperOS/zyperos.elf. So the escapes get
 * written down as cases, including the ones that only work against a
 * plausible-looking implementation:
 *
 *   - "..", in front, in the middle, at the end
 *   - "..", percent-encoded, which beats a check that runs before decoding
 *   - a decoder that passes malformed escapes through as literals, which
 *     turns "%2%65" into "." for whoever decodes next
 *   - "a/../../b", which beats a check that only looks at the first component
 *   - an embedded NUL, which truncates the path after it has been approved
 *
 * And the second card's place (xfer_set_card2), on a handheld with a slot
 * for one: no place where there is none, a place that reaches nothing while
 * the card is out, and inside the card only while it is in - its own
 * folder names, "..", and a link anywhere on the way, which an ext4 card can
 * have and the system card cannot.
 *
 * No device, no network, and no filesystem but for that last: a scratch
 * card of links. Every other answer is a string.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/xfer.h"

static int failures;

/* The second card's systems, as xfer_set_card2 asks: PlayStation's folder
 * by EmulationStation's name, or its own, in any case */
static bool card2_systems(const char *folder)
{
	return !strcasecmp(folder, "psx") || !strcasecmp(folder, "PS1");
}

/* The card's systems, as xfer_set_systems asks: NES and GBA, in any case */
static bool known_systems(const char *folder)
{
	return !strcasecmp(folder, "NES") || !strcasecmp(folder, "GBA");
}

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
			failures++;                                                       \
		}                                                                     \
	} while (0)

/* Refused. The message says what would have happened if it were not. */
static void deny(const char *req, const char *why)
{
	char out[XFER_PATH_MAX];

	if (xfer_resolve(req, out, sizeof out)) {
		printf("  FAIL: \"%s\" was allowed, and resolved to %s\n", req, out);
		printf("        %s\n", why);
		failures++;
	}
}

/* Allowed, and lands exactly where it should. */
static void allow(const char *req, const char *want)
{
	char out[XFER_PATH_MAX];

	if (!xfer_resolve(req, out, sizeof out)) {
		printf("  FAIL: \"%s\" was refused and should not have been\n", req);
		failures++;
		return;
	}
	if (strcmp(out, want)) {
		printf("  FAIL: \"%s\"\n        landed on %s\n        wanted   %s\n",
		       req, out, want);
		failures++;
	}
}

int main(void)
{
	char out[XFER_PATH_MAX];

	xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD",
	          "/mnt/SDCARD/.userdata/shared");

	printf("xfer: what the browser can reach\n");

	printf("  the roots:\n");
	CHECK(xfer_root_count() == 8, "expected 8 roots, got %d", xfer_root_count());
	CHECK(xfer_root_at(0) && !strcmp(xfer_root_at(0)->path, "/mnt/SDCARD/Roms"),
	      "roms root wrong: %s", xfer_root_at(0) ? xfer_root_at(0)->path : "(none)");
	CHECK(xfer_root_at(1) && !strcmp(xfer_root_at(1)->path, "/mnt/SDCARD/Music"),
	      "music root wrong: %s", xfer_root_at(1) ? xfer_root_at(1)->path : "(none)");
	CHECK(xfer_root_at(2) && !strcmp(xfer_root_at(2)->path, "/mnt/SDCARD/Audiobooks"),
	      "books root wrong: %s", xfer_root_at(2) ? xfer_root_at(2)->path : "(none)");
	CHECK(xfer_root_at(3) && !strcmp(xfer_root_at(3)->path, "/mnt/SDCARD/Videos"),
	      "videos root wrong: %s", xfer_root_at(3) ? xfer_root_at(3)->path : "(none)");
	/* The menu music's own folder, Menu Music in the sidebar */
	CHECK(xfer_root_at(4) && !strcmp(xfer_root_at(4)->path, "/mnt/SDCARD/Menu Music") &&
	      !strcmp(xfer_root_at(4)->name, "bgm"),
	      "bgm root wrong: %s", xfer_root_at(4) ? xfer_root_at(4)->path : "(none)");
	CHECK(xfer_root_at(5) && !strcmp(xfer_root_at(5)->path, "/mnt/SDCARD/Bios"),
	      "bios root wrong: %s", xfer_root_at(5) ? xfer_root_at(5)->path : "(none)");
	CHECK(xfer_root_at(6) && !strcmp(xfer_root_at(6)->path, "/mnt/SDCARD/Saves"),
	      "saves root wrong: %s", xfer_root_at(6) ? xfer_root_at(6)->path : "(none)");
	CHECK(xfer_root_at(7) &&
	      !strcmp(xfer_root_at(7)->path, "/mnt/SDCARD/.userdata/shared/.zyperos"),
	      "states root wrong: %s", xfer_root_at(7) ? xfer_root_at(7)->path : "(none)");
	CHECK(xfer_root_at(8) == NULL, "a ninth root appeared");
	allow("bgm/Pixel Quest/01 Title.mp3", "/mnt/SDCARD/Menu Music/Pixel Quest/01 Title.mp3");
	allow("videos/Film.mp4", "/mnt/SDCARD/Videos/Film.mp4");

	printf("  ordinary paths land where they should:\n");
	allow("roms", "/mnt/SDCARD/Roms");
	allow("roms/NES", "/mnt/SDCARD/Roms/NES");
	allow("roms/NES/Contra%20(USA).zip", "/mnt/SDCARD/Roms/NES/Contra (USA).zip");
	allow("music/Radiohead/The%20Bends/01%20Planet%20Telex.mp3",
	      "/mnt/SDCARD/Music/Radiohead/The Bends/01 Planet Telex.mp3");
	allow("books/Some%20Book/01.m4b", "/mnt/SDCARD/Audiobooks/Some Book/01.m4b");
	allow("bios", "/mnt/SDCARD/Bios");
	allow("saves/NES/Contra.srm", "/mnt/SDCARD/Saves/NES/Contra.srm");
	/* Box art lives in a dot directory, so dot-leading names are ordinary
	 * here and only the two dot ENTRIES are special. */
	allow("roms/NES/.media/Contra.png", "/mnt/SDCARD/Roms/NES/.media/Contra.png");
	allow("roms/NES/.cheevos", "/mnt/SDCARD/Roms/NES/.cheevos");
	/* Tidied rather than refused: a browser that joins paths sloppily is not
	 * an attacker, and "a//b" means what it looks like it means. */
	allow("roms//NES///Contra.zip", "/mnt/SDCARD/Roms/NES/Contra.zip");
	allow("roms/./NES/./Contra.zip", "/mnt/SDCARD/Roms/NES/Contra.zip");
	allow("roms/NES/", "/mnt/SDCARD/Roms/NES");
	/* Three dots is a filename, not a climb, and this case is here because it
	 * LOOKS like one: "..%2e" decodes to "..." and the first version of this
	 * file asserted it should be refused. It resolves inside the root and
	 * simply will not exist. Refusing it would be a check that had learned
	 * the shape of an attack rather than its meaning. */
	allow("roms/..%2e/x", "/mnt/SDCARD/Roms/.../x");

	printf("  what a delete may take:\n");
	{
		static const struct { const char *abs; xfer_del want; } t[] = {
			{ "/mnt/SDCARD/Roms",                             XFER_DEL_NO },
			{ "/mnt/SDCARD/Music",                            XFER_DEL_NO },
			{ "/mnt/SDCARD/Audiobooks",                       XFER_DEL_NO },
			{ "/mnt/SDCARD/Bios",                             XFER_DEL_NO },
			{ "/mnt/SDCARD/.userdata/shared/.zyperos",         XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/NES",                         XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/NES/Some Disc Game",          XFER_DEL_ALL },
			{ "/mnt/SDCARD/Roms/NES/.media",                  XFER_DEL_ALL },
			{ "/mnt/SDCARD/Music/Radiohead",                  XFER_DEL_ALL },
			{ "/mnt/SDCARD/Music/Radiohead/The Bends",        XFER_DEL_ALL },
			{ "/mnt/SDCARD/Audiobooks/Some Book",             XFER_DEL_ALL },
			{ "/mnt/SDCARD/Menu Music",                       XFER_DEL_NO },
			{ "/mnt/SDCARD/Menu Music/Pixel Quest",           XFER_DEL_ALL },
			{ "/mnt/SDCARD/Menu Music/Title.mp3",             XFER_DEL_ALL },
			{ "/mnt/SDCARD/Saves/NES",                        XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Bios/sub",                         XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/.userdata/shared/.zyperos/NES",     XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Roms/",                            XFER_DEL_NO },
			{ "/mnt/SDCARD/ZyperOS",                           XFER_DEL_NO },
			{ "/mnt/SDCARD/Musical",                          XFER_DEL_NO },
		};
		size_t k;
		const char *why;

		for (k = 0; k < sizeof t / sizeof t[0]; k++)
			CHECK(xfer_delete_rule(t[k].abs, &why) == t[k].want,
			      "%s: got %d, wanted %d", t[k].abs, xfer_delete_rule(t[k].abs, NULL),
			      t[k].want);
		xfer_delete_rule("/mnt/SDCARD/Roms/NES", &why);
		CHECK(why && why[0], "and a reason when it will not");
	}

	printf("  a console's own folder, by systems.cfg's names:\n");
	{
		static const struct { const char *abs; bool console; xfer_del want; } t[] = {
			{ "/mnt/SDCARD/Roms/NES",                         true,  XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/NES/",                        true,  XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/nes",                         true,  XFER_DEL_NO },
			{ "/mnt/SDCARD/Roms/Mine",                        false, XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Roms/NES/Rom Hacks",               false, XFER_DEL_ALL },
			{ "/mnt/SDCARD/Roms/NES/GBA",                     false, XFER_DEL_ALL },
			{ "/mnt/SDCARD/.userdata/shared/.zyperos/NES",     true,  XFER_DEL_NO },
			{ "/mnt/SDCARD/.userdata/shared/.zyperos/Other",   false, XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Saves/NES",                        false, XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Bios/NES",                         false, XFER_DEL_EMPTY },
			{ "/mnt/SDCARD/Music/NES",                        false, XFER_DEL_ALL },
			{ "/mnt/SDCARD/Roms",                             false, XFER_DEL_NO },
		};
		size_t k;

		xfer_set_systems(known_systems);
		for (k = 0; k < sizeof t / sizeof t[0]; k++) {
			CHECK(xfer_console(t[k].abs) == t[k].console, "%s: a console's folder %s",
			      t[k].abs, t[k].console ? "not seen" : "seen where there is none");
			CHECK(xfer_delete_rule(t[k].abs, NULL) == t[k].want, "%s: got %d, wanted %d",
			      t[k].abs, xfer_delete_rule(t[k].abs, NULL), t[k].want);
		}
		xfer_set_systems(NULL);
		/* Before the launcher says its systems: every folder at the top of
		 * ROMs is a console's, and none in the states */
		CHECK(xfer_console("/mnt/SDCARD/Roms/Mine"), "a top ROMs folder is not a console's without systems.cfg");
		CHECK(!xfer_console("/mnt/SDCARD/.userdata/shared/.zyperos/NES"),
		      "a states folder is a console's without systems.cfg");
	}

	printf("  climbing out, in every shape:\n");
	deny("roms/../ZyperOS/zyperos.elf", "the launcher, overwritable from a phone");
	deny("roms/..", "one level is all it takes");
	deny("music/../ZyperOS", "up out of the Music root");
	deny("..", "no root at all, just up");
	deny("../ZyperOS", "up, before any root");
	deny("roms/NES/../../ZyperOS", "past the root from inside a subfolder");
	deny("roms/a/../../b", "a check that only reads the first component");
	deny("roms/NES/..%2f..%2fZyperOS", "a slash that only exists after decoding");
	deny("roms/%2e%2e/ZyperOS", "dots that only exist after decoding");
	deny("roms/%2E%2E/ZyperOS", "the same, in upper case");
	deny("roms/.%2e/ZyperOS", "half encoded, half not - '.' plus '%2e' is '..'");
	deny("/mnt/SDCARD/ZyperOS/zyperos.elf", "an absolute path, asked for plainly");
	deny("/roms/NES", "absolute, wearing a root's name");
	deny("cores/fceumm_libretro.so", "a root that is deliberately not offered");
	deny("zyperos/zyperos.elf", "a root that does not exist");
	deny("", "nothing at all");
	deny("roms%2fNES%2f..%2f..%2fZyperOS", "the whole path encoded");

	printf("  malformed escapes are refused, not passed through:\n");
	/* A decoder that emits a literal '%' for a bad escape hands the next
	 * layer a string that decodes again. Refusing means there is one
	 * reading of anything that gets past here. */
	deny("roms/%2", "a truncated escape");
	deny("roms/%zz", "not hex");
	deny("roms/%2%65/x", "'%2' then 'e' - '.' to whoever decodes twice");
	deny("roms/%", "a bare percent");

	printf("  bytes that would change the path after it was approved:\n");
	deny("roms/NES/Contra.zip%00.png", "a NUL, truncating past the check");
	deny("roms/NES/a%0d%0ab", "a newline, for whatever reads this next");
	deny("roms/NES/a%09b", "a tab");

	printf("  and things too long to fit:\n");
	{
		char big[XFER_PATH_MAX * 2];
		int n = snprintf(big, sizeof big, "roms/");
		memset(big + n, 'a', sizeof big - (size_t)n - 1);
		big[sizeof big - 1] = '\0';
		deny(big, "one component longer than any name");

		/* Exactly at the caller's buffer, rather than at ours. */
		CHECK(!xfer_resolve("roms/NES/Contra.zip", out, 8),
		      "a path was written into a buffer too small to hold it");
	}

	printf("  the launcher's own config is not a save state:\n");
	{
		/* Save states share a directory with cheevos.cfg and favorites.cfg.
		 * cheevos.cfg is the only record of an unlock the account has not
		 * seen, so it must not be reachable by a route that deletes. */
		allow("states/NES/Contra%20(USA).zip.auto.state",
		      "/mnt/SDCARD/.userdata/shared/.zyperos/NES/Contra (USA).zip.auto.state");
		deny("states/cheevos.cfg", "unlocks the account has not seen yet");
		deny("states/favorites.cfg", "the favorites list");
		deny("states/NES/anything.cfg", "a config anywhere under the root");
		deny("states/%63heevos.cfg", "the same, spelled with an escape");
		/* Only under that root - a .cfg elsewhere is an ordinary file, and
		 * over-blocking would be a rule that had learned a filename rather
		 * than a reason. */
		allow("roms/NES/notes.cfg", "/mnt/SDCARD/Roms/NES/notes.cfg");
	}

	printf("  a rename's destination is one name, not a path:\n");
	CHECK(xfer_name_ok("Contra (USA).zip"), "an ordinary name was refused");
	CHECK(xfer_name_ok(".media"), "a dot-leading name was refused");
	CHECK(!xfer_name_ok(""), "an empty name was allowed");
	CHECK(!xfer_name_ok("."), "'.' was allowed");
	CHECK(!xfer_name_ok(".."), "'..' was allowed");
	CHECK(!xfer_name_ok("../x"), "a name climbed a directory");
	CHECK(!xfer_name_ok("a/b"), "a name carried a separator");
	CHECK(!xfer_name_ok("/etc/passwd"), "a name was an absolute path");
	CHECK(!xfer_name_ok("a\nb"), "a name carried a newline");
	/* vfat drops these silently, so the rename would report success and
	 * produce a file the next listing cannot find under the name given. */
	CHECK(!xfer_name_ok("trailing "), "a trailing space was allowed");
	CHECK(!xfer_name_ok("trailing."), "a trailing dot was allowed");

	/* The rest of what vfat will not store. These reached open() and came back
	 * EINVAL, which the upload route then reported as 507 "could not write
	 * that to the card" - a full-disk message about a legal-looking name. The
	 * colon is the one that turns up on a real card: plenty of dumps are
	 * named "Game: Subtitle". */
	printf("  and the characters vfat will not store:\n");
	CHECK(!xfer_name_ok("Game: Subtitle.zip"), "a colon was allowed");
	CHECK(!xfer_name_ok("what?.zip"),          "a question mark was allowed");
	CHECK(!xfer_name_ok("star*.zip"),          "an asterisk was allowed");
	CHECK(!xfer_name_ok("pipe|x.zip"),         "a pipe was allowed");
	CHECK(!xfer_name_ok("a<b.zip"),            "a less-than was allowed");
	CHECK(!xfer_name_ok("a>b.zip"),            "a greater-than was allowed");
	CHECK(!xfer_name_ok("say\"hi\".zip"),      "a double quote was allowed");
	CHECK(!xfer_name_ok("back\\slash.zip"),    "a backslash was allowed");
	/* Still legal, and the reason the check is a set and not "punctuation":
	 * these turn up in real ROM names constantly. */
	CHECK(xfer_name_ok("Pokemon - Emerald (USA, Europe).zip"),
	      "an ordinary ROM name was refused");
	CHECK(xfer_name_ok("Marvel vs. Capcom [!].zip"),
	      "brackets and dots were refused");
	CHECK(xfer_name_ok("apostrophe's & ampersand.zip"),
	      "an apostrophe or ampersand was refused");

	/* A path read back from the card (the server's list of its part-files,
	 * src/hare.c): every refusal here is by its names alone, before the card
	 * is asked anything, so none of these needs one. What a symbolic link
	 * does to a path that passes is tools/hare-check.c's, on a real tree. */
	printf("  a path read back from the card is inside a root, or refused:\n");
	CHECK(!xfer_inside("/mnt/SDCARD/secret.part"),             "the card's top level passed");
	CHECK(!xfer_inside("/mnt/SDCARD/ZyperOS/zyperos.elf"),     "the launcher passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms"),                    "a root itself passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/"),                   "a root with a slash passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms.part"),               "a name beside a root passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/../ZyperOS/x.part"),  "\"..\" climbed out");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/NES/../../x.part"),   "\"..\" in the middle climbed out");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/NES/.."),             "\"..\" at the end passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/./NES/x.part"),       "\".\" passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms//NES/x.part"),        "an empty name passed");
	CHECK(!xfer_inside("/mnt/SDCARD/Roms/NES/"),               "a trailing slash passed");
	CHECK(!xfer_inside("mnt/SDCARD/Roms/NES/x.part"),          "a relative path passed");
	CHECK(!xfer_inside(""),                                    "nothing passed");
	CHECK(!xfer_inside(NULL),                                  "NULL passed");

	/* THE SECOND CARD. With none set (a handheld with one slot) the roots
	 * above are the eight; set, it is the place after ROMs, and a path
	 * into it lands only while the card is in. */
	printf("  the second card: a place after ROMs, reaching nothing while it is out:\n");
	{
		const char *why;

		xfer_set_card2("/mnt/SDCARD2", card2_systems);
		xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		CHECK(xfer_root_count() == 9, "expected 9 roots with a second card, got %d", xfer_root_count());
		CHECK(xfer_root_at(1) && !strcmp(xfer_root_at(1)->name, "card2") &&
		      !strcmp(xfer_root_at(1)->path, "/mnt/SDCARD2") && xfer_root_at(1)->card2 &&
		      !strcmp(xfer_root_at(1)->label, "Second Card"),
		      "the second card is not the place after ROMs: %s", xfer_root_at(1) ? xfer_root_at(1)->name : "(none)");
		CHECK(xfer_root_at(2) && !strcmp(xfer_root_at(2)->name, "music"), "Music is not after it");
		CHECK(xfer_card2_state() == XFER_CARD2_NONE, "the card is a place before cardslot said anything");
		/* Nothing said yet: no place, and nothing out either */
		deny("card2", "the second card was reached before cardslot said anything");
		deny("card2/roms/psx/Crash.chd", "a game on the second card was reached before cardslot said anything");
		CHECK(!xfer_card2_out("card2/roms"), "a card cardslot has said nothing of is out");
		/* Out: the place is there, and every path into it refused */
		xfer_card2_set(XFER_CARD2_OUT, NULL);
		deny("card2", "the second card's top was reached while it is out");
		deny("card2/roms/psx/Crash.chd", "a game was reached on a card that is out");
		CHECK(xfer_card2_out("card2") && xfer_card2_out("card2/roms/psx") && xfer_card2_out("card2%2Froms"),
		      "a path into the card out is not said to be out");
		CHECK(!xfer_card2_out("roms/NES") && !xfer_card2_out("card2x") && !xfer_card2_out("card"),
		      "a path that is not the card's is said to be out");
		CHECK(!xfer_inside("/mnt/SDCARD2/roms/psx/x.part"), "a part on a card that is out is inside a root");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms/psx/Game", &why) == XFER_DEL_NO,
		      "a delete on a card that is out is allowed");
		allow("roms/NES/Contra.nes", "/mnt/SDCARD/Roms/NES/Contra.nes");
		/* In, games in roms/ as ROCKNIX keeps them */
		xfer_card2_set(XFER_CARD2_IN, "/mnt/SDCARD2/roms");
		CHECK(xfer_card2_state() == XFER_CARD2_IN && !strcmp(xfer_card2_games(), "/mnt/SDCARD2/roms"),
		      "the card is not in with its games folder");
		CHECK(!xfer_card2_out("card2/roms"), "a card that is in is out");
		allow("card2", "/mnt/SDCARD2");
		allow("card2/roms/psx/Crash%20Bandicoot.chd", "/mnt/SDCARD2/roms/psx/Crash Bandicoot.chd");
		allow("card2/bios/scph1001.bin", "/mnt/SDCARD2/bios/scph1001.bin");
		deny("card2/..", "\"..\" left the second card");
		deny("card2/../SDCARD/ZyperOS/zyperos.elf", "\"..\" reached the system card");
		deny("card2/roms/../../SDCARD", "\"..\" in the middle left the second card");
		deny("card2/%2e%2e/SDCARD", "an encoded \"..\" left the second card");
		deny("/mnt/SDCARD2/roms", "an absolute path was taken for the card's");
		CHECK(xfer_console("/mnt/SDCARD2/roms/psx") && xfer_console("/mnt/SDCARD2/roms/PS1/"),
		      "PlayStation's folder on the card is no console's");
		CHECK(!xfer_console("/mnt/SDCARD2/roms/Foo"), "a folder of no system is a console's");
		CHECK(!xfer_console("/mnt/SDCARD2/psx"), "a folder outside the card's games folder is a console's");
		CHECK(!xfer_console("/mnt/SDCARD2/roms/psx/Hacks"), "a folder in a console's is a console's");
		CHECK(!xfer_console("/mnt/SDCARD2/roms"), "the games folder is a console's");
		CHECK(xfer_delete_rule("/mnt/SDCARD2", &why) == XFER_DEL_NO, "the card's top may go");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms", &why) == XFER_DEL_NO && why[0] &&
		      xfer_delete_rule("/mnt/SDCARD2/roms/", &why) == XFER_DEL_NO,
		      "the card's games folder may go");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms/psx", &why) == XFER_DEL_NO, "a console's folder on the card may go");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms/Foo", &why) == XFER_DEL_EMPTY,
		      "a folder at the top of the card's games is not empty-only");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/roms/psx/Game", &why) == XFER_DEL_ALL,
		      "a game's folder on the card does not go whole");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/bios", &why) == XFER_DEL_EMPTY,
		      "a folder at the card's top is not empty-only");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/bios/sub", &why) == XFER_DEL_ALL,
		      "a folder deeper on the card does not go whole");
		/* Games at the card's top, as ArkOS's second card keeps them */
		xfer_card2_set(XFER_CARD2_IN, "/mnt/SDCARD2");
		CHECK(xfer_console("/mnt/SDCARD2/psx") && !xfer_console("/mnt/SDCARD2/bios"),
		      "with games at the top, its consoles are not the top's system folders");
		CHECK(xfer_delete_rule("/mnt/SDCARD2/psx", &why) == XFER_DEL_NO, "a console's folder at the top may go");
		/* A games folder that is not on the card is no card in */
		xfer_card2_set(XFER_CARD2_IN, "/mnt/SDCARD/Roms");
		CHECK(xfer_card2_state() == XFER_CARD2_OUT, "a games folder off the card made the card in");
		xfer_card2_set(XFER_CARD2_IN, "/mnt/SDCARD2x");
		CHECK(xfer_card2_state() == XFER_CARD2_OUT, "a games folder beside the card made the card in");
		/* None set again: the eight */
		xfer_set_card2(NULL, NULL);
		xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		CHECK(xfer_root_count() == 8, "the second card stayed with none set: %d roots", xfer_root_count());
		deny("card2", "a handheld with one slot reached a second card");
	}

	/* The installed apps' card folders: a place each beside Music and
	 * Audiobooks, and never one of the system's folders by another way */
	printf("  the apps' card folders, and no folder of the system's among them:\n");
	{
		static const char *const names[] = { "Books", "books", "Roms", "saves", "ZyperOS", "zyperos.next", "Developer",
			"Apps", "Emulators", "..", ".hidden", "a/b", "", " x", "x ", "two  spaces", "Sheet Music", NULL,
			"a name that is longer than thirty two",
			/* a way up or down in the name, wherever it stands */
			".", "../Developer", "Music/..", "/Books", "Books/", "Books/../Bios", "Books\\..", "%2e%2e", "Books%2f",
			/* each name of the system's in another case: one folder to the card */
			"ROMS", "sAVES", "mUSIC", "AUDIOBOOKS", "videos", "menu music", "BIOS", "save states", "DEVELOPER",
			"apps", "EMULATORS", "ports", "ZYPEROS", "TORTOS", "card", "CARD 2", "system volume information" };
		const char *why = NULL;

		xfer_set_folders(names, (int)(sizeof names / sizeof names[0]));
		xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		CHECK(xfer_root_count() == 10, "expected Books and Sheet Music beside the eight, got %d roots", xfer_root_count());
		CHECK(xfer_root_at(4) && !strcmp(xfer_root_at(4)->name, "app.Books") &&
		      !strcmp(xfer_root_at(4)->label, "Books") && !strcmp(xfer_root_at(4)->path, "/mnt/SDCARD/Books"),
		      "Books is not the place after Videos: %s", xfer_root_at(4) ? xfer_root_at(4)->name : "(none)");
		CHECK(xfer_root_at(6) && !strcmp(xfer_root_at(6)->name, "bgm") && !strcmp(xfer_root_at(6)->label, "Menu Music"),
		      "Menu Music is not after them");
		allow("app.Books/Alice.epub", "/mnt/SDCARD/Books/Alice.epub");
		allow("app.Sheet%20Music/a.pdf", "/mnt/SDCARD/Sheet Music/a.pdf");
		allow("books/A/1.mp3", "/mnt/SDCARD/Audiobooks/A/1.mp3");
		deny("Books/Alice.epub", "a card folder reached by its bare name");
		deny("app.Books/../Developer/id.pub", "\"..\" out of an app's folder");
		deny("app.Developer/id.pub", "the system's own folder as an app's");
		/* A part in a folder that was an app's place and is none now */
		{
			static const char *const no[] = { "/mnt/SDCARD/Music/x.part", "/mnt/SDCARD/Audiobooks/A/x.part",
				"/mnt/SDCARD/Developer/x.part", "/mnt/SDCARD/dEVELOPER/x.part", "/mnt/SDCARD/ZyperOS/x.part",
				"/mnt/SDCARD/Save States/x.part", "/mnt/SDCARD/.hidden/x.part", "/mnt/SDCARD/x.part",
				"/mnt/SDCARD/Comics", "/mnt/SDCARD/Comics/", "/mnt/SDCARD/Comics//x.part",
				"/mnt/SDCARD/Comics/./x.part", "/mnt/SDCARD/Comics/../Developer/x.part", "/mnt/SDCARD/Comics/..",
				"/mnt/SDCARD/../Comics/x.part", "/mnt/SDCARDS/Comics/x.part", "Comics/x.part", "", NULL };
			const char *rel = NULL;

			CHECK(xfer_left("/mnt/SDCARD/Comics/Tintin/x.part", &rel) && rel && !strcmp(rel, "Comics/Tintin/x.part"),
			      "a part in a folder that was an app's place is nobody's: %s", rel ? rel : "(none)");
			CHECK(xfer_left("/mnt/SDCARD/Books/x.part", &rel) && !strcmp(rel, "Books/x.part"),
			      "a part in an app's place now is nobody's");
			for (size_t i = 0; i < sizeof no / sizeof no[0]; i++)
				CHECK(!xfer_left(no[i], &rel), "%s is taken for a part in an app's old place", no[i] ? no[i] : "NULL");
		}
		CHECK(xfer_delete_rule("/mnt/SDCARD/Books", &why) == XFER_DEL_NO, "an app's folder itself may be deleted");
		CHECK(xfer_delete_rule("/mnt/SDCARD/Books/Dumas", &why) == XFER_DEL_ALL, "a folder of books goes only empty");
		CHECK(!xfer_console("/mnt/SDCARD/Books/Dumas"), "a folder of books is a console's");
		deny("app.books/Alice.epub", "an app's folder in another case than its own");
		deny("app.", "a place with no name");
		deny("app..", "\".\" as a place");
		deny("app.../Developer/id.pub", "\"..\" as a place");
		deny("app.Books%2F..%2FDeveloper%2Fid.pub", "an encoded way out of an app's folder");
		/* An app removed, and another put on, while the page is open: the
		 * places are the ones it opened with, each still its own folder */
		{
			static const char *const later[] = { "Comics" };

			xfer_set_folders(NULL, 0);
			allow("app.Books/Alice.epub", "/mnt/SDCARD/Books/Alice.epub");
			CHECK(xfer_root_count() == 10 && !strcmp(xfer_root_at(4)->label, "Books"),
			      "an app removed while the page is open changed its places");
			xfer_set_folders(later, 1);
			CHECK(!strcmp(xfer_root_at(4)->label, "Books") && !strcmp(xfer_root_at(5)->label, "Sheet Music"),
			      "a place took another app's name: %s, %s", xfer_root_at(4)->label, xfer_root_at(5)->label);
			deny("app.Comics/1.cbz", "a folder that was no place when the page opened");
			CHECK(xfer_delete_rule("/mnt/SDCARD/Books", &why) == XFER_DEL_NO, "a removed app's folder itself may be deleted");
		}
		xfer_set_folders(NULL, 0);
		xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		CHECK(xfer_root_count() == 8, "the apps' folders stayed with none set: %d roots", xfer_root_count());
		deny("app.Books/Alice.epub", "an app's folder reached with no app");
		/* Opened before the start knew the apps: their places after the
		 * others, which stay where they are, and once an open */
		{
			static const char *const late[] = { "Books", "Music", "../Developer" }, *const other[] = { "Comics" };

			xfer_set_folders(late, 3);
			deny("app.Books/Alice.epub", "an app's folder that was only named");
			xfer_add_folders();
			CHECK(xfer_root_count() == 9 && !strcmp(xfer_root_at(8)->name, "app.Books") &&
			      !strcmp(xfer_root_at(4)->name, "bgm"), "the late places are not the last ones: %d roots", xfer_root_count());
			allow("app.Books/Alice.epub", "/mnt/SDCARD/Books/Alice.epub");
			deny("app.Music/1.mp3", "the system's own folder as a late app's");
			xfer_set_folders(other, 1);
			xfer_add_folders();
			CHECK(xfer_root_count() == 9 && !strcmp(xfer_root_at(8)->label, "Books"), "places came twice in one open");
			xfer_set_folders(NULL, 0);
			xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		}
	}

	/* An ext4 card has links, the system card none: a path into the card
	 * through a link anywhere on the way is refused, whether it points out
	 * of the card or back into it, a file or a folder; a name that is not
	 * there yet (an upload's) is a name like any other. */
	printf("  and on the second card, no link on the way:\n");
	{
		char dir[] = "/tmp/zyperos-xfer-card2-XXXXXX", p[256], c2[200], want[300];

		if (!mkdtemp(dir)) {
			CHECK(0, "no scratch folder for the card's links");
		} else {
			snprintf(c2, sizeof c2, "%s/card2", dir);
			mkdir(c2, 0777);
			snprintf(p, sizeof p, "%s/roms", c2);               mkdir(p, 0777);
			snprintf(p, sizeof p, "%s/roms/psx", c2);           mkdir(p, 0777);
			snprintf(p, sizeof p, "%s/out", c2);                symlink("/", p);
			snprintf(p, sizeof p, "%s/roms/back", c2);          symlink("psx", p);
			snprintf(p, sizeof p, "%s/roms/psx/game.chd", c2);  symlink("/etc/hosts", p);
			xfer_set_card2(c2, card2_systems);
			xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
			snprintf(p, sizeof p, "%s/roms", c2);
			xfer_card2_set(XFER_CARD2_IN, p);
			deny("card2/out", "a link out of the card was taken");
			deny("card2/out/etc/hosts", "a path through a link out of the card was taken");
			deny("card2/roms/back", "a link inside the card was taken");
			deny("card2/roms/back/new.chd", "a path through a link inside the card was taken");
			deny("card2/roms/psx/game.chd", "a file that is a link was taken");
			snprintf(want, sizeof want, "%s/roms/psx/new.chd", c2);
			allow("card2/roms/psx/new.chd", want);
			snprintf(want, sizeof want, "%s/roms/psx/New Folder/new.chd", c2);
			allow("card2/roms/psx/New%20Folder/new.chd", want);
			/* A part-file's line read back (src/hare.c): inside while the
			 * card is in, not once it is out */
			snprintf(want, sizeof want, "%s/roms/psx/new.chd.part", c2);
			CHECK(xfer_inside(want), "a part on the card in is not inside a root");
			xfer_card2_set(XFER_CARD2_OUT, NULL);
			CHECK(!xfer_inside(want), "a part on the card out is inside a root");
			xfer_set_card2(NULL, NULL);
			/* An app's card folder the same way, and its own name too: the
			 * app's program writes there. "Books" is a link in its place,
			 * "Notes" a folder with links in it. */
			{
				static const char *const names[] = { "Books", "Notes", "Comics" };
				char top[200];

				snprintf(top, sizeof top, "%s/card1", dir);
				mkdir(top, 0777);
				snprintf(p, sizeof p, "%s/Developer", top);       mkdir(p, 0777);
				snprintf(p, sizeof p, "%s/Books", top);           symlink("Developer", p);
				snprintf(p, sizeof p, "%s/Notes", top);           mkdir(p, 0777);
				snprintf(p, sizeof p, "%s/Notes/up", top);        symlink("..", p);
				snprintf(p, sizeof p, "%s/Notes/hosts", top);     symlink("/etc/hosts", p);
				xfer_set_folders(names, 3);
				xfer_init("/mnt/SDCARD/Roms", top, "/mnt/SDCARD/.userdata/shared");
				deny("app.Books", "an app's folder that is a link was taken");
				deny("app.Books/id.pub", "a path through a link in an app's folder's place was taken");
				deny("app.Notes/up", "a link in an app's folder was taken");
				deny("app.Notes/up/Developer/id.pub", "a path through a link in an app's folder was taken");
				deny("app.Notes/hosts", "a file that is a link in an app's folder was taken");
				snprintf(want, sizeof want, "%s/Notes/a.txt", top);
				allow("app.Notes/a.txt", want);
				snprintf(want, sizeof want, "%s/Comics/1.cbz", top);
				allow("app.Comics/1.cbz", want);          /* not made yet */
				snprintf(want, sizeof want, "%s/Books/id.pub.part", top);
				CHECK(!xfer_inside(want), "a part behind a link in an app's folder's place is inside a root");
				snprintf(want, sizeof want, "%s/Notes/a.txt.part", top);
				CHECK(xfer_inside(want), "a part in an app's folder is not inside a root");
				xfer_set_folders(NULL, 0);
				snprintf(p, sizeof p, "%s/Notes/hosts", top);     remove(p);
				snprintf(p, sizeof p, "%s/Notes/up", top);        remove(p);
				snprintf(p, sizeof p, "%s/Notes", top);           rmdir(p);
				snprintf(p, sizeof p, "%s/Books", top);           remove(p);
				snprintf(p, sizeof p, "%s/Developer", top);       rmdir(p);
				rmdir(top);
			}
			snprintf(p, sizeof p, "%s/roms/psx/game.chd", c2);  remove(p);
			snprintf(p, sizeof p, "%s/roms/back", c2);          remove(p);
			snprintf(p, sizeof p, "%s/out", c2);                remove(p);
			snprintf(p, sizeof p, "%s/roms/psx", c2);           rmdir(p);
			snprintf(p, sizeof p, "%s/roms", c2);               rmdir(p);
			rmdir(c2);
			rmdir(dir);
		}
	}

	/* RECEIVED (xfer_set_share): what another handheld sends that has no
	 * place among the roots lands in <card>/Received. Share Games' server
	 * alone writes there: to the File Transfer page it is no place, by any
	 * spelling, and no root it lists; to a share's server it is a root like
	 * the others, with every rule of one. */
	printf("  Received, a share's own place: no place to the page, never listed:\n");
	{
		char dir[] = "/tmp/zyperos-xfer-received-XXXXXX", card[200], roms[220], shared[240], p[300];
		int i;

		xfer_set_card2(NULL, NULL);
		xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		deny("received", "Received reached from the File Transfer page");
		deny("received/Trip/photo.png", "a file in Received reached from the File Transfer page");
		deny("Received/Trip/photo.png", "the same, by the folder's own name");
		deny("%72eceived/Trip/photo.png", "the same, spelled with an escape");
		CHECK(xfer_received() && !strcmp(xfer_received()->path, "/mnt/SDCARD/Received") &&
		      !strcmp(xfer_received()->name, "received"),
		      "Received is not the card's Received: %s", xfer_received() ? xfer_received()->path : "(none)");
		xfer_set_share(true);
		allow("received", "/mnt/SDCARD/Received");
		allow("received/Trip/photo.png", "/mnt/SDCARD/Received/Trip/photo.png");
		allow("received/Tr%E1%BB%A5%20s%E1%BB%9F/50%25%20%2B%20%231%20%26%20co.txt",
		      "/mnt/SDCARD/Received/Tr\xe1\xbb\xa5 s\xe1\xbb\x9f/50% + #1 & co.txt");
		deny("received/../ZyperOS/zyperos.elf", "\"..\" out of Received");
		deny("received/%2e%2e/ZyperOS/zyperos.elf", "dots that only exist after decoding");
		deny("received/Trip/../../ZyperOS/zyperos.elf", "\"..\" in the middle");
		deny("received/Trip%2f..%2f..%2fZyperOS", "a slash that only exists after decoding");
		deny("Received/Trip/photo.png", "the folder's own name is not the root's");
		deny("/mnt/SDCARD/Received/Trip/photo.png", "an absolute path, asked for plainly");
		deny("received/a%00b", "a NUL, truncating past the check");
		deny("zyperos/zyperos.elf", "a share's server reached the launcher");
		deny("apps/x", "a share's server reached the apps");
		allow("roms/NES/Contra.zip", "/mnt/SDCARD/Roms/NES/Contra.zip");
		deny("states/cheevos.cfg", "a share's server reached the launcher's config");
		/* Not a root the page lists, a share's server on or not */
		CHECK(xfer_root_count() == 8, "Received is among the roots: %d", xfer_root_count());
		for (i = 0; i < xfer_root_count() + 2; i++)
			CHECK(!xfer_root_at(i) || strcmp(xfer_root_at(i)->name, "received"),
			      "Received is root %d of the page's", i);
		CHECK(xfer_delete_rule("/mnt/SDCARD/Received", NULL) == XFER_DEL_NO, "Received itself may go");
		CHECK(!xfer_console("/mnt/SDCARD/Received/NES"), "a folder in Received is a console's");
		xfer_set_share(false);
		deny("received/Trip/photo.png", "Received reached once the share was over");
		/* Said before the server starts, and its start sets the roots:
		 * they keep it */
		xfer_set_share(true);
		xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		allow("received/x.txt", "/mnt/SDCARD/Received/x.txt");
		xfer_set_share(false);
		/* With a second card the page's roots are the nine, as before */
		xfer_set_card2("/mnt/SDCARD2", card2_systems);
		xfer_init("/mnt/SDCARD/Roms", "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared");
		xfer_set_share(true);
		CHECK(xfer_root_count() == 9, "the roots with a second card and a share: %d", xfer_root_count());
		allow("received/x.txt", "/mnt/SDCARD/Received/x.txt");
		xfer_set_share(false);
		xfer_set_card2(NULL, NULL);
		/* A part-file's line read back (src/hare.c): a part a share that
		 * died left in Received is the server's own at any open, a share's
		 * or not, so the open that tidies the list takes it */
		if (!mkdtemp(dir)) {
			CHECK(0, "no scratch folder for Received");
		} else {
			snprintf(card, sizeof card, "%s/card", dir);                 mkdir(card, 0777);
			snprintf(roms, sizeof roms, "%s/Roms", card);                mkdir(roms, 0777);
			snprintf(shared, sizeof shared, "%s/shared", card);          mkdir(shared, 0777);
			snprintf(p, sizeof p, "%s/Received", card);                  mkdir(p, 0777);
			snprintf(p, sizeof p, "%s/Received/Trip", card);             mkdir(p, 0777);
			snprintf(p, sizeof p, "%s/Received/out", card);              symlink("/", p);
			xfer_init(roms, card, shared);
			snprintf(p, sizeof p, "%s/Received/Trip/photo.png.part", card);
			CHECK(xfer_inside(p), "a part in Received is not the server's own");
			snprintf(p, sizeof p, "%s/Received", card);
			CHECK(!xfer_inside(p), "Received itself passed");
			snprintf(p, sizeof p, "%s/Received/out/etc/hosts.part", card);
			CHECK(!xfer_inside(p), "a part through a link out of Received passed");
			snprintf(p, sizeof p, "%s/Received/../secret.part", card);
			CHECK(!xfer_inside(p), "\"..\" out of Received passed");
			snprintf(p, sizeof p, "%s/secret.part", card);
			CHECK(!xfer_inside(p), "the card's top level passed");
			snprintf(p, sizeof p, "%s/Received/out", card);              remove(p);
			snprintf(p, sizeof p, "%s/Received/Trip", card);             rmdir(p);
			snprintf(p, sizeof p, "%s/Received", card);                  rmdir(p);
			rmdir(shared);
			rmdir(roms);
			rmdir(card);
			rmdir(dir);
		}
	}

	if (failures) { printf("\n%d check(s) failed\n", failures); return 1; }
	printf("\nok: every check passed\n");
	return 0;
}
