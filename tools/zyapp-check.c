/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-zyapp: an installed app's start, the parts that need no Linux
 * (src/zyapp.h). Where its files are, from an id held to its rule first;
 * what the player allowed, read from the allowed file's text; and from a
 * manifest read by src/zypack.c the exact command line for the box, each one
 * read back by zyrun's own reader (src/zyrun.c), as zyrun will read it:
 * nothing asked for; internet asked for and allowed, asked for and not
 * allowed, allowed and not asked for; a card folder the same three ways;
 * every permission at once; the motor, the whole card with and without the
 * second card's stage, the equalizer's files and the folders the player
 * picked. What the launcher says of the system, read from its file's text
 * line by line and held to each name's rule; cardslot's state file as the
 * second card's keeper reads it; and the folders file, read and written.
 * And what does not start: a pack that is another
 * app's, a runtime that is not native, a later API level, and ids, programs
 * and card folders that would leave their place, in a manifest filled by
 * hand as no reader would, none of which reaches a path. And the manifest
 * as the in-game menu's Controls pages over the app (src/appdoc.h): its name
 * for the heading, a row for each `control` line in the file's order, the
 * buttons as the pages print them, the maker's words whole, and a manifest
 * read from a folder only when it is this app's. */
#include "appdoc.h"
#include "appenv.h"
#include "cardown.h"
#include "pickfolder.h"
#include "zyapp.h"
#include "zyrun.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails;

/* What an app asks the system to change on a card, and the doer of it
 * (tools/zyapp-check.cards.c): how many of its rows failed */
int cards_check(void);

