/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-zystore, its first half: the store's rules that need no file
 * and no library (store/rules.c), each by itself, and the status file's
 * lines (store/status.c). The program end to end is tools/zystore-check.sh.
 *
 * - The player's words (--allow) as bits: in any order, with spaces to
 *   spare, a word of a later level read past.
 * - The manifest inside a pack against the list's record, the one function
 *   an install rests on after the SHA-256: the same app passes with its asks
 *   in another order; another id, build, API level, runtime or card folder,
 *   one thing more asked for, one fewer, another thing, and the same thing
 *   for another reason are each refused, and the reason names what differs.
 * - What an update adds: nothing for the same asks, the new thing for one
 *   more, a card folder of another name, and what the allowed file lacks
 *   even when the build on the card asked for it.
 * - state.txt's line for an installed app: stopped wins over an update, an
 *   update over nothing, an app the list lacks or names in a left line has
 *   left; an app from the card is the developer's (no update, never left)
 *   but a stop covers it; a build above the stop starts; an update whose
 *   runtime this system does not start is not offered; no list says nothing.
 * - The two names made from someone else's word: a download's (the id held
 *   to its rule, "block-drop-32.zyper" block-drop's and not block's) and a
 *   card folder's, where every hostile name gives no path at all. */
#include "store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;