static void check(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

#define APPS  "/mnt/SDCARD/Apps"
#define CARD  "/mnt/SDCARD"
#define MOUNT "/tmp/app"

/* A manifest as a maker writes it, with `more` after its needed keys */
static bool manifest(zypack_manifest *m, const char *id, const char *runtime, const char *more)
{
	char text[2048], why[ZYPACK_WHY_MAX];
	int n = snprintf(text, sizeof text,
	                 "zyper-pack 1\nid %s\nname Block Drop\nby kaori\nkind games\nwhat Puzzle game\n"
	                 "line Falling blocks, forty lines, one more try.\nversion 3.2.0\nbuild 32\napi 1\n"
	                 "runtime %s\n%slicense GPL-3.0-or-later\n"
	                 "source https://git.example.org/kaori/block-drop\n%s",
	                 id, runtime, strcmp(runtime, "native") ? "" : "exec bin/aarch64/block-drop\n", more);

	if (n <= 0 || n >= (int)sizeof text) return false;
	if (zypack_parse(text, (size_t)n, m, why, sizeof why)) return true;
	printf("       the check's own manifest is refused: %s\n", why);
	return false;
}

/* The plan's words, a space between them, as a line to compare */
static const char *line_of(const struct zyapp_plan *p)
{
	static char line[1024];
	size_t at = 0;
	int i;

	line[0] = '\0';
	for (i = 0; i < p->argc && at < sizeof line; i++)
		at += (size_t)snprintf(line + at, sizeof line - at, "%s%s", i ? " " : "", p->argv[i]);
	return line;
}

/* One start: the manifest's extra lines, the allowed file's text, and the
 * command line and ZY_ALLOWED it must give; then that line as zyrun reads
 * it, with the same folders and the same program */
static void starts(const char *what, const char *more, const char *allowed_text, const char *want_line,
                   const char *want_env)
{
	struct zyapp_where w;
	struct zyapp_plan p;
	struct zyrun_plan z;
	zypack_manifest m;
	const char *at;
	enum zyapp_bad bad;
	int ok;

	if (!manifest(&m, "block-drop", "native", more)) {
		check(0, what);
		return;
	}
	ok = zyapp_where(APPS, "block-drop", &w) == ZYAPP_OK;
	bad = ok ? zyapp_plan(&m, "block-drop", zyapp_allowed(allowed_text, strlen(allowed_text)), &w, CARD,
	                      MOUNT, NULL, &p)
	         : ZYAPP_BAD_ID;
	ok = ok && bad == ZYAPP_OK && !strcmp(line_of(&p), want_line) && !strcmp(p.allowed, want_env) &&
	     p.argv[p.argc] == NULL && p.argc < ZYAPP_ARGV;
	/* ...and zyrun takes it, and means the same by it */
	if (ok) {
		ok = zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.net == p.net &&
		     !z.cards && !z.keys && !z.rumble && !p.rumble && !z.fb &&
		     !z.eq[0] && z.cache && !strcmp(z.cache, APPS "/block-drop/cache") &&
		     !strcmp(z.app, MOUNT) && !strcmp(z.data, APPS "/block-drop/data") &&
		     !strcmp(z.cmd[0], "/app/bin/aarch64/block-drop") && z.cmd[1] == NULL &&
		     z.folders == (p.folder[0] ? 1 : 0) &&
		     (!z.folders || (!strcmp(z.folder[0].src, p.folder) && !strcmp(z.folder[0].name, m.folder)));
	}
	check(ok, what);
	if (!ok) printf("       got \"%s\" (%s), ZY_ALLOWED \"%s\"\n", bad == ZYAPP_OK ? line_of(&p) : "",
	                zyapp_bad_text(bad), bad == ZYAPP_OK ? p.allowed : "");
}

#define ZYRUN ZYAPP_ZYRUN
#define CACHE "--cache " APPS "/block-drop/cache"
#define TAIL  "--app " MOUNT " --data " APPS "/block-drop/data -- /app/bin/aarch64/block-drop"

static void command_lines(void)
{
	printf("the command line for the box\n");
	starts("nothing asked for, nothing allowed: its pack and its folder alone", "", "", ZYRUN " " CACHE " " TAIL, "");
	starts("nothing asked for, everything allowed: the same, the manifest says what it can have", "",
	       "rumble\nlights\ninternet\nfolder\n", ZYRUN " " CACHE " " TAIL, "");
	starts("internet asked for and allowed: --net", "asks internet High scores\n", "internet\n",
	       ZYRUN " --net " CACHE " " TAIL, "internet");
	starts("internet asked for and not allowed: no --net", "asks internet High scores\n", "rumble\n",
	       ZYRUN " " CACHE " " TAIL, "");
	starts("internet asked for with no allowed file at all: no --net", "asks internet High scores\n", "",
	       ZYRUN " " CACHE " " TAIL, "");
	starts("internet allowed and not asked for: no --net; the motor asked for and allowed: ZY_ALLOWED says "
	       "so, and with no pipe given for it the box has none",
	       "asks rumble When a line clears\n", "internet\nrumble\n", ZYRUN " " CACHE " " TAIL, "rumble");
	starts("the motor asked for and not allowed: nothing", "asks rumble When a line clears\n", "lights\n",
	       ZYRUN " " CACHE " " TAIL, "");
	starts("the whole card asked for and allowed, with no stage of a keeper's given: ZY_ALLOWED says so, "
	       "and no card is in the box, which a card reaches by a stage alone",
	       "asks card Your files\n", "card\n", ZYRUN " " CACHE " " TAIL, "card");
	starts("the whole card asked for and not allowed: nothing", "asks card Your files\n", "folder\nrumble\n",
	       ZYRUN " " CACHE " " TAIL, "");
	starts("\"card\" allowed and not asked for: nothing", "folder Books\n", "card\n", ZYRUN " " CACHE " " TAIL, "");
	starts("a card folder named and allowed: --folder, the card's folder and its name",
	       "folder Books\n", "folder\n", ZYRUN " " CACHE " --folder " CARD "/Books Books " TAIL, "folder");
	starts("a card folder named and not allowed: no --folder", "folder Books\n", "internet\n",
	       ZYRUN " " CACHE " " TAIL, "");
	starts("\"folder\" allowed with no folder named: no --folder", "", "folder\n", ZYRUN " " CACHE " " TAIL, "");
	{
		struct zyapp_where w;
		struct zyapp_plan p;
		zypack_manifest m;
		int ok = manifest(&m, "block-drop", "native", "folder Comic Books\n") &&
		         zyapp_where(APPS, "block-drop", &w) == ZYAPP_OK &&
		         zyapp_plan(&m, "block-drop", ZYAPP_FOLDER, &w, CARD, MOUNT, NULL, &p) == ZYAPP_OK;

		check(ok && p.argc == 12 && !strcmp(p.argv[3], "--folder") && !strcmp(p.argv[4], CARD "/Comic Books") &&
		      !strcmp(p.argv[5], "Comic Books") && !strcmp(p.folder, CARD "/Comic Books"),
		      "a card folder of two words: one word of the command line each for its path and its name");
	}
	starts("everything asked for and allowed: --net first, then --folder; ZY_ALLOWED in its order",
	       "asks lights They count your lines\nasks internet High scores\nasks rumble When a line clears\n"
	       "asks card Your files\nfolder Books\n",
	       "folder\r\ninternet\r\n  lights \r\ncard\r\nrumble\r\n",
	       ZYRUN " --net " CACHE " --folder " CARD "/Books Books " TAIL,
	       "rumble lights internet card folder");
}

/* What a start is given beyond the app: the cards' stage, the equalizer's
 * files, the folders the player picked, a script */
static void more_lines(void)
{
	static const struct zyapp_picks picks = { { "my comics", "Books", "Fotos 2024", "BOOKS" }, 4 };
	struct zyapp_more more = { NULL, "/run/zyperos/cards.412", { "/run/zyperos/eq", "/run/zyperos/app_eq.conf",
	                                                              "/run/zyperos/app_eq.hook" }, NULL, NULL, NULL, NULL, false, false };
	struct zyapp_where w;
	struct zyapp_plan p;
	struct zyrun_plan z;
	zypack_manifest m;
	const char *at;
	int ok;

	printf("what a start is given beyond the app\n");
	zyapp_where(APPS, "block-drop", &w);
	ok = manifest(&m, "block-drop", "native", "asks card Your files\n") &&
	     zyapp_plan(&m, "block-drop", ZYAPP_CARD, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && p.card && !strcmp(line_of(&p), ZYRUN " " CACHE " --cards /run/zyperos/cards.412 --eq "
	                                 "/run/zyperos/eq /run/zyperos/app_eq.conf /run/zyperos/app_eq.hook " TAIL) &&
	      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.cards &&
	      !strcmp(z.cards, "/run/zyperos/cards.412") && z.eq[2] && !strcmp(z.eq[2], "/run/zyperos/app_eq.hook"),
	      "the whole card with its keeper's stage given: --cards, the stage, and never the card's own top; "
	      "the equalizer's three files: --eq");
	{
		int i, named = 0;

		for (i = 0; ok && i < p.argc; i++) named += !strcmp(p.argv[i], CARD);
		check(ok && !named, "the card's top as the system has it is no word of the box's command line");
	}
	/* A send to another handheld is asked on the stage's pipes: the word
	 * for it goes to the box only with them */
	more.send = true;
	ok = zyapp_plan(&m, "block-drop", ZYAPP_CARD, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && strstr(line_of(&p), " --cards /run/zyperos/cards.412 --send ") &&
	      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.send && z.cards,
	      "a handheld that sends for an app, and the card allowed with its stage: --send, right after --cards");
	ok = zyapp_plan(&m, "block-drop", ZYAPP_RUMBLE | ZYAPP_FOLDER, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !strstr(line_of(&p), "--send") && !strstr(line_of(&p), "--cards"),
	      "the card not allowed: no --send, as there are no pipes to ask a send on");
	more.send = false;
	ok = zyapp_plan(&m, "block-drop", ZYAPP_CARD, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !strstr(line_of(&p), "--send") && strstr(line_of(&p), "--cards"),
	      "a handheld that sends nothing for an app: the card and no --send");
	ok = zyapp_plan(&m, "block-drop", ZYAPP_RUMBLE | ZYAPP_FOLDER, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !strcmp(line_of(&p), ZYRUN " " CACHE " --eq /run/zyperos/eq /run/zyperos/app_eq.conf "
	                                 "/run/zyperos/app_eq.hook " TAIL),
	      "a stage given and the card not allowed: no --cards, no card is ever in the box without it");
	ok = manifest(&m, "block-drop", "native", "") &&
	     zyapp_plan(&m, "block-drop", ~0u, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !strstr(line_of(&p), "--card"), "nor for an app that never asked for the card, whatever is allowed");
	/* The app's pipe to portkeys: every app has it, where there is one (it
	 * says "the pause is taken" on it). The motor is its own word, only
	 * with rumble asked for and allowed */
	more.rumble = "/run/zyperos/app_rumble";
	ok = manifest(&m, "block-drop", "native", "asks rumble When a line clears\n") &&
	     zyapp_plan(&m, "block-drop", ZYAPP_RUMBLE, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && p.rumble && p.motor && !strcmp(p.allowed, "rumble") &&
	      !strcmp(line_of(&p), ZYRUN " " CACHE " --eq /run/zyperos/eq /run/zyperos/app_eq.conf "
	                           "/run/zyperos/app_eq.hook --rumble /run/zyperos/app_rumble --motor " TAIL) &&
	      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.rumble && z.motor &&
	      !strcmp(z.rumble, "/run/zyperos/app_rumble"),
	      "the motor asked for and allowed, the pipe's folder given: --rumble, the folder, and --motor");
	ok = zyapp_plan(&m, "block-drop", ZYAPP_INTERNET | ZYAPP_LIGHTS | ZYAPP_CARD | ZYAPP_FOLDER, &w, CARD, MOUNT,
	                &more, &p) == ZYAPP_OK;
	check(ok && p.rumble && !p.motor && strstr(line_of(&p), "--rumble /run/zyperos/app_rumble ") &&
	      !strstr(line_of(&p), "--motor") && !p.allowed[0] &&
	      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.rumble && !z.motor,
	      "asked for and not allowed: the pipe all the same, and no --motor, whatever else is allowed");
	ok = manifest(&m, "block-drop", "native", "") &&
	     zyapp_plan(&m, "block-drop", ~0u, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && p.rumble && !p.motor && strstr(line_of(&p), "--rumble /run/zyperos/app_rumble ") &&
	      !strstr(line_of(&p), "--motor"),
	      "allowed and never asked for: the pipe, and no --motor, as an app has no motor it did not ask for");
	/* The LEDs' pipe: only with lights asked for and allowed */
	more.lights = "/run/zyperos/app_lights";
	ok = manifest(&m, "block-drop", "native", "asks lights They count your lines\n") &&
	     zyapp_plan(&m, "block-drop", ZYAPP_LIGHTS, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && p.lights && !strcmp(p.allowed, "lights") && strstr(line_of(&p), " --lights /run/zyperos/app_lights ") &&
	      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.lights &&
	      !strcmp(z.lights, "/run/zyperos/app_lights") && !z.motor,
	      "the LEDs asked for and allowed, their pipe's folder given: --lights, the folder, and no motor with it");
	ok = zyapp_plan(&m, "block-drop", ZYAPP_RUMBLE | ZYAPP_INTERNET | ZYAPP_CARD | ZYAPP_FOLDER, &w, CARD, MOUNT,
	                &more, &p) == ZYAPP_OK;
	check(ok && !p.lights && !strstr(line_of(&p), "--lights") && !p.allowed[0],
	      "asked for and not allowed: no --lights, whatever else is allowed");
	ok = manifest(&m, "block-drop", "native", "") &&
	     zyapp_plan(&m, "block-drop", ~0u, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !p.lights && !strstr(line_of(&p), "--lights"),
	      "allowed and never asked for: no --lights, an app has no pipe it did not ask for");
	more.lights = "run/lights";
	check(zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_BAD_DIR && !p.argc,
	      "a folder for the LEDs' pipe not named from / is refused");
	more.lights = NULL;
	/* The system's certificates file: only with the internet asked for and
	 * allowed, and then right after --net */
	more.ca = CARD "/ZyperOS/cacert.pem";
	ok = manifest(&m, "block-drop", "native", "asks internet To fetch the news\n") &&
	     zyapp_plan(&m, "block-drop", ZYAPP_INTERNET, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && p.net && strstr(line_of(&p), ZYRUN " --net --ca " CARD "/ZyperOS/cacert.pem " CACHE) == line_of(&p) &&
	      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.net && z.ca && !strcmp(z.ca, CARD "/ZyperOS/cacert.pem"),
	      "the internet asked for and allowed, the certificates file given: --net --ca, the file");
	ok = zyapp_plan(&m, "block-drop", ZYAPP_RUMBLE | ZYAPP_CARD, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !p.net && !strstr(line_of(&p), " --ca ") && zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && !z.ca,
	      "asked for and not allowed: no --ca, and the box's line still parses");
	ok = manifest(&m, "block-drop", "native", "") &&
	     zyapp_plan(&m, "block-drop", ~0u, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !strstr(line_of(&p), " --ca "), "allowed and never asked for: no --ca, an app without the internet has no such file");
	more.ca = "cacert.pem";
	check(zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_BAD_DIR && !p.argc,
	      "a certificates file not named from / is refused");
	more.ca = NULL;
	more.rumble = "run/rumble";
	check(zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_BAD_DIR && !p.argc,
	      "the motor's folder not named from /: refused");
	more.rumble = NULL;
	ok = manifest(&m, "block-drop", "native", "asks rumble When a line clears\n") &&
	     zyapp_plan(&m, "block-drop", ZYAPP_RUMBLE, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !p.rumble && !p.motor && !strstr(line_of(&p), "--rumble") && !strstr(line_of(&p), "--motor"),
	      "no pipe on this handheld (no portkeys): none, and no --motor either, though the motor is allowed");
	more.stage = NULL;
	more.eq[0] = NULL;
	more.picks = &picks;
	ok = manifest(&m, "block-drop", "native", "folder Books\n") &&
	     zyapp_plan(&m, "block-drop", ZYAPP_FOLDER, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !strcmp(line_of(&p), ZYRUN " " CACHE " --folder " CARD "/Books Books --folder " CARD
	                                 "/my comics my comics --folder " CARD "/Fotos 2024 Fotos 2024 " TAIL) &&
	      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.folders == 3 &&
	      !strcmp(z.folder[1].name, "my comics") && !strcmp(z.folder[2].src, CARD "/Fotos 2024") &&
	      !strcmp(p.picked, "my comics/Fotos 2024"),
	      "the folders the player picked: --folder each, after the manifest's own; one of its name in any "
	      "case is the one folder already there");
	ok = manifest(&m, "block-drop", "native", "") &&
	     zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !strcmp(line_of(&p), ZYRUN " " CACHE " --folder " CARD "/my comics my comics --folder " CARD
	                                 "/Books Books --folder " CARD "/Fotos 2024 Fotos 2024 " TAIL) &&
	      !p.allowed[0] && !strcmp(p.picked, "my comics/Books/Fotos 2024") && strlen(p.picked) < sizeof p.picked,
	      "a pick needs no permission: the player chose it; ZY_ALLOWED says nothing of it, ZY_PICKED names them");
	{
		static const struct zyapp_picks wild = { { "Roms", "../Saves", ".userdata", "ok folder" }, 4 };

		more.picks = &wild;
		ok = zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
		check(ok && !strcmp(line_of(&p), ZYRUN " " CACHE " --folder " CARD "/ok folder ok folder " TAIL) &&
		      !strcmp(p.picked, "ok folder"),
		      "a pick filled by hand as no reader would (Roms, a path, a dot folder): never a folder of the box");
	}
	more.picks = NULL;
	more.keys = "/run/zyperos/start.keys";
	ok = zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !strcmp(line_of(&p), ZYRUN " " CACHE " --keys /run/zyperos/start.keys " TAIL) &&
	      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.keys &&
	      !strcmp(z.keys, "/run/zyperos/start.keys"),
	      "a script given: --keys, the file, which zyrun takes with the cache every app has");
	more.keys = "start.keys";
	check(zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_BAD_DIR && !p.argc,
	      "a script not named from /: refused");
	more.keys = NULL;
	more.fb = true;
	ok = zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_OK;
	check(ok && !strcmp(line_of(&p), ZYRUN " " CACHE " --fb " TAIL) &&
	      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.fb && !z.net && !z.keys,
	      "the frame buffer's node given, on a handheld whose SDL asks it for the screen's size: --fb, for "
	      "an app that asked for nothing");
	more.fb = false;
	more.stage = "run/stage";
	check(zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_BAD_DIR && !p.argc,
	      "a stage not named from /: refused");
	more.stage = NULL;
	/* All of it at once: the most words the box's command line has */
	{
		static const struct zyapp_picks four = { { "One", "Two", "Three", "Four" }, 4 };
		const struct zyapp_more all = { .picks = &four, .stage = "/run/zyperos/cards.412",
			.eq = { "/run/zyperos/eq", "/run/zyperos/app_eq.conf", "/run/zyperos/app_eq.hook" },
			.rumble = "/run/zyperos/app_rumble", .lights = "/run/zyperos/app_lights",
			.keys = "/run/zyperos/start.keys", .ca = CARD "/ZyperOS/cacert.pem", .fb = true, .send = true };

		ok = manifest(&m, "block-drop", "native", "folder Books\nasks lights They count your lines\n"
		              "asks internet High scores\nasks rumble When a line clears\nasks card Your files\n") &&
		     zyapp_plan(&m, "block-drop", ~0u, &w, CARD, MOUNT, &all, &p) == ZYAPP_OK;
		check(ok && p.argc == 42 && p.argc < ZYAPP_ARGV && !p.argv[p.argc] &&
		      zyrun_parse(p.argc, (char **)p.argv, &z, &at) == ZYRUN_OK && z.folders == 5 && z.ca && z.lights && z.send,
		      "an app given all there is and four picked folders: every word has its place, and NULL after the last");
	}
	more.eq[0] = "/run/zyperos/eq";
	more.eq[1] = "conf";
	more.eq[2] = "/h";
	check(zyapp_plan(&m, "block-drop", 0, &w, CARD, MOUNT, &more, &p) == ZYAPP_BAD_DIR && !p.argc,
	      "nor one of the equalizer's files");
}

/* The launcher's file */
static void system_says(void)
{
	static const char GOOD[] =
		"ZY_FACTS /usr/share/zyperos/sdk/facts/r36s.txt\nZY_THEME dark\nZY_TONE deepblue\nZY_ACCENT teal\n"
		"ZY_LANG pt-BR\nZY_SOUNDS /usr/share/zyperos/card/ZyperOS/res/sounds/wood\nZY_SOUND_LEVEL 80\n"
		"ZY_CLOCK 12\nTZ America/Sao_Paulo\nZY_RUMBLE_LEVEL 35\nZY_BATTERY_ICON bars\ncard2 1A2B-3C4D\n";
	static const struct {
		const char *line, *what;
	} BAD[] = {
		{ "ZY_FACTS /mnt/SDCARD/ZyperOS/facts.txt\n", "a facts file on the card" },
		{ "ZY_FACTS /usr/share/zyperos/../../etc/shadow\n", "a path that steps out by .." },
		{ "ZY_FACTS /usr/share/zyperos/sdk//facts\n", "a path with an empty part" },
		{ "ZY_FACTS /usr/share/zyperos/sdk/./facts\n", "a path with a . part" },
		{ "ZY_FACTS /usr/share/zyperos/\n", "the system's folder itself" },
		{ "ZY_FACTS /usr/share/zyperos/sdk/facts/\n", "a path ending in a slash" },
		{ "ZY_FACTS /usr/share/zyperos/a b\n", "a path with a space" },
		{ "ZY_FACTS /usr/share/zyperos/$(reboot)\n", "a path with a shell's marks" },
		{ "ZY_SOUNDS res/sounds/wood\n", "a voice's folder not named from the system's" },
		{ "ZY_THEME Dark\n", "a theme in another case" },
		{ "ZY_THEME auto\n", "Auto, which the launcher turns into one of the two" },
		{ "ZY_TONE deep blue\n", "a tone of two words" },
		{ "ZY_ACCENT #ff0000\n", "an accent that is no word" },
		{ "ZY_ACCENT abcdefghijklmnopq\n", "a word of 17 letters" },
		{ "ZY_LANG pt_BR\n", "a language with an underscore" },
		{ "ZY_LANG ../../etc\n", "a language that is a path" },
		{ "ZY_SOUND_LEVEL 101\n", "a level over 100" },
		{ "ZY_SOUND_LEVEL -1\n", "a level under 0" },
		{ "ZY_SOUND_LEVEL 080\n", "a level with a 0 before it" },
		{ "ZY_RUMBLE_LEVEL 3.5\n", "a level that is no whole number" },
		{ "TZ :/data/zone\n", "a zone that names a file" },
		{ "TZ /etc/shadow\n", "a zone that is a path" },
		{ "TZ America/../../x\n", "a zone that steps out by .." },
		{ "TZ <-03>3\n", "a zone that is a rule" },
		{ "TZ America/\n", "a zone ending in a slash" },
		{ "TZ America//Sao_Paulo\n", "a zone with an empty part" },
		{ "TZ America/Sao Paulo\n", "a zone of two words" },
		{ "ZY_CLOCK 25\n", "a clock that is neither" },
		{ "ZY_BATTERY_ICON \n", "a name with a space and no value" },
		{ "ZY_THEME\n", "a name with no value" },
		{ " ZY_THEME dark\n", "a line that starts with a space" },
		{ "ZY_THEME  dark\n", "two spaces before the value" },
		{ "ZY_THEME dark \n", "a space after the value" },
		{ "ZY_THEME dark\r\n", "a CRLF line" },
		{ "LD_PRELOAD /data/evil.so\n", "a name that is none of the file's" },
		{ "PATH /data\n", "PATH" },
		{ "ZY_ALLOWED internet\n", "ZY_ALLOWED, which is zyapp's own to say" },
		{ "ZY_APP_DIR /\n", "ZY_APP_DIR, which is zyrun's" },
		{ "zy_theme dark\n", "a name in another case" },
		{ "card2 ../x\n", "a serial that is a path" },
		{ "card2 1A2B 3C4D\n", "a serial of two words" },
		{ "\n", "an empty line" },
	};
	struct zyapp_env e;
	char big[ZYAPP_ENV_MAX + 64];
	size_t i;
	int ok;

	printf("what the launcher says of the system\n");
	zyapp_env_read(GOOD, strlen(GOOD), &e);
	check(!strcmp(e.value[ZYAPP_ENV_FACTS], "/usr/share/zyperos/sdk/facts/r36s.txt") &&
	      !strcmp(e.value[ZYAPP_ENV_THEME], "dark") && !strcmp(e.value[ZYAPP_ENV_TONE], "deepblue") &&
	      !strcmp(e.value[ZYAPP_ENV_ACCENT], "teal") && !strcmp(e.value[ZYAPP_ENV_LANG], "pt-BR") &&
	      !strcmp(e.value[ZYAPP_ENV_SOUNDS], "/usr/share/zyperos/card/ZyperOS/res/sounds/wood") &&
	      !strcmp(e.value[ZYAPP_ENV_SOUND_LEVEL], "80") && !strcmp(e.value[ZYAPP_ENV_CLOCK], "12") &&
	      !strcmp(e.value[ZYAPP_ENV_ZONE], "America/Sao_Paulo") && !strcmp(e.value[ZYAPP_ENV_RUMBLE_LEVEL], "35") && !strcmp(e.value[ZYAPP_ENV_BATTERY_ICON], "bars") &&
	      !strcmp(e.card2, "1A2B-3C4D") && e.passed == 0,
	      "every name with a value inside its rule: each read, and the second card's serial");
	check(!strcmp(zyapp_env_name(ZYAPP_ENV_FACTS), "ZY_FACTS") &&
	      !strcmp(zyapp_env_name(ZYAPP_ENV_BATTERY_ICON), "ZY_BATTERY_ICON") && !zyapp_env_name(ZYAPP_ENV_KEYS)[0] &&
	      !zyapp_env_name(-1)[0], "each is a variable of the SDK's, by its name");
	{
		/* What the launcher writes is what zyapp takes; a zone the
		 * launcher does not know is not said */
		static const char *const ZONE[] = { "America/Argentina/Buenos_Aires", "Etc/GMT-3", "UTC", "Asia/Ho_Chi_Minh" };
		appenv a = { .device = "r36s", .lang = "ja" };
		char text[1024];

		ok = 1;
		for (i = 0; i < sizeof ZONE / sizeof ZONE[0]; i++) {
			a.zone = ZONE[i];
			appenv_text(&a, text, sizeof text);
			zyapp_env_read(text, strlen(text), &e);
			if (strcmp(e.value[ZYAPP_ENV_ZONE], ZONE[i]) || e.passed) ok = 0;
		}
		a.zone = NULL;
		appenv_text(&a, text, sizeof text);
		check(ok && !strstr(text, "TZ") && !strcmp(zyapp_env_name(ZYAPP_ENV_ZONE), "TZ"),
		      "the player's time zone, as the launcher names it, is the app's TZ; with none, none is said");
	}
	ok = 1;
	for (i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
		char text[512];
		int k, any = 0;

		/* Between two good lines, which are still read */
		snprintf(text, sizeof text, "ZY_CLOCK 24\n%sZY_LANG ja\n", BAD[i].line);
		zyapp_env_read(text, strlen(text), &e);
		for (k = 0; k < ZYAPP_ENV_KEYS; k++)
			if (k != ZYAPP_ENV_CLOCK && k != ZYAPP_ENV_LANG && e.value[k][0]) any = 1;
		if (any || e.card2[0] || e.passed != 1 || strcmp(e.value[ZYAPP_ENV_CLOCK], "24") ||
		    strcmp(e.value[ZYAPP_ENV_LANG], "ja")) {
			printf("       taken, or the lines around it lost: %s\n", BAD[i].what);
			ok = 0;
		}
	}
	check(ok, "a line outside its rule is passed over and counted, and the lines around it are read: a path "
	          "off the system's folder or with .., a word that is none, a number out of range, a name that "
	          "is none of the file's (LD_PRELOAD, PATH, ZY_ALLOWED)");
	zyapp_env_read("ZY_THEME dark\nZY_THEME light\ncard2 AAAA\ncard2 BBBB\n", strlen("ZY_THEME dark\nZY_THEME light\ncard2 AAAA\ncard2 BBBB\n"), &e);
	check(!strcmp(e.value[ZYAPP_ENV_THEME], "dark") && !strcmp(e.card2, "AAAA") && e.passed == 2,
	      "a name given twice keeps its first value");
	zyapp_env_read("ZY_THEME dark\nZY_CLOCK 12", strlen("ZY_THEME dark\nZY_CLOCK 12"), &e);
	check(!strcmp(e.value[ZYAPP_ENV_THEME], "dark") && !e.value[ZYAPP_ENV_CLOCK][0] && e.passed == 1,
	      "a last line with no line end is one cut short: not read");
	zyapp_env_read("ZY_THEME dark\nZY_CLOCK 12\n", 14, &e);
	check(!strcmp(e.value[ZYAPP_ENV_THEME], "dark") && !e.value[ZYAPP_ENV_CLOCK][0],
	      "nothing read past the bytes it is given");
	memset(big, '\n', sizeof big);
	memcpy(big, "ZY_THEME dark\n", 14);
	zyapp_env_read(big, ZYAPP_ENV_MAX + 1, &e);
	check(!e.value[ZYAPP_ENV_THEME][0] && e.passed == 0, "a file over its size is no file");
	zyapp_env_read(NULL, 0, &e);
	check(!e.value[ZYAPP_ENV_THEME][0] && !e.card2[0], "no file: nothing said, and the library's own defaults hold");
}