static void check(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

/* A manifest as a maker writes it: its id, build, level and runtime, then
 * `more` (asks, folder) */
static bool manifest(zypack_manifest *m, const char *id, long build, int api, const char *runtime, const char *more)
{
	char text[2048], why[ZYPACK_WHY_MAX];
	int n = snprintf(text, sizeof text,
	                 "zyper-pack 1\nid %s\nname Block Drop\nby kaori\nkind games\nwhat Puzzle game\n"
	                 "line Falling blocks, forty lines, one more try.\nversion 3.2.0\nbuild %ld\napi %d\n"
	                 "runtime %s\n%slicense GPL-3.0-or-later\n"
	                 "source https://git.example.org/kaori/block-drop\n%s",
	                 id, build, api, runtime, strcmp(runtime, "native") ? "" : "exec bin/aarch64/block-drop\n", more);

	if (n <= 0 || n >= (int)sizeof text) return false;
	if (zypack_parse(text, (size_t)n, m, why, sizeof why)) return true;
	printf("       the check's own manifest is refused: %s\n", why);
	return false;
}

#define SHA "9f2c4e6a8b0d1f3e5a7c9b2d4f6e8a0c1b3d5f7e9a2c4e6b8d0f1a3c5e7b9d2f"
#define SIGN "sign 0123456789abcdef " \
	"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA==\n"

/* One record: an app with its asks and folder lines in `more` */
#define APP(id, build, version, runtime, more) \
	"app " id " " #build " " version "\nname Some App\nby kaori\nkind games\nwhat Puzzle game\n" \
	"line One line.\nruntime " runtime "\n" more "size 1000 2000\nsha256 " SHA "\n" \
	"url https://apps.example.org/" id "-" #build ".zyper\nend-app\n"

/* The list every case reads. The signature is not this check's: a list is
 * read here as the engine reads one that appcat_verify passed. */
static const char LIST[] =
	"zyper-catalog 1\nseq 40\napi 1\n"
	APP("block-drop", 33, "3.3.0", "native", "asks rumble When a line clears\nasks lights They count your lines\n")
	APP("page-turner", 5, "1.4.0", "native", "asks internet To fetch a book's cover\nfolder Books\n")
	APP("moss-quest", 9, "0.9.3", "native", "")
	APP("lap-timer", 4, "1.2.0", "native", "")
	APP("pck-game", 2, "2.0", "godot-4", "")
	APP("file-desk", 6, "1.0.0", "native", "asks card To copy, move and rename your files\nfolder Inbox\n")
	"runtime godot-4 " SHA " 5000 https://apps.example.org/godot-4.zyper\n"
	"left dice-tray\n"
	"stop moss-quest 9 It sent data it did not say it would.\n"
	"stop lap-timer 3 It wrote outside its folder.\n"
	"end 6\n" SIGN;

static char ARENA[1 << 20];
static appcat CAT;

static void words(void)
{
	printf("what the player said yes to\n");
	check(store_words("rumble lights") == (ZYAPP_RUMBLE | ZYAPP_LIGHTS), "two words");
	check(store_words("folder internet lights rumble") == (ZYAPP_RUMBLE | ZYAPP_LIGHTS | ZYAPP_INTERNET | ZYAPP_FOLDER),
	      "four of them, in any order");
	check(store_words("card") == ZYAPP_CARD && store_words("folder card internet lights rumble") ==
	      (ZYAPP_RUMBLE | ZYAPP_LIGHTS | ZYAPP_INTERNET | ZYAPP_CARD | ZYAPP_FOLDER),
	      "the whole card is a word, and all five in any order");
	check(store_words("cards") == 0 && store_words("Card") == 0 && store_words("card2") == 0,
	      "a word that only looks like card gives nothing");
	check(store_words("") == 0 && store_words(NULL) == 0 && store_words("   ") == 0, "none: nothing");
	check(store_words("  internet   folder ") == (ZYAPP_INTERNET | ZYAPP_FOLDER), "spaces to spare");
	check(store_words("camera rumble everything") == ZYAPP_RUMBLE, "a word this level does not know is read past");
	check(store_words("rumblelights") == 0 && store_words("Rumble") == 0 && store_words("rumble\nlights") == 0,
	      "a word is a whole word, in its own letters");
	check(store_record_asks(appcat_find(&CAT, "block-drop")) == (ZYAPP_RUMBLE | ZYAPP_LIGHTS) &&
	      store_record_asks(appcat_find(&CAT, "page-turner")) == (ZYAPP_INTERNET | ZYAPP_FOLDER) &&
	      store_record_asks(appcat_find(&CAT, "moss-quest")) == 0 && store_record_asks(NULL) == 0,
	      "what a record asks for: its asks lines, and its card folder");
	check(store_record_asks(appcat_find(&CAT, "file-desk")) == (ZYAPP_CARD | ZYAPP_FOLDER),
	      "a record that asks for the whole card and names a folder: both, each its own bit");
}

static void match(void)
{
	static const char ASKS[] = "asks rumble When a line clears\nasks lights They count your lines\n";
	const appcat_app *rec = appcat_find(&CAT, "block-drop"), *pt = appcat_find(&CAT, "page-turner");
	const appcat_app *pck = appcat_find(&CAT, "pck-game");
	char why[STORE_WHY];
	zypack_manifest m;

	printf("the manifest inside a pack against the list's record\n");
	check(manifest(&m, "block-drop", 33, 1, "native", ASKS) && store_match(rec, &m, why, sizeof why) && !why[0],
	      "the record's own pack: taken");
	check(store_manifest_asks(&m) == store_record_asks(rec), "and both ask for the same things");
	{
		appcat_app copy = *rec;

		m.nneeds = 1;
		strcpy(m.needs[0], "stick");
		check(!store_match(&copy, &m, why, sizeof why), "a pack adds an unlisted device need: refused");
		copy.nneeds = 1;
		copy.needs[0] = "stick";
		check(store_match(&copy, &m, why, sizeof why), "the same device need in both");
		copy.needs[0] = "other";
		check(!store_match(&copy, &m, why, sizeof why), "different device needs: refused");
	}
	check(manifest(&m, "block-drop", 33, 1, "native",
	               "asks lights They count your lines\nasks rumble When a line clears\n") &&
	      store_match(rec, &m, why, sizeof why), "its asks in another order: taken");
	check(manifest(&m, "block-dorp", 33, 1, "native", ASKS) && !store_match(rec, &m, why, sizeof why) &&
	      strstr(why, "id") && strstr(why, "block-dorp"), "another id: refused, and the reason names both");
	check(manifest(&m, "block-drop", 32, 1, "native", ASKS) && !store_match(rec, &m, why, sizeof why) &&
	      strstr(why, "build") && strstr(why, "\"33\"") && strstr(why, "\"32\""), "an older build: refused");
	check(manifest(&m, "block-drop", 34, 1, "native", ASKS) && !store_match(rec, &m, why, sizeof why),
	      "a newer build than the list's: refused");
	check(manifest(&m, "block-drop", 33, 2, "native", ASKS) && !store_match(rec, &m, why, sizeof why) &&
	      strstr(why, "API level"), "a later API level than the list says: refused");
	check(manifest(&m, "block-drop", 33, 1, "godot-4", ASKS) && !store_match(rec, &m, why, sizeof why) &&
	      strstr(why, "runtime"), "another runtime: refused");
	check(manifest(&m, "pck-game", 2, 1, "godot-4", "") && store_match(pck, &m, why, sizeof why),
	      "a runtime's game against its own record: the same runtime");
	check(manifest(&m, "block-drop", 33, 1, "native",
	               "asks rumble When a line clears\nasks lights They count your lines\nasks internet For scores\n") &&
	      !store_match(rec, &m, why, sizeof why) && strstr(why, "asks"),
	      "one thing more than the list said (internet): refused");
	check(manifest(&m, "block-drop", 33, 1, "native", "asks rumble When a line clears\n") &&
	      !store_match(rec, &m, why, sizeof why) && strstr(why, "asks"), "one thing fewer: refused");
	check(manifest(&m, "block-drop", 33, 1, "native",
	               "asks rumble When a line clears\nasks internet They count your lines\n") &&
	      !store_match(rec, &m, why, sizeof why) && strstr(why, "lights"), "another thing in a thing's place: refused");
	check(manifest(&m, "block-drop", 33, 1, "native",
	               "asks rumble When you lose\nasks lights They count your lines\n") &&
	      !store_match(rec, &m, why, sizeof why) && strstr(why, "reason"),
	      "the same thing for another reason than the player read: refused");
	check(manifest(&m, "block-drop", 33, 1, "native",
	               "asks rumble When a line clears\nasks lights They count your lines\nfolder Books\n") &&
	      !store_match(rec, &m, why, sizeof why) && strstr(why, "card folder"),
	      "a card folder the list did not say: refused");
	check(manifest(&m, "page-turner", 5, 1, "native", "asks internet To fetch a book's cover\nfolder Books\n") &&
	      store_match(pt, &m, why, sizeof why), "a record with a card folder, and its pack: taken");
	check(manifest(&m, "page-turner", 5, 1, "native", "asks internet To fetch a book's cover\nfolder Comics\n") &&
	      !store_match(pt, &m, why, sizeof why) && strstr(why, "Books") && strstr(why, "Comics"),
	      "a card folder of another name: refused");
	check(manifest(&m, "page-turner", 5, 1, "native", "asks internet To fetch a book's cover\n") &&
	      !store_match(pt, &m, why, sizeof why), "no card folder where the list says one: refused");
	check(!store_match(NULL, &m, why, sizeof why) && !store_match(rec, NULL, why, sizeof why) &&
	      !store_match(rec, &m, NULL, 0), "no record, no manifest, no room for a reason: refused all the same");
	/* The whole card is held as every word is: the pack asks for it where
	 * the list said so, for the reason the player read, and nowhere else */
	{
		const appcat_app *fd = appcat_find(&CAT, "file-desk");

		check(manifest(&m, "file-desk", 6, 1, "native", "asks card To copy, move and rename your files\nfolder Inbox\n") &&
		      store_match(fd, &m, why, sizeof why) && store_manifest_asks(&m) == (ZYAPP_CARD | ZYAPP_FOLDER),
		      "a record that asks for the whole card, and its pack: taken");
		check(manifest(&m, "file-desk", 6, 1, "native", "asks card To read everything you have\nfolder Inbox\n") &&
		      !store_match(fd, &m, why, sizeof why) && strstr(why, "reason"),
		      "the whole card for another reason than the player read: refused");
		check(manifest(&m, "file-desk", 6, 1, "native", "folder Inbox\n") && !store_match(fd, &m, why, sizeof why) &&
		      strstr(why, "asks"), "a pack that no longer asks for the card the list says: refused");
		check(manifest(&m, "block-drop", 33, 1, "native",
		               "asks rumble When a line clears\nasks lights They count your lines\nasks card For its scores\n") &&
		      !store_match(rec, &m, why, sizeof why) && strstr(why, "asks"),
		      "a pack that asks for the whole card where the list did not say so: refused");
		check(manifest(&m, "block-drop", 33, 1, "native", "asks rumble When a line clears\nasks card They count your lines\n") &&
		      !store_match(rec, &m, why, sizeof why) && strstr(why, "lights"),
		      "the whole card in the LEDs' place, with their reason: refused");
	}
}

static void more(void)
{
	const appcat_app *rec = appcat_find(&CAT, "block-drop"), *pt = appcat_find(&CAT, "page-turner");
	zypack_manifest m;

	printf("what an update adds\n");
	check(manifest(&m, "block-drop", 32, 1, "native",
	               "asks rumble When a line clears\nasks lights They count your lines\n") &&
	      store_more(&m, ZYAPP_RUMBLE | ZYAPP_LIGHTS, rec) == 0, "the same asks, all allowed: nothing, it installs by itself");
	check(manifest(&m, "block-drop", 32, 1, "native", "asks rumble When a line clears\n") &&
	      store_more(&m, ZYAPP_RUMBLE, rec) == ZYAPP_LIGHTS, "one thing more: that thing");
	check(manifest(&m, "block-drop", 32, 1, "native", "") &&
	      store_more(&m, 0, rec) == (ZYAPP_RUMBLE | ZYAPP_LIGHTS), "an app that asked for nothing: everything it now asks");
	check(manifest(&m, "block-drop", 32, 1, "native",
	               "asks rumble When a line clears\nasks lights They count your lines\n") &&
	      store_more(&m, ZYAPP_RUMBLE, rec) == ZYAPP_LIGHTS,
	      "asked for before but never allowed (no yes on the card): asked now");
	check(manifest(&m, "block-drop", 32, 1, "native",
	               "asks rumble When a line clears\nasks lights They count your lines\nasks internet Scores\n") &&
	      store_more(&m, ZYAPP_RUMBLE | ZYAPP_LIGHTS | ZYAPP_INTERNET, rec) == 0, "an update that asks for less: nothing");
	check(manifest(&m, "page-turner", 4, 1, "native", "asks internet To fetch a book's cover\nfolder Books\n") &&
	      store_more(&m, ZYAPP_INTERNET | ZYAPP_FOLDER, pt) == 0, "the same card folder: nothing");
	check(manifest(&m, "page-turner", 4, 1, "native", "asks internet To fetch a book's cover\nfolder Comics\n") &&
	      store_more(&m, ZYAPP_INTERNET | ZYAPP_FOLDER, pt) == ZYAPP_FOLDER,
	      "a card folder of another name is a new one, whatever was allowed");
	check(manifest(&m, "page-turner", 4, 1, "native", "asks internet To fetch a book's cover\n") &&
	      store_more(&m, ZYAPP_INTERNET, pt) == ZYAPP_FOLDER, "a first card folder: asked");
	check(store_more(NULL, 0, rec) == 0 && store_more(&m, 0, NULL) == 0, "nothing to compare: nothing");
	/* The whole card: an update that adds it always waits */
	{
		const appcat_app *fd = appcat_find(&CAT, "file-desk");

		check(manifest(&m, "file-desk", 5, 1, "native", "folder Inbox\n") &&
		      store_more(&m, ZYAPP_FOLDER, fd) == ZYAPP_CARD, "an update that adds the whole card: that word, and it waits");
		check(manifest(&m, "file-desk", 5, 1, "native", "") &&
		      store_more(&m, 0, fd) == (ZYAPP_CARD | ZYAPP_FOLDER), "...to an app that asked for nothing: the card and its folder");
		check(manifest(&m, "file-desk", 5, 1, "native", "asks card To copy, move and rename your files\nfolder Inbox\n") &&
		      store_more(&m, ZYAPP_CARD | ZYAPP_FOLDER, fd) == 0, "the card asked for and allowed already: nothing, it installs by itself");
		check(store_more(&m, ZYAPP_FOLDER, fd) == ZYAPP_CARD,
		      "the card asked for before and never allowed: asked now, the folder's yes does not cover it");
		check(store_more(&m, ZYAPP_CARD, fd) == ZYAPP_FOLDER,
		      "...and the card's yes does not cover a folder that was never allowed: each word is its own");
		check(manifest(&m, "file-desk", 5, 1, "native", "asks card To copy, move and rename your files\nfolder Files\n") &&
		      store_more(&m, ZYAPP_CARD | ZYAPP_FOLDER, fd) == ZYAPP_FOLDER,
		      "an app with the whole card whose folder gets another name: the folder is asked again");
	}
}

static const char *line(const appcat *cat, const char *id, long build, bool from_card)
{
	static char out[STORE_LINE];

	store_state_line(cat, 1, id, build, from_card, out, sizeof out);
	return out;
}

static void state(void)
{
	char small[8];

	printf("state.txt's line for an installed app\n");
	check(!strcmp(line(&CAT, "block-drop", 32, false), "block-drop update 3.3.0\n"), "an older build than the list's: update, with the new version");
	check(!line(&CAT, "block-drop", 33, false)[0] && !line(&CAT, "block-drop", 34, false)[0],
	      "the list's build, and a newer one: nothing to say");
	check(!strcmp(line(&CAT, "moss-quest", 9, false), "moss-quest stopped It sent data it did not say it would.\n"),
	      "the build a stop line names: stopped, with the catalog's reason whole");
	check(!strcmp(line(&CAT, "moss-quest", 1, false), "moss-quest stopped It sent data it did not say it would.\n"),
	      "an older build than the stop's: stopped");
	check(!line(&CAT, "moss-quest", 10, false)[0], "a build above the stop's: nothing to say");
	check(!strcmp(line(&CAT, "lap-timer", 3, false), "lap-timer stopped It wrote outside its folder.\n"),
	      "stopped, and the list has a safe build: stopped wins over update");
	check(!line(&CAT, "lap-timer", 4, false)[0], "the safe build on the card: nothing to say");
	check(!strcmp(line(&CAT, "dice-tray", 7, false), "dice-tray left\n"), "an app a left line names: left");
	check(!strcmp(line(&CAT, "old-game", 2, false), "old-game left\n"), "an app the list does not have at all: left");
	check(!line(&CAT, "block-drop", 32, true)[0] && !line(&CAT, "old-game", 2, true)[0] &&
	      !line(&CAT, "dice-tray", 7, true)[0], "from the card: no update, and never left");
	check(!strcmp(line(&CAT, "moss-quest", 9, true), "moss-quest stopped It sent data it did not say it would.\n"),
	      "from the card, and a stop covers its build: stopped all the same");
	check(!line(&CAT, "pck-game", 1, false)[0],
	      "an update whose runtime this system does not start: not offered, and not left");
	check(!line(NULL, "block-drop", 32, false)[0] && !line(NULL, "old-game", 2, false)[0], "no list: nothing is said of any app");
	check(!line(&CAT, "../block-drop", 32, false)[0] && !line(&CAT, "", 1, false)[0] && !line(&CAT, NULL, 1, false)[0],
	      "a name that is no id: no line");
	store_state_line(&CAT, 1, "block-drop", 32, false, small, sizeof small);
	check(strlen(small) < sizeof small, "a line longer than its room is cut inside the room");
	check(store_starts(appcat_find(&CAT, "block-drop"), 1) && !store_starts(appcat_find(&CAT, "pck-game"), 1) &&
	      !store_starts(NULL, 1), "what this system starts: a native app of its level");
}

static void names(void)
{
	static const char *const HOSTILE[] = {
		"../Up", "..", ".", "Books/..", "Books/../../etc", "/etc", "A/B", ".hidden", "", "Roms", "roms", "ROMS",
		"Saves", "Apps", "apps", "ZyperOS", "zyperos", "CON", "nul", "COM1", "Books ", " Books", "Two  Spaces",
		"books", "Bo\\oks", "Books\n", "System Volume Information", "Developer",
	};
	char out[80], small[10];
	size_t i;
	bool none = true;

	printf("the names made from someone else's word\n");
	check(store_partial_name("block-drop", 32, ".zyper", out, sizeof out) && !strcmp(out, "block-drop-32.zyper"),
	      "a download's name: the id, a dash, the build");
	check(store_partial_name("block-drop", 32, ".d", out, sizeof out) && !strcmp(out, "block-drop-32.d"),
	      "and the folder its manifest is copied into");
	check(!store_partial_name("../block-drop", 32, ".zyper", out, sizeof out) && !out[0] &&
	      !store_partial_name("block/drop", 32, ".zyper", out, sizeof out) && !out[0] &&
	      !store_partial_name("Block-Drop", 32, ".zyper", out, sizeof out) &&
	      !store_partial_name(".store", 32, ".zyper", out, sizeof out) &&
	      !store_partial_name(NULL, 32, ".zyper", out, sizeof out), "no name from a word that is no id");
	check(!store_partial_name("block-drop", 0, ".zyper", out, sizeof out) &&
	      !store_partial_name("block-drop", -1, ".zyper", out, sizeof out) &&
	      !store_partial_name("block-drop", 1000000000L, ".zyper", out, sizeof out), "nor from a build that is none");
	check(!store_partial_name("block-drop", 32, ".zyper", small, sizeof small) && !small[0],
	      "nor a name cut short: whole or none");
	check(store_partial_of("block-drop-32.zyper", "block-drop") && store_partial_of("block-drop-7.d", "block-drop"),
	      "a download is its app's, whatever its build");
	check(!store_partial_of("block-drop-32.zyper", "block") && !store_partial_of("block-drop-32.zyper", "drop") &&
	      !store_partial_of("block-drop-2-32.zyper", "block-drop"), "and not an app's whose id it starts with");
	check(!store_partial_of("block-drop-.zyper", "block-drop") && !store_partial_of("block-drop-x.zyper", "block-drop") &&
	      !store_partial_of("block-drop-32.zyper.tmp", "block-drop") && !store_partial_of("block-drop-32", "block-drop") &&
	      !store_partial_of("block-drop", "block-drop") && !store_partial_of(NULL, "block-drop") &&
	      !store_partial_of("block-drop-32.zyper", NULL) && !store_partial_of("-32.zyper", ""),
	      "anything else in the folder is not a download of it");
	check(store_card_folder("/mnt/SDCARD", "Books", out, sizeof out) && !strcmp(out, "/mnt/SDCARD/Books"),
	      "a card folder an app may name: at the card's top");
	check(store_card_folder("/mnt/SDCARD", "Comic Books 2", out, sizeof out) && !strcmp(out, "/mnt/SDCARD/Comic Books 2"),
	      "words and digits with single spaces");
	for (i = 0; i < sizeof HOSTILE / sizeof HOSTILE[0]; i++) {
		memset(out, 'x', sizeof out);
		if (store_card_folder("/mnt/SDCARD", HOSTILE[i], out, sizeof out) || out[0]) {
			printf("       \"%s\" gave the path \"%.60s\"\n", HOSTILE[i], out);
			none = false;
		}
	}
	check(none, "names that leave the card's top, are the card's own or break the rule (.., a path, a dot folder, "
	            "Roms in any case, CON, a small first letter): no path made of any");
	check(!store_card_folder("/mnt/SDCARD", NULL, out, sizeof out) && !store_card_folder(NULL, "Books", out, sizeof out) &&
	      !store_card_folder("card", "Books", out, sizeof out), "no name, no card, a card not named from /: no path");
	check(!store_card_folder("/mnt/SDCARD", "Books", small, sizeof small) && !small[0], "a path cut short is no path");
}

/* The status file as it is written, without its last two lines (pid, time) */
static const char *written(const store_status *s)
{
	static char text[2048];
	char *pid;
	FILE *f;
	size_t n;

	text[0] = 0;
	store_status_write(s);
	if (!(f = fopen(s->path, "r"))) return text;
	n = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[n] = 0;
	if ((pid = strstr(text, "pid "))) {
		/* What follows is the program and the time, each a number */
		long p = 0;
		long long t = 0;

		if (sscanf(pid, "pid %ld\ntime %lld\n", &p, &t) != 2 || p != (long)getpid() || t <= 0) return "no pid and time";
		*pid = 0;
	}
	return text;
}

static void status(void)
{
	char path[] = "/tmp/zystore-check.XXXXXX";
	int fd = mkstemp(path);
	store_status s;

	printf("the status file's lines\n");
	if (fd < 0) {
		check(0, "a file to write the status to");
		return;
	}
	close(fd);
	memset(&s, 0, sizeof s);
	s.path = path;
	snprintf(s.state, sizeof s.state, "downloading");
	snprintf(s.cmd, sizeof s.cmd, "update");
	snprintf(s.id, sizeof s.id, "block-drop");
	s.build = 33;
	snprintf(s.version, sizeof s.version, "3.3.0");
	s.done = 1200;
	s.total = 1800;
	snprintf(s.message, sizeof s.message, "block-drop 3.3.0, build 33, 1800 bytes");
	check(!strcmp(written(&s), "state downloading\ncmd update\nid block-drop\nbuild 33\nversion 3.3.0\ndone 1200\n"
	                           "total 1800\nmessage block-drop 3.3.0, build 33, 1800 bytes\n"),
	      "a download: state, cmd, id, build, version, done, total, message, then pid and time");
	memset(&s, 0, sizeof s);
	s.path = path;
	snprintf(s.state, sizeof s.state, "done");
	snprintf(s.cmd, sizeof s.cmd, "refresh");
	s.seq = 1842;
	s.apps = 14;
	check(!strcmp(written(&s), "state done\ncmd refresh\nseq 1842\napps 14\n"), "a refresh: seq and apps");
	snprintf(s.state, sizeof s.state, "space");
	s.need = 201887436;
	snprintf(s.more, sizeof s.more, "rumble");
	check(!strcmp(written(&s), "state space\ncmd refresh\nseq 1842\napps 14\nneed 201887436\n"),
	      "need in state space, and more only in state asks");
	snprintf(s.state, sizeof s.state, "asks");
	check(!strcmp(written(&s), "state asks\ncmd refresh\nseq 1842\napps 14\nmore rumble\n"), "more in state asks, and need not");
	memset(&s, 0, sizeof s);
	s.path = path;
	snprintf(s.state, sizeof s.state, "nothing");
	snprintf(s.cmd, sizeof s.cmd, "auto");
	s.counted = true;
	s.waiting = 2;
	check(!strcmp(written(&s), "state nothing\ncmd auto\nupdated 0\nwaiting 2\n"), "auto: updated and waiting, 0 too");
	memset(&s, 0, sizeof s);
	s.path = path;
	snprintf(s.state, sizeof s.state, "fetching");
	snprintf(s.cmd, sizeof s.cmd, "art");
	snprintf(s.id, sizeof s.id, "block-drop");
	s.files_done = 1;
	s.files_total = 3;
	check(!strcmp(written(&s), "state fetching\ncmd art\nid block-drop\nfiles 1 3\n"), "art: files");
	unlink(path);
}

int main(void)
{
	char why[APPCAT_WHY_MAX];

	printf("zystore: the store's rules\n");
	if (appcat_parse(LIST, sizeof LIST - 1, 1, ARENA, sizeof ARENA, &CAT, why, sizeof why) != APPCAT_OK) {
		printf("  FAIL the check's own list is refused: %s\n", why);
		return 1;
	}
	words();
	match();
	more();
	state();
	names();
	status();
	printf("zystore rules: %d failed\n", fails);
	return fails ? 1 : 0;
}