static void second_card(void)
{
	static const char MOUNTED[] =
		"seq 12\nstate mounted\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n"
		"label GAMES\nserial 1A2B-3C4D\nsize 255869321216\nmount /mnt/SDCARD2\nchecked 1\nstatus 0\n";
	struct zyapp_card2 c;

	printf("the second card's state\n");
	zyapp_card2_read(MOUNTED, strlen(MOUNTED), &c);
	check(c.mounted && !strcmp(c.serial, "1A2B-3C4D") && !strcmp(c.mount, "/mnt/SDCARD2") &&
	      zyapp_card2_on(&c, "1A2B-3C4D"), "cardslot's file with the card mounted: its serial and where");
	check(!zyapp_card2_on(&c, "9999-0000") && !zyapp_card2_on(&c, "") && !zyapp_card2_on(&c, NULL) &&
	      !zyapp_card2_on(&c, "1a2b-3c4d"),
	      "another card in the slot, one the player was not asked about, is never the app's");
	zyapp_card2_read("seq 13\nstate ejected\nserial 1A2B-3C4D\nmount /mnt/SDCARD2\n", strlen("seq 13\nstate ejected\nserial 1A2B-3C4D\nmount /mnt/SDCARD2\n"), &c);
	check(!c.mounted && !zyapp_card2_on(&c, "1A2B-3C4D"), "ejected: not on");
	zyapp_card2_read("seq 14\nstate absent\nslot TF2\n", strlen("seq 14\nstate absent\nslot TF2\n"), &c);
	check(!c.mounted && !c.serial[0] && !c.mount[0] && !zyapp_card2_on(&c, "1A2B-3C4D"), "absent: not on");
	zyapp_card2_read("state mounted\nserial 1A2B-3C4D\nmount SDCARD2\n", strlen("state mounted\nserial 1A2B-3C4D\nmount SDCARD2\n"), &c);
	check(!zyapp_card2_on(&c, "1A2B-3C4D"), "a mount not named from /: not on");
	zyapp_card2_read("state mounted today\nserial 1A2B-3C4D\nmount /mnt/SDCARD2\n", strlen("state mounted today\nserial 1A2B-3C4D\nmount /mnt/SDCARD2\n"), &c);
	check(!c.mounted, "a state that only starts like mounted: not on");
	zyapp_card2_read("", strlen(""), &c);
	check(!zyapp_card2_on(&c, "1A2B-3C4D"), "no file: not on");
}

static void picked_folders(void)
{
	static const char *const NOT[] = {
		"", ".", "..", ".userdata", ".hidden", "Roms", "roms", "ROMS", "Saves", "Bios", "Apps", "ZyperOS",
		"zyperos", "Emulators", "Developer", "Ports", "TortOS", "Card", "Card 2", "Music", "a/b", "../Saves",
		"ZyperOS.next", "ZyperOS.prev", "ZyperOS.swap", "ZyperOS.bad", "zyperos.NEXT", "ZYPEROS.OLD", "emulators",
		"BIOS", "ports", "Roms/Ports", "Roms/Ports/doom", "roms/ports", "Roms/GBA", "Books/Manga", "Apps/other",
		"a\\b", " Books", "Books ", "Books.", "CON", "nul", "tab\there", "bad\xff",
		"12345678901234567890123456789012345678901234567890123456789012345",
	};
	static const char *const OK[] = {
		"Books", "my comics", "Fotos 2024", "Comic Books", "\xe6\xbc\xab\xe7\x94\xbb", "roms2", "x",
		"1234567890123456789012345678901234567890123456789012345678901234",
	};
	struct zyapp_picks p, none = { { "" }, 0 };
	char out[ZYAPP_PICKS * (ZYAPP_PICK_MAX + 1) + 1], small[8];
	size_t i;
	int ok = !zyapp_pick_ok(NULL);

	printf("the folders the player picked\n");
	for (i = 0; i < sizeof NOT / sizeof NOT[0]; i++)
		if (zyapp_pick_ok(NOT[i])) { printf("       taken as a pick: \"%s\"\n", NOT[i]); ok = 0; }
	for (i = 0; i < sizeof OK / sizeof OK[0]; i++)
		if (!zyapp_pick_ok(OK[i])) { printf("       refused as a pick: \"%s\"\n", OK[i]); ok = 0; }
	check(ok, "a pick is one name of the player's, in any case and any language, 64 bytes at most: never "
	          "one of the card's own, a dot folder, a path, or a name the card would hold to be another");
	{
		/* Every name the box's card does not call the player's, each in
		 * the case it is written in, in lower case and in capitals, and
		 * with a ZyperOS's endings: none is ever a pick, so a picked
		 * folder is no way around the card's layers */
		static const char *const NAMES[] = {
			"ZyperOS", "ZyperOS.next", "ZyperOS.prev", "ZyperOS.swap", "ZyperOS.bad", "ZyperOS.old",
			"ZyperOS.2026-12-22", "ZyperOS.x.y", "TortOS", "Apps", "Developer", "Emulators", "Bios", "Ports",
			"Roms", ".userdata", ".zyperos-system", ".store", ".Trashes", ".x",
		};
		int walked = 0;

		ok = 1;
		for (i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) {
			char name[64];
			size_t k;
			int j;

			for (j = 0; j < 3; j++) {
				snprintf(name, sizeof name, "%s", NAMES[i]);
				for (k = 0; name[k]; k++) {
					if (j == 1 && name[k] >= 'A' && name[k] <= 'Z') name[k] = (char)(name[k] + 32);
					if (j == 2 && name[k] >= 'a' && name[k] <= 'z') name[k] = (char)(name[k] - 32);
				}
				if (cardown_top(name) == CARDOWN_PLAYER) {
					printf("       the box's card calls \"%s\" the player's\n", name);
					ok = 0;
				}
				if (zyapp_pick_ok(name) || !zypack_card_own(name)) {
					printf("       \"%s\" is taken as a pick, or as no name of the card's own\n", name);
					ok = 0;
				}
				walked++;
			}
		}
		/* And the other way, for every name the check has: one taken as
		 * a pick is one the box's card calls the player's */
		for (i = 0; i < sizeof NOT / sizeof NOT[0]; i++)
			if (zyapp_pick_ok(NOT[i]) && cardown_top(NOT[i]) != CARDOWN_PLAYER) ok = 0;
		for (i = 0; i < sizeof OK / sizeof OK[0]; i++)
			if (cardown_top(OK[i]) != CARDOWN_PLAYER || cardown_ports(OK[i])) {
				printf("       \"%s\" is a pick the box's card would not let an app write\n", OK[i]);
				ok = 0;
			}
		check(ok && walked == 60,
		      "every name the box's card hides or keeps read only (src/cardown.h), in three cases: none is "
		      "a pick; and every pick is a folder that card calls the player's");
	}
	zyapp_picks_read("Books\nmy comics\r\nRoms\n../Saves\nBOOKS\n\nFotos 2024\n", strlen("Books\nmy comics\r\nRoms\n../Saves\nBOOKS\n\nFotos 2024\n"), &p);
	check(p.n == 3 && !strcmp(p.name[0], "Books") && !strcmp(p.name[1], "my comics") &&
	      !strcmp(p.name[2], "Fotos 2024"),
	      "the folders file: a name a line, LF or CRLF; one outside the rule or named already passed over");
	zyapp_picks_read("a\nb\nc\nd\ne\n", strlen("a\nb\nc\nd\ne\n"), &p);
	check(p.n == ZYAPP_PICKS && !strcmp(p.name[3], "d"), "four at most");
	zyapp_picks_read("Books\nmy comics", strlen("Books\nmy comics"), &p);
	check(p.n == 1, "a last line with no line end is one cut short: not read");
	zyapp_picks_read(NULL, 0, &p);
	check(p.n == 0, "no file: none");
	check(zyapp_picks_add(&none, "Books", out, sizeof out) && !strcmp(out, "Books\n") &&
	      zyapp_picks_add(NULL, "Books", out, sizeof out) && !strcmp(out, "Books\n"),
	      "a first choice is the file's one line");
	zyapp_picks_read("a\nb\nc\n", strlen("a\nb\nc\n"), &p);
	check(zyapp_picks_add(&p, "d", out, sizeof out) && !strcmp(out, "a\nb\nc\nd\n"), "a new one goes last");
	check(zyapp_picks_add(&p, "A", out, sizeof out) && !strcmp(out, "b\nc\nA\n"),
	      "one it had, in any case, moves to the end, the newest");
	zyapp_picks_read("a\nb\nc\nd\n", strlen("a\nb\nc\nd\n"), &p);
	check(zyapp_picks_add(&p, "e", out, sizeof out) && !strcmp(out, "b\nc\nd\ne\n"),
	      "a fifth takes the oldest one's place");
	strcpy(out, "?");
	check(!zyapp_picks_add(&p, "Roms", out, sizeof out) && !out[0] && !zyapp_picks_add(&p, "x/y", out, sizeof out) &&
	      !zyapp_picks_add(&p, "e", small, sizeof small) && !small[0] && !zyapp_picks_add(&p, "e", NULL, 0),
	      "a choice outside the rule, or a file that does not fit, writes nothing");
	zyapp_picks_read(out, 0, &p);
	zyapp_picks_add(&p, OK[7], out, sizeof out);
	zyapp_picks_read(out, strlen(out), &p);
	zyapp_picks_add(&p, "b23456789012345678901234567890123456789012345678901234567890123b", out, sizeof out);
	zyapp_picks_read(out, strlen(out), &p);
	zyapp_picks_add(&p, "c23456789012345678901234567890123456789012345678901234567890123c", out, sizeof out);
	zyapp_picks_read(out, strlen(out), &p);
	check(zyapp_picks_add(&p, "d23456789012345678901234567890123456789012345678901234567890123d", out, sizeof out) &&
	      strlen(out) == ZYAPP_PICKS * (ZYAPP_PICK_MAX + 1),
	      "four names of 64 bytes fit the room the header says");
}

/* What the launcher writes (src/appenv.h), read back as zyapp reads it */
static const char *there_list[4];

static bool there(const char *path)
{
	int i;

	for (i = 0; i < 4 && there_list[i]; i++)
		if (!strcmp(there_list[i], path)) return true;
	return false;
}

static void launcher_writes(void)
{
	appenv e = { .device = "r36s", .dark = true, .tone = "deepblue", .accent = "teal", .lang = "pt-BR",
	             .voice = "wood", .sound_level = 100, .clock24 = false, .rumble_pct = 35,
	             .battery_icon = "bars", .card2 = "1A2B-3C4D", .there = there };
	struct zyapp_env got;
	char text[1024], small[40];
	size_t n;

	printf("what the launcher writes\n");
	there_list[0] = APPENV_FACTS "/r36s.txt";
	there_list[1] = APPENV_FACTS "/default.txt";
	there_list[2] = APPENV_SOUNDS "/wood";
	there_list[3] = NULL;
	n = appenv_text(&e, text, sizeof text);
	zyapp_env_read(text, n, &got);
	check(n > 0 && n == strlen(text) && got.passed == 0 &&
	      !strcmp(got.value[ZYAPP_ENV_FACTS], "/usr/share/zyperos/sdk/facts/r36s.txt") &&
	      !strcmp(got.value[ZYAPP_ENV_THEME], "dark") && !strcmp(got.value[ZYAPP_ENV_TONE], "deepblue") &&
	      !strcmp(got.value[ZYAPP_ENV_ACCENT], "teal") && !strcmp(got.value[ZYAPP_ENV_LANG], "pt-BR") &&
	      !strcmp(got.value[ZYAPP_ENV_SOUNDS], "/usr/share/zyperos/card/ZyperOS/res/sounds/wood") &&
	      !strcmp(got.value[ZYAPP_ENV_SOUND_LEVEL], "100") && !strcmp(got.value[ZYAPP_ENV_CLOCK], "12") &&
	      !strcmp(got.value[ZYAPP_ENV_RUMBLE_LEVEL], "35") && !strcmp(got.value[ZYAPP_ENV_BATTERY_ICON], "bars") &&
	      !strcmp(got.card2, "1A2B-3C4D"),
	      "the launcher's file read back by zyapp: every line taken, none passed over");
	there_list[0] = APPENV_FACTS "/default.txt";
	there_list[1] = NULL;
	e.voice = "glass";
	e.dark = false;
	e.clock24 = true;
	e.card2 = NULL;
	n = appenv_text(&e, text, sizeof text);
	zyapp_env_read(text, n, &got);
	check(got.passed == 0 && !strcmp(got.value[ZYAPP_ENV_FACTS], "/usr/share/zyperos/sdk/facts/default.txt") &&
	      !got.value[ZYAPP_ENV_SOUNDS][0] && !got.value[ZYAPP_ENV_SOUND_LEVEL][0] &&
	      !strcmp(got.value[ZYAPP_ENV_THEME], "light") && !strcmp(got.value[ZYAPP_ENV_CLOCK], "24") && !got.card2[0],
	      "an image with no facts by the handheld's name: its own; a voice it does not carry: no sounds said");
	/* A board that plays none of the videos its handheld's facts name */
	there_list[0] = APPENV_FACTS "/r36s.txt";
	there_list[1] = APPENV_FACTS "/r36s-novideo.txt";
	there_list[2] = NULL;
	e.no_video = true;
	n = appenv_text(&e, text, sizeof text);
	zyapp_env_read(text, n, &got);
	check(got.passed == 0 && !strcmp(got.value[ZYAPP_ENV_FACTS], "/usr/share/zyperos/sdk/facts/r36s-novideo.txt"),
	      "a board that plays no video is told its handheld's facts without the video lines");
	e.no_video = false;
	n = appenv_text(&e, text, sizeof text);
	zyapp_env_read(text, n, &got);
	check(!strcmp(got.value[ZYAPP_ENV_FACTS], "/usr/share/zyperos/sdk/facts/r36s.txt"), "...and one that does, all of them");
	e.no_video = true;
	there_list[1] = NULL;
	n = appenv_text(&e, text, sizeof text);
	zyapp_env_read(text, n, &got);
	check(!strcmp(got.value[ZYAPP_ENV_FACTS], "/usr/share/zyperos/sdk/facts/r36s.txt"),
	      "...and where the image has no such file, the facts it has, which name no video");
	e.no_video = false;
	there_list[0] = NULL;
	e.voice = NULL;
	e.tone = "Deep Blue";
	e.accent = "";
	e.lang = "../../etc";
	e.battery_icon = NULL;
	e.device = "../x";
	e.rumble_pct = 250;
	e.card2 = "a b";
	n = appenv_text(&e, text, sizeof text);
	zyapp_env_read(text, n, &got);
	check(n > 0 && got.passed == 0 && !got.value[ZYAPP_ENV_FACTS][0] && !got.value[ZYAPP_ENV_TONE][0] &&
	      !got.value[ZYAPP_ENV_ACCENT][0] && !got.value[ZYAPP_ENV_LANG][0] && !got.value[ZYAPP_ENV_SOUNDS][0] &&
	      !got.value[ZYAPP_ENV_BATTERY_ICON][0] && !got.card2[0] &&
	      !strcmp(got.value[ZYAPP_ENV_RUMBLE_LEVEL], "100") && !strcmp(got.value[ZYAPP_ENV_THEME], "light"),
	      "UI Sounds Off, no facts in the image, and words no setting has: each left out, line and all, "
	      "none written for zyapp to pass over");
	check(appenv_text(&e, small, sizeof small) == 0 && !small[0] && appenv_text(&e, NULL, 0) == 0,
	      "a file that does not fit is none, never a cut one");
}

/* The folder picker's list and the choice kept (src/pickfolder.h) */
static void picker(void)
{
	static char names[PICKFOLDER_MAX][ZYAPP_PICK_MAX + 1];
	static const char *const MAKE[] = {
		"Roms", "Roms/Ports", "ZyperOS", "ZyperOS.next", "Emulators", "bios", "Apps", "Apps/files", ".userdata",
		"Developer", "Music", "my comics", "Books", "books 2", "Fotos 2024",
	};
	char card[] = "/tmp/zyapp-check-card-XXXXXX", path[256], text[512];
	size_t i;
	FILE *f;
	int n, ok;

	printf("the folder picker\n");
	if (!mkdtemp(card)) { check(0, "a card made here"); return; }
	for (i = 0; i < sizeof MAKE / sizeof MAKE[0]; i++) {
		snprintf(path, sizeof path, "%s/%s", card, MAKE[i]);
		mkdir(path, 0755);
	}
	snprintf(path, sizeof path, "%s/linked", card);
	snprintf(text, sizeof text, "%s/Roms/Ports", card);
	ok = symlink(text, path) == 0;
	snprintf(path, sizeof path, "%s/a file", card);
	if ((f = fopen(path, "w"))) fclose(f);
	n = pickfolder_list(card, names, PICKFOLDER_MAX);
	check(ok && n == 4 && !strcmp(names[0], "Books") && !strcmp(names[1], "books 2") &&
	      !strcmp(names[2], "Fotos 2024") && !strcmp(names[3], "my comics"),
	      "the list: the player's folders at the card's top, by name in any case; none of the system's own, "
	      "nothing the system runs programs from, no link to one, no file");
	check(pickfolder_list(card, names, 2) == 2 && pickfolder_list("/no/such/card", names, PICKFOLDER_MAX) == 0 &&
	      pickfolder_list(NULL, names, PICKFOLDER_MAX) == 0, "no more than it is given room for; no card, no list");
	snprintf(path, sizeof path, "%s/Apps/files", card);
	snprintf(text, sizeof text, "%s/Apps/files/folders", card);
	check(pickfolder_keep(path, "my comics") && pickfolder_keep(path, "Books") && (f = fopen(text, "r")) != NULL,
	      "a choice kept: the app's folders file is written");
	if (f) {
		char got[64] = "";
		size_t k = fread(got, 1, sizeof got - 1, f);

		got[k] = '\0';
		fclose(f);
		check(!strcmp(got, "my comics\nBooks\n"), "each choice a line, the newest last");
	}
	check(!pickfolder_keep(path, "Roms") && !pickfolder_keep(path, "ZyperOS.next") && !pickfolder_keep(path, "a/b") &&
	      !pickfolder_keep(NULL, "Books") && (f = fopen(text, "r")) != NULL,
	      "a name that is no pick is not kept, and the file is as it was");
	if (f) {
		char got[64] = "";
		size_t k = fread(got, 1, sizeof got - 1, f);

		got[k] = '\0';
		fclose(f);
		check(!strcmp(got, "my comics\nBooks\n"), "whole, as before");
	}
	snprintf(text, sizeof text, "rm -rf '%s'", card);
	if (system(text) != 0) printf("       %s is left\n", card);
}

static void allowed_file(void)
{
	printf("the allowed file\n");
	check(zyapp_allowed("", 0) == 0 && zyapp_allowed(NULL, 0) == 0, "an empty file allows nothing");
	check(zyapp_allowed("rumble\nlights\ninternet\nfolder\ncard\n", 35) ==
	      (ZYAPP_RUMBLE | ZYAPP_LIGHTS | ZYAPP_INTERNET | ZYAPP_FOLDER | ZYAPP_CARD), "its five words, a line each");
	check(zyapp_allowed("internet", 8) == ZYAPP_INTERNET, "a last line with no line end");
	check(zyapp_allowed("internet\0folder\n", 8) == ZYAPP_INTERNET, "nothing read past the bytes it is given");
	check(zyapp_allowed("Internet\ninternets\ninter net\nrumble lights\n-internet\n", 53) == 0,
	      "a word in another case, a longer one, two on a line: nothing");
	check(zyapp_allowed("usb\nrumble\nachievements\n", 24) == ZYAPP_RUMBLE,
	      "a later level's word is read past, the ones after it still read");
	{
		char out[ZYPACK_MORE_MAX], small[8];

		zyapp_allowed_words(ZYAPP_FOLDER | ZYAPP_RUMBLE, out, sizeof out);
		zyapp_allowed_words(ZYAPP_RUMBLE | ZYAPP_INTERNET, small, sizeof small);
		check(!strcmp(out, "rumble folder") && !strcmp(small, "rumble"),
		      "the bits as words in their order, a word that does not fit left out whole");
	}
}

static void refused(const char *what, enum zyapp_bad want, const zypack_manifest *m, const char *id)
{
	struct zyapp_where w;
	struct zyapp_plan p;
	enum zyapp_bad bad;

	memset(&w, 0, sizeof w);
	snprintf(w.data, sizeof w.data, APPS "/block-drop/data");
	bad = zyapp_plan(m, id, ZYAPP_RUMBLE | ZYAPP_LIGHTS | ZYAPP_INTERNET | ZYAPP_FOLDER, &w, CARD, MOUNT, NULL, &p);
	check(bad == want && p.argc == 0 && p.argv[0] == NULL && !p.folder[0] && !p.program[0], what);
	if (bad != want) printf("       got \"%s\"\n", zyapp_bad_text(bad));
}

static void refusals(void)
{
	static const char *const ids[] = {
		"", ".", "..", "../Roms", "block-drop/../../Saves", "/etc", "a", "ab", "Block-Drop", "block drop",
		"block_drop", "1block", "-block", "block-drop\n", "block-drop/", ".store", ".partial",
		"block-drop-block-drop-block-drop-x", "block\tdrop", "bl\xc3\xb6-drop",
	};
	static const char *const folders[] = {
		"..", ".", "../Roms", "Books/../Saves", "/etc", "Books/", "Roms", "roms", "Saves", "ZyperOS", "Apps",
		".userdata", "books", "Books ", " Books", "Two  Spaces", "CON", "System Volume Information",
	};
	static const char *const execs[] = {
		"", "/bin/sh", "../zyrun", "bin/../../data/x", "bin//x", "bin/", "./x", "bin/x y", "bin/x\n",
	};
	struct zyapp_where w;
	zypack_manifest m, bad;
	size_t i;
	int ok;

	printf("what does not start\n");
	ok = 1;
	for (i = 0; i < sizeof ids / sizeof ids[0]; i++) {
		memset(&w, 0x55, sizeof w);
		if (zyapp_where(APPS, ids[i], &w) != ZYAPP_BAD_ID || w.dir[0] || w.pack[0] || w.allowed[0] ||
		    w.data[0]) {
			printf("       the id \"%s\" made a path\n", ids[i]);
			ok = 0;
		}
	}
	check(ok && zyapp_where(APPS, NULL, &w) == ZYAPP_BAD_ID,
	      "an id that is no id (.., a path, a capital, a dot folder, too short, too long): no path made");
	check(zyapp_where("Apps", "block-drop", &w) == ZYAPP_BAD_DIR && !w.pack[0] &&
	      zyapp_where(NULL, "block-drop", &w) == ZYAPP_BAD_DIR,
	      "an Apps folder not named from /: refused");
	{
		char far[ZYAPP_PATH + 8];

		memset(far, 'a', sizeof far - 1);
		far[0] = '/';
		far[sizeof far - 1] = '\0';
		check(zyapp_where(far, "block-drop", &w) == ZYAPP_BAD_LONG && !w.dir[0] && !w.pack[0],
		      "a path past its room: refused whole, never cut short");
	}
	check(zyapp_where(APPS, "block-drop", &w) == ZYAPP_OK && !strcmp(w.dir, APPS "/block-drop") &&
	      !strcmp(w.pack, APPS "/block-drop/app.zyper") && !strcmp(w.allowed, APPS "/block-drop/allowed") &&
	      !strcmp(w.data, APPS "/block-drop/data"),
	      "a good id: its folder, its pack, its allowed file and its own folder");

	if (!manifest(&m, "block-drop", "native", "folder Books\nasks internet High scores\n")) {
		check(0, "the check's manifest");
		return;
	}
	refused("a pack whose id is not its folder's: another app's, not started", ZYAPP_BAD_OTHER, &m, "dice-tray");
	if (manifest(&bad, "block-drop", "godot-4", ""))
		refused("a runtime that is not native: not started yet", ZYAPP_BAD_RUNTIME, &bad, "block-drop");
	else
		check(0, "a manifest with a shared runtime reads");
	{
		struct zyapp_plan plan;
		zypack_manifest active = m;

		for (int api = 1; api <= 2; api++) {
			active.api = api;
			check(zyapp_plan(&active, "block-drop", 0, &w, CARD, MOUNT, NULL, &plan) == ZYAPP_OK,
			      api == 1 ? "an original level 1 pack still starts" : "a level 2 pack starts");
		}
	}
	bad = m;
	bad.api = ZYAPP_API + 1;
	refused("a pack that needs a later API level: not started", ZYAPP_BAD_API, &bad, "block-drop");
	bad.api = 0;
	refused("and one with no level", ZYAPP_BAD_API, &bad, "block-drop");

	/* A manifest no reader gave: each field outside its rule, by hand */
	ok = 1;
	for (i = 0; i < sizeof ids / sizeof ids[0]; i++) {
		struct zyapp_plan p;

		/* one longer than the field has no way into it */
		if (strlen(ids[i]) >= sizeof bad.id) continue;
		bad = m;
		snprintf(bad.id, sizeof bad.id, "%s", ids[i]);
		memset(&w, 0, sizeof w);
		snprintf(w.data, sizeof w.data, APPS "/x/data");
		if (zyapp_plan(&bad, bad.id, ~0u, &w, CARD, MOUNT, NULL, &p) != ZYAPP_BAD_ID || p.argc) ok = 0;
	}
	check(ok, "a manifest with an id that is no id, started under that same id: refused");
	ok = 1;
	for (i = 0; i < sizeof folders / sizeof folders[0]; i++) {
		struct zyapp_plan p;

		bad = m;
		snprintf(bad.folder, sizeof bad.folder, "%s", folders[i]);
		memset(&w, 0, sizeof w);
		snprintf(w.data, sizeof w.data, APPS "/block-drop/data");
		if (zyapp_plan(&bad, "block-drop", ~0u, &w, CARD, MOUNT, NULL, &p) != ZYAPP_BAD_FOLDER || p.argc ||
		    p.folder[0]) {
			printf("       the card folder \"%s\" made a command line\n", folders[i]);
			ok = 0;
		}
	}
	check(ok, "a card folder that leaves the card's top or is the card's own (.., Roms, Saves, ZyperOS, "
	          "a dot folder): no path, no command line");
	ok = 1;
	for (i = 0; i < sizeof execs / sizeof execs[0]; i++) {
		struct zyapp_plan p;

		bad = m;
		snprintf(bad.exec, sizeof bad.exec, "%s", execs[i]);
		memset(&w, 0, sizeof w);
		snprintf(w.data, sizeof w.data, APPS "/block-drop/data");
		if (zyapp_plan(&bad, "block-drop", ~0u, &w, CARD, MOUNT, NULL, &p) != ZYAPP_BAD_EXEC || p.argc ||
		    p.program[0]) {
			printf("       the program \"%s\" made a command line\n", execs[i]);
			ok = 0;
		}
	}
	check(ok, "a program that is none or leaves the pack (.., a path from /, an empty part): refused");
	{
		struct zyapp_plan p;

		zyapp_where(APPS, "block-drop", &w);
		check(zyapp_plan(&m, "block-drop", ~0u, &w, "SDCARD", MOUNT, NULL, &p) == ZYAPP_BAD_DIR && !p.argc &&
		      zyapp_plan(&m, "block-drop", ~0u, &w, CARD, "app", NULL, &p) == ZYAPP_BAD_DIR && !p.argc,
		      "a card or a mount not named from /: refused");
	}
}

static void menu_pages(void)
{
	static port_doc d;
	zypack_manifest m;
	char dir[] = "/tmp/zyapp-check-XXXXXX", path[64];
	FILE *f;
	int i, ok;

	printf("the in-game menu's pages\n");
	ok = manifest(&m, "block-drop", "native",
	              "control a Rotate\ncontrol l1 Hold a piece\ncontrol dpad Move\ncontrol up Hard drop\n"
	              "control lstick Move too\ncontrol start \xe4\xb8\x80\xe6\x99\x82\xe5\x81\x9c\xe6\xad\xa2\n");
	if (ok) app_doc_from(&m, &d);
	check(ok && !strcmp(d.title, "Block Drop") && d.nsaid == 6 &&
	      !strcmp(d.said[0].key, "A") && !d.said[0].dirs && !strcmp(d.said[0].said, "Rotate") &&
	      !strcmp(d.said[1].key, "L1") && !strcmp(d.said[1].said, "Hold a piece") &&
	      !d.said[2].key[0] && d.said[2].dirs == PD_DIR_ALL && !strcmp(d.said[2].said, "Move") &&
	      d.said[3].dirs == PD_DIR_UP && !strcmp(d.said[4].key, "Left Stick") &&
	      !strcmp(d.said[5].key, "START") && !strcmp(d.said[5].said, "\xe4\xb8\x80\xe6\x99\x82\xe5\x81\x9c\xe6\xad\xa2") &&
	      !d.portmaster && !d.nkeys && !d.gptokeyb && !d.desc[0] && !d.inst[0],
	      "the app's name, and a row a control line in the file's order: the button as printed, "
	      "the d-pad by its directions, the maker's words");
	{
		/* Every button at once, each with 24 characters of three bytes */
		static const char *const all[] = { "a", "b", "x", "y", "l1", "r1", "l2", "r2", "l3", "r3", "start",
		                                   "select", "up", "down", "left", "right", "dpad", "lstick", "rstick" };
		char more[4096] = "", does[ZYPACK_TEXT(ZYPACK_DOES_CHARS)] = "";
		size_t at = 0;

		for (i = 0; i < ZYPACK_DOES_CHARS; i++) strcat(does, "\xe6\xad\xa2");
		for (i = 0; i < (int)(sizeof all / sizeof all[0]); i++)
			at += (size_t)snprintf(more + at, sizeof more - at, "control %s %s\n", all[i], does);
		ok = manifest(&m, "block-drop", "native", more);
		if (ok) app_doc_from(&m, &d);
		for (i = 0; ok && i < d.nsaid; i++) ok = !strcmp(d.said[i].said, does);
		check(ok && d.nsaid == ZYPACK_CONTROLS && ZYPACK_CONTROLS == PD_SAID,
		      "every button an app is given, each with 24 characters of three bytes: 19 rows, none cut");
	}
	ok = mkdtemp(dir) != NULL;
	snprintf(path, sizeof path, "%s/zyper.manifest", dir);
	check(ok && !app_doc_read(dir, "block-drop", &d) && !strcmp(d.title, "block-drop") && d.nsaid == 0,
	      "no manifest in the folder: its id for a title, no row");
	if (ok && (f = fopen(path, "w"))) {
		fputs("zyper-pack 1\nid dice-tray\nname Dice Tray\nby kaori\nkind tools\nwhat Dice\nline Roll.\n"
		      "version 1\nbuild 1\napi 1\nruntime native\nexec bin/aarch64/dice\nlicense MIT\n"
		      "source https://git.example.org/kaori/dice\ncontrol a Roll\n", f);
		fclose(f);
	}
	check(ok && app_doc_read(dir, "dice-tray", &d) && !strcmp(d.title, "Dice Tray") && d.nsaid == 1 &&
	      !strcmp(d.said[0].said, "Roll"), "the manifest run_app took out of the pack: read for its app");
	check(ok && !app_doc_read(dir, "block-drop", &d) && !strcmp(d.title, "block-drop") && d.nsaid == 0,
	      "another app's manifest left in the folder: not this app's words");
	if (ok && (f = fopen(path, "w"))) {
		fputs("zyper-pack 1\nid dice-tray\nname ../../etc\n", f);
		fclose(f);
	}
	check(ok && !app_doc_read(dir, "dice-tray", &d) && d.nsaid == 0, "one that does not read: no row");
	if (ok) {
		remove(path);
		rmdir(dir);
	}
}

int main(void)
{
	printf("zyapp: an installed app's start\n");
	command_lines();
	more_lines();
	system_says();
	second_card();
	picked_folders();
	launcher_writes();
	picker();
	allowed_file();
	refusals();
	menu_pages();
	fails += cards_check();
	printf("zyapp: %d failed\n", fails);
	return fails ? 1 : 0;
}
