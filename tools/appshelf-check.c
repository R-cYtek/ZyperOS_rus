/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-apps-shelf, its first part: the apps on the card as the Apps
 * shelf lists them (src/appshelf.h) and the store's word on them
 * (src/appstate.h), on a scratch card made here.
 *
 * The list: three apps in their names' order whatever their folders' order,
 * each with its manifest's words; an app with no manifest yet by its id; a
 * manifest that does not read, and one that is another app's, Broken; a pack
 * from the cable; the line under each name and which of them A starts.
 * What is never listed: the dot folders, a folder with no pack, a pack that
 * is a link, a folder that is a link to a real app, a capital, a space, a
 * name of 200 letters. The store's state file: its three states, a text
 * with spaces, CRLF, and every line that is not one read past; a stop never
 * lost (its text bad, cut or empty, another state of the same app before or
 * after it, a file of thousands of lines), and a file that is there and
 * cannot be read said apart from one that is missing. An icon's file held
 * to its rule before anything decodes it: a PNG whose header says 30000 by
 * 30000, a JPEG named icon.png, a link and a file over its size all refused.
 *
 * Remove App: the app's folder goes with its saves, and only it: the app
 * beside it, the card folder it named and a file a link in its data points
 * at all stay; and what refuses everything: "..", a path, a dot folder, a
 * name of 200 letters, a link named as an app, an Apps folder that is
 * itself a link. */
#include "appshelf.h"
#include "appstate.h"
#include "deepwalk.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails;
static char g_card[512];

static void check(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

static const char *at_card(const char *rel)
{
	static char p[4][1024];
	static int k;

	k = (k + 1) % 4;
	snprintf(p[k], sizeof p[k], "%s/%s", g_card, rel);
	return p[k];
}

static void put(const char *rel, const char *text)
{
	FILE *f = fopen(at_card(rel), "w");

	if (!f) { printf("       cannot write %s: %s\n", rel, strerror(errno)); fails++; return; }
	fputs(text, f);
	fclose(f);
}

static bool there(const char *rel)
{
	struct stat sb;

	return lstat(at_card(rel), &sb) == 0;
}

static void manifest(const char *folder, const char *id, const char *name, const char *what, const char *more)
{
	char rel[256], text[2048];

	snprintf(rel, sizeof rel, "Apps/%s/zyper.manifest", folder);
	snprintf(text, sizeof text,
	         "zyper-pack 1\nid %s\nname %s\nby kaori\nkind games\nwhat %s\n"
	         "line One sentence about it.\nversion 1.2.0\nbuild 12\napi 1\nruntime native\n"
	         "exec bin/aarch64/app\nlicense GPL-3.0-or-later\nsource https://git.example.org/k/app\n%s",
	         id, name, what, more);
	put(rel, text);
}

/* An app's folder: its pack first, then its manifest and icon, newer */
static void app(const char *id, const char *name, const char *what, const char *more)
{
	char rel[256];

	snprintf(rel, sizeof rel, "Apps/%s", id);
	mkdir(at_card(rel), 0755);
	snprintf(rel, sizeof rel, "Apps/%s/app.zyper", id);
	put(rel, "pack");
	if (name) manifest(id, id, name, what, more);
	snprintf(rel, sizeof rel, "Apps/%s/icon.png", id);
	if (name) put(rel, "png");
}

static const app_item *find(const app_item *v, int n, const char *id)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(v[i].id, id)) return &v[i];
	return NULL;
}

static void state_checks(void)
{
	static const char text[] =
		"block-drop update 3.3.0\r\n"
		"moss-quest stopped It sent data it did not say it would.\n"
		"dice-tray left\n"
		"\n"
		"Block-Drop update 9\n"            /* no id */
		"lap-timer banned for nothing\n"   /* no state of mine */
		"moss-quest left\n"                /* twice: the first stays */
		"ab update 1\n"                    /* an id too short */
		"../x stopped y\n"
		"old-game update  two spaces\n"    /* a text that is none: no row for an update */
		"lone-word\n"
		"lap-timer update 1.2.0";          /* the last line, no line end */
	/* A stop is never lost: its text bad, cut or empty; after another
	 * state of the same app; before one */
	static const char stops[] =
		"page-turner update 2.5.0\n"
		"page-turner stopped\n"                      /* after an update: the stop wins */
		"dice-tray stopped  two spaces\n"            /* a text that is none: the stop stays */
		"dice-tray left\n"                           /* and a later line does not undo it */
		"lap-timer stopped bad \xff\xfe bytes\n"      /* not text */
		"block-drop stopped \xe2\x80\xae" "turned\n"   /* a character that turns the text round */
		"moss-quest stopped cut in the mid";         /* the file cut inside its text */
	appstate s;
	char *big;
	size_t at = 0;
	int i, n;

	check(appstate_parse(text, sizeof text - 1, &s) && s.n == 4, "state: four rows of twelve lines");
	check(s.skipped == 7, "state: seven lines read past (no id, no state, a second line, two spaces, one word)");
	check(appstate_of(&s, "block-drop") && appstate_of(&s, "block-drop")->kind == APPSTATE_UPDATE &&
	      !strcmp(appstate_of(&s, "block-drop")->text, "3.3.0"), "state: update, its version, CRLF");
	check(appstate_of(&s, "moss-quest") && appstate_of(&s, "moss-quest")->kind == APPSTATE_STOPPED &&
	      !strcmp(appstate_of(&s, "moss-quest")->text, "It sent data it did not say it would."),
	      "state: stopped, its reason whole, and a later left does not undo it");
	check(appstate_of(&s, "dice-tray") && appstate_of(&s, "dice-tray")->kind == APPSTATE_LEFT &&
	      !appstate_of(&s, "dice-tray")->text[0], "state: left, no text");
	check(appstate_of(&s, "lap-timer") && appstate_of(&s, "lap-timer")->kind == APPSTATE_UPDATE,
	      "state: a last line with no line end");
	check(!appstate_of(&s, "ab") && !appstate_of(&s, "lone-word") && !appstate_of(&s, "nothing") &&
	      !appstate_of(&s, "old-game"), "state: no row for an app it does not name, nor for an update whose text is none");
	appstate_free(&s);

	check(appstate_parse(stops, sizeof stops - 1, &s) && s.n == 5, "state: five apps of seven lines");
	check(appstate_of(&s, "page-turner") && appstate_of(&s, "page-turner")->kind == APPSTATE_STOPPED,
	      "state: stopped after an update of the same app: the stop wins");
	check(appstate_of(&s, "dice-tray") && appstate_of(&s, "dice-tray")->kind == APPSTATE_STOPPED &&
	      !appstate_of(&s, "dice-tray")->text[0],
	      "state: stopped with a text that is none: the stop stays, its text dropped, a later left not taken");
	check(appstate_of(&s, "lap-timer") && appstate_of(&s, "lap-timer")->kind == APPSTATE_STOPPED &&
	      !appstate_of(&s, "lap-timer")->text[0], "state: stopped with bytes that are no text: the stop stays");
	check(appstate_of(&s, "block-drop") && appstate_of(&s, "block-drop")->kind == APPSTATE_STOPPED &&
	      !appstate_of(&s, "block-drop")->text[0],
	      "state: stopped with a character that turns the text round: the stop stays, the text not shown");
	check(appstate_of(&s, "moss-quest") && appstate_of(&s, "moss-quest")->kind == APPSTATE_STOPPED &&
	      !strcmp(appstate_of(&s, "moss-quest")->text, "cut in the mid"),
	      "state: a file cut inside a stop's text: the stop stays");
	appstate_free(&s);

	/* Room: a file of its largest size, every line an app, the stops last:
	 * every one of them has its row */
	big = malloc(APPSTATE_FILE_MAX + 64);
	for (i = 0; big && at + 24 < APPSTATE_FILE_MAX; i++)
		at += (size_t)snprintf(big + at, 24, "app-%05d %s\n", i, i % 2 ? "stopped" : "left");
	n = i;
	check(big && n > APPS_MAX * 4 && appstate_parse(big, at, &s) && s.n == n && s.skipped == 0,
	      "state: a file of its largest size, thousands of apps: a row for each, more than the shelf lists");
	for (i = 1; big && i < n; i += 2) {
		char id[16];

		snprintf(id, sizeof id, "app-%05d", i);
		if (!appstate_of(&s, id) || appstate_of(&s, id)->kind != APPSTATE_STOPPED) break;
	}
	check(big && i >= n, "state: and no stop among them left out for room");
	appstate_free(&s);

	check(appstate_parse("x", 0, &s) && s.n == 0 && s.skipped == 0, "state: an empty file is no state");
	appstate_free(&s);
	check(appstate_read(at_card("Apps/.store/none.txt"), &s) == APPSTATE_MISSING && s.n == 0,
	      "state: no file is no state, and is said as missing");
	/* There, and not read: said apart from missing */
	if (big) {
		FILE *f = fopen(at_card("Apps/.store/huge.txt"), "w");

		memset(big, 'a', APPSTATE_FILE_MAX + 1);
		if (f) { fwrite(big, 1, APPSTATE_FILE_MAX + 1, f); fclose(f); }
	}
	check(appstate_read(at_card("Apps/.store/huge.txt"), &s) == APPSTATE_UNREAD && s.n == 0,
	      "state: a file over its size is not read, and is said as unread, not as missing");
	if (symlink("state-2.txt", at_card("Apps/.store/link.txt")) != 0) perror("symlink");
	check(appstate_read(at_card("Apps/.store/link.txt"), &s) == APPSTATE_UNREAD,
	      "state: a link named as the file is unread");
	check(appstate_read(at_card("Apps/.store"), &s) == APPSTATE_UNREAD, "state: a folder named as the file is unread");
	check(appstate_read(at_card("Apps/.store/state-2.txt"), &s) == APPSTATE_READ && s.n == 3,
	      "state: the card's own file reads (a line naming a link is a row; the link is no app)");
	appstate_free(&s);
	unlink(at_card("Apps/.store/huge.txt"));
	unlink(at_card("Apps/.store/link.txt"));
	free(big);
}

/* A PNG's first bytes with a header that says `w` by `h`, `more` bytes of
 * anything after it: enough for the icon's file check, which decodes
 * nothing */
static void png_header(const char *rel, unsigned long w, unsigned long h, size_t more)
{
	unsigned char head[24] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R' };
	FILE *f = fopen(at_card(rel), "w");

	head[16] = (unsigned char)(w >> 24); head[17] = (unsigned char)(w >> 16);
	head[18] = (unsigned char)(w >> 8);  head[19] = (unsigned char)w;
	head[20] = (unsigned char)(h >> 24); head[21] = (unsigned char)(h >> 16);
	head[22] = (unsigned char)(h >> 8);  head[23] = (unsigned char)h;
	if (!f) { fails++; return; }
	fwrite(head, 1, sizeof head, f);
	while (more--) fputc(0, f);
	fclose(f);
}

static bool icon_refused(const char *rel, const char *want)
{
	unsigned char *bytes = (unsigned char *)1;
	const char *why = "";
	int w = -1, h = -1;
	long n = apps_icon_read(at_card(rel), &bytes, &w, &h, &why);

	if (n >= 0) free(bytes);
	if (n < 0 && strcmp(why, want)) printf("       %s: \"%s\", not \"%s\"\n", rel, why, want);
	return n < 0 && !bytes && !w && !h && !strcmp(why, want);
}

/* An icon's file, held to its rule before any decoder sees it */
static void icon_checks(void)
{
	static const unsigned char JPEG[] = { 0xff, 0xd8, 0xff, 0xe0, 0, 16, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1,
	                                      0, 1, 0, 0, 0xff, 0xdb, 0, 67, 0, 8, 6, 6, 7, 6, 5, 8 };
	unsigned char *bytes = NULL;
	const char *why = "";
	int w = 0, h = 0;
	long n;
	FILE *f;

	mkdir(at_card("icons"), 0755);
	png_header("icons/good.png", 64, 64, 100);
	n = apps_icon_read(at_card("icons/good.png"), &bytes, &w, &h, &why);
	check(n == 124 && bytes && w == 64 && h == 64, "icon: a PNG of 64 by 64 is handed on, its bytes and its size");
	free(bytes);
	png_header("icons/huge.png", 30000, 30000, 100);
	check(icon_refused("icons/huge.png", "a size no icon has"),
	      "icon: a PNG whose header says 30000 by 30000 is refused from its header, nothing decoded");
	png_header("icons/wide.png", APPS_ICON_SIDE + 1, 16, 0);
	png_header("icons/none.png", 0, 16, 0);
	png_header("icons/giant.png", 0xffffffffUL, 0x7fffffffUL, 0);
	check(icon_refused("icons/wide.png", "a size no icon has") && icon_refused("icons/none.png", "a size no icon has") &&
	      icon_refused("icons/giant.png", "a size no icon has"),
	      "icon: a side over the largest, a side of 0 and the largest numbers a header holds are refused");
	png_header("icons/most.png", APPS_ICON_SIDE, APPS_ICON_SIDE, 0);
	n = apps_icon_read(at_card("icons/most.png"), &bytes, &w, &h, &why);
	check(n == 24 && w == APPS_ICON_SIDE && h == APPS_ICON_SIDE, "icon: the largest side itself is taken");
	free(bytes);
	if ((f = fopen(at_card("icons/photo.png"), "w"))) { fwrite(JPEG, 1, sizeof JPEG, f); fclose(f); }
	check(icon_refused("icons/photo.png", "no PNG"), "icon: a JPEG named icon.png is refused: no PNG");
	put("icons/text.png", "\x89PNG and then words, long enough to hold a header's bytes");
	put("icons/short.png", "\x89PNG\r\n\x1a\n");
	check(icon_refused("icons/text.png", "no PNG") && icon_refused("icons/short.png", "no PNG"),
	      "icon: a file that only starts as a PNG, and one too short for a header, are refused");
	png_header("icons/fat.png", 64, 64, APPS_ICON_BYTES);
	check(icon_refused("icons/fat.png", "over an icon's size"), "icon: a file over an icon's size is refused unread");
	if (symlink("good.png", at_card("icons/link.png")) != 0) perror("symlink");
	check(icon_refused("icons/link.png", "a link"), "icon: a link named as the icon is refused");
	check(icon_refused("icons", "no plain file"), "icon: a folder named as the icon is refused");
	check(icon_refused("icons/absent.png", APPS_ICON_NONE), "icon: no file is said as none, which is no fault");
}

int main(void)
{
	char long_id[201], rel[512], tmpl[] = "/tmp/zyperos-appshelf-XXXXXX";
	unsigned long long all = 0, pack = 0, bytes = 0;
	app_item *v = NULL, one;
	const app_item *it;
	int n, skipped = 0, i;

	if (!mkdtemp(tmpl)) { perror("mkdtemp"); return 1; }
	snprintf(g_card, sizeof g_card, "%s", tmpl);

	/* No Apps folder at all */
	n = apps_list(g_card, &v, &skipped);
	check(n == 0 && !v, "a card with no Apps folder has no app");

	mkdir(at_card("Apps"), 0755);
	mkdir(at_card("Books"), 0755);
	put("Books/mine.txt", "the player's own");
	/* Made in an order that is not their names' */
	app("moss-quest", "Moss Quest", "Adventure game", "");
	app("block-drop", "Block Drop", "Puzzle game", "asks rumble When a line clears\nfolder Books\n");
	app("dice-tray", "Dice Tray", "Dice roller", "");
	app("lap-timer", "Lap Timer", "Stopwatch", "asks card To keep your laps in a folder you choose\n");
	put("Apps/lap-timer/from-card", "");
	app("no-words", NULL, NULL, "");                          /* no manifest yet */
	app("bad-words", NULL, NULL, "");
	put("Apps/bad-words/zyper.manifest", "zyper-pack 1\nid bad-words\nname\n");
	app("other-app", NULL, NULL, "");
	manifest("other-app", "block-drop", "Block Drop", "Puzzle game", "");
	/* What is no app */
	mkdir(at_card("Apps/.store"), 0755);
	mkdir(at_card("Apps/.partial"), 0755);
	mkdir(at_card("Apps/.partial/half-app"), 0755);
	put("Apps/.partial/half-app/app.zyper", "half");
	mkdir(at_card("Apps/.runtimes"), 0755);
	mkdir(at_card("Apps/no-pack"), 0755);
	put("Apps/no-pack/zyper.manifest", "x");
	mkdir(at_card("Apps/Capital"), 0755);
	put("Apps/Capital/app.zyper", "pack");
	mkdir(at_card("Apps/two words"), 0755);
	put("Apps/two words/app.zyper", "pack");
	memset(long_id, 'a', 200);
	long_id[200] = '\0';
	snprintf(rel, sizeof rel, "Apps/%s", long_id);
	mkdir(at_card(rel), 0755);
	snprintf(rel, sizeof rel, "Apps/%s/app.zyper", long_id);
	put(rel, "pack");
	if (symlink("block-drop", at_card("Apps/link-app")) != 0) perror("symlink");
	mkdir(at_card("Apps/link-pack"), 0755);
	if (symlink("../block-drop/app.zyper", at_card("Apps/link-pack/app.zyper")) != 0) perror("symlink");
	put("Apps/loose-file", "not a folder");
	put("Apps/.store/state.txt", "block-drop stopped Older catalog\n");
	put("Apps/.store/state-2.txt", "moss-quest stopped It sent data it did not say it would.\n"
	                             "dice-tray update 2.0.0\nlink-app stopped x\n");

	state_checks();
	icon_checks();

	n = apps_list(g_card, &v, &skipped);
	check(n == 7, "seven apps listed");
	check(find(v, n, "block-drop") && find(v, n, "block-drop")->state == APPSTATE_NONE,
	      "the older API's summary never supplies the current shelf");
	if (n != 7) for (i = 0; i < n; i++) printf("       %s\n", v[i].id);
	check(n == 7 && !strcmp(v[0].id, "bad-words") && !strcmp(v[1].name, "Block Drop") &&
	      !strcmp(v[2].name, "Dice Tray") && !strcmp(v[3].name, "Lap Timer") &&
	      !strcmp(v[4].name, "Moss Quest") && !strcmp(v[5].id, "no-words") && !strcmp(v[6].id, "other-app"),
	      "in their names' order, an app with no words by its id");
	check(skipped == 7, "seven entries of Apps are no apps (no pack, a capital, a space, 200 letters, two links, "
	                    "a loose file); the dot folders are not counted");
	if (skipped != 7) printf("       skipped %d\n", skipped);
	check(!find(v, n, "link-app") && !find(v, n, "link-pack") && !find(v, n, long_id) && !find(v, n, "Capital") &&
	      !find(v, n, "two words") && !find(v, n, "no-pack") && !find(v, n, ".partial") &&
	      !find(v, n, "half-app") && !find(v, n, ".store"),
	      "a link, a linked pack, a name of 200 letters, a capital, a space, no pack, the dot folders: never listed");
	it = find(v, n, "block-drop");
	check(it && it->known && !it->broken && !it->stale && it->has_icon && !it->from_card &&
	      !strcmp(it->what, "Puzzle game") && !strcmp(it->by, "kaori") && !strcmp(it->version, "1.2.0") &&
	      !strcmp(it->license, "GPL-3.0-or-later") && !strcmp(it->folder, "Books") && it->nasks == 1 &&
	      !strcmp(it->asks[0].what, "rumble") && !strcmp(it->asks[0].reason, "When a line clears"),
	      "an app's words are its manifest's");
	check(it && apps_line_of(it) == APPLINE_WHAT && apps_starts(it), "its line is what it is, and A starts it");
	it = find(v, n, "lap-timer");
	check(it && it->known && it->nasks == 1 && !strcmp(it->asks[0].what, "card") &&
	      !strcmp(it->asks[0].reason, "To keep your laps in a folder you choose") && !it->folder[0],
	      "an app that asks for the whole card: the word and its reason, as its manifest has them");
	check(it && it->from_card && apps_line_of(it) == APPLINE_FROM_CARD && apps_starts(it),
	      "a pack from the cable says so, and starts");
	it = find(v, n, "moss-quest");
	check(it && it->state == APPSTATE_STOPPED && apps_line_of(it) == APPLINE_STOPPED && !apps_starts(it) &&
	      !strcmp(it->state_text, "It sent data it did not say it would."),
	      "a stopped app says Stopped, keeps the reason, and A does not start it");
	it = find(v, n, "dice-tray");
	check(it && apps_line_of(it) == APPLINE_UPDATE && apps_starts(it), "an app with an update says so, and starts");
	it = find(v, n, "no-words");
	check(it && !it->known && !it->broken && it->stale && !strcmp(it->name, "no-words") &&
	      apps_line_of(it) == APPLINE_NONE && apps_starts(it),
	      "no manifest yet: by its id, its files asked for, no line, and it starts");
	it = find(v, n, "bad-words");
	check(it && it->broken && apps_line_of(it) == APPLINE_BROKEN && !apps_starts(it),
	      "a manifest that does not read is Broken, and A does not start it");
	it = find(v, n, "other-app");
	check(it && it->broken && !strcmp(it->name, "other-app") && !apps_starts(it),
	      "a manifest that is another app's is Broken, under its folder's name");
	free(v);

	/* A pack newer than its files: asked for again */
	{
		struct stat sb;
		struct timespec ts[2];

		stat(at_card("Apps/dice-tray/zyper.manifest"), &sb);
		ts[0].tv_sec = ts[1].tv_sec = sb.st_mtime + 60;
		ts[0].tv_nsec = ts[1].tv_nsec = 0;
		utimensat(AT_FDCWD, at_card("Apps/dice-tray/app.zyper"), ts, 0);
		check(apps_read(g_card, "dice-tray", &one) && one.stale && one.known,
		      "a pack newer than its manifest: its files asked for again, the old words shown meanwhile");
	}
	check(!apps_read(g_card, "link-app", &one) && !apps_read(g_card, "..", &one) &&
	      !apps_read(g_card, "no-pack", &one), "one app read again: never a link, never \"..\", never a folder with no pack");
	check(apps_is_app(at_card("Apps"), "block-drop") && !apps_is_app(at_card("Apps"), "link-app") &&
	      !apps_is_app(at_card("Apps"), ".store") && !apps_is_app(at_card("Apps"), long_id),
	      "a folder is an app or is not, by the same rule");

	/* Its room */
	mkdir(at_card("Apps/block-drop/data"), 0755);
	put("Apps/block-drop/data/save.bin", "0123456789");
	mkdir(at_card("Apps/block-drop/data/deep"), 0755);
	put("Apps/block-drop/data/deep/more.bin", "0123456789");
	if (symlink("../../../Books/mine.txt", at_card("Apps/block-drop/data/link-out")) != 0) perror("symlink");
	if (symlink("../../../Books", at_card("Apps/block-drop/data/dir-out")) != 0) perror("symlink");
	check(apps_size(g_card, "block-drop", &all, &pack) && all >= pack && all > 0, "an app's room, and its pack's in it");
	check(!apps_size(g_card, "link-app", &all, &pack) && !apps_size(g_card, "../Books", &all, &pack),
	      "no room said for a link or a path");

	/* Remove App: what refuses everything */
	check(!apps_remove(g_card, "..", &bytes) && !apps_remove(g_card, ".", &bytes) &&
	      !apps_remove(g_card, "../Books", &bytes) && !apps_remove(g_card, "block-drop/data", &bytes) &&
	      !apps_remove(g_card, "block-drop/..", &bytes) && !apps_remove(g_card, ".store", &bytes) &&
	      !apps_remove(g_card, "", &bytes) && !apps_remove(g_card, NULL, &bytes) &&
	      !apps_remove(g_card, long_id, &bytes) && !apps_remove(g_card, "Capital", &bytes),
	      "Remove App refuses \"..\", a path, a dot folder, no name, 200 letters, a capital");
	check(!apps_remove(g_card, "link-app", &bytes) && there("Apps/link-app") && there("Apps/block-drop/app.zyper"),
	      "Remove App refuses a link named as an app; the link and the app it points at stay");
	snprintf(rel, sizeof rel, "Apps/%s/app.zyper", long_id);
	check(there(".") && there("Books/mine.txt") && there("Apps/.store/state-2.txt") && there(rel) &&
	      there("Apps/Capital/app.zyper") && there("Apps/moss-quest/app.zyper"),
	      "and after every refusal the card is as it was");

	/* Folders in folders, as deep as an app likes to make them: 2000
	 * levels, a file in each; and well below the levels a walk keeps open,
	 * a folder with twenty folders of files in it and a link out of the
	 * tree. Made and looked at by the folders' own open files: no path is
	 * that long. */
	{
		struct rlimit was, few;
		unsigned long long shallow = all;
		int at = open(at_card("Apps/block-drop/data"), O_RDONLY | O_DIRECTORY), level, k, made = at >= 0, probe;

		for (level = 0; made && level < 2000; level++) {
			int f, next;

			if (level == 40) {
				for (k = 0; made && k < 20; k++) {
					char name[32];
					int side;

					snprintf(name, sizeof name, "side-%d", k);
					made = mkdirat(at, name, 0755) == 0 && (side = openat(at, name, O_RDONLY | O_DIRECTORY)) >= 0;
					if (made) {
						made = (f = openat(side, "f", O_WRONLY | O_CREAT, 0644)) >= 0 && write(f, "side", 4) == 4;
						if (f >= 0) close(f);
						close(side);
					}
				}
				made = made && symlinkat("../../../../Books", at, "way-out") == 0;
			}
			made = made && (f = openat(at, "f", O_WRONLY | O_CREAT, 0644)) >= 0 && write(f, "deep", 4) == 4;
			if (made) close(f);
			made = made && mkdirat(at, "d", 0755) == 0 && (next = openat(at, "d", O_RDONLY | O_DIRECTORY)) >= 0;
			if (made) {
				close(at);
				at = next;
			}
		}
		if (at >= 0) close(at);
		check(made, "a folder 2000 levels deep in the app's data, a file in each level (made here)");
		probe = open("/dev/null", O_RDONLY);
		close(probe);
		/* With few open files to have: a walk that kept one folder open a
		 * level would stop at the limit */
		getrlimit(RLIMIT_NOFILE, &was);
		few = was;
		few.rlim_cur = 96;
		setrlimit(RLIMIT_NOFILE, &few);
		check(apps_size(g_card, "block-drop", &all, &pack) && all > shallow,
		      "its room is counted to the bottom, with fewer than a hundred files open at once");
		/* A card that takes no rename (read only, or full for the longer
		 * name): nothing of the app is touched. Root writes a folder
		 * whatever its bits, so only another user is asked */
		if (geteuid() != 0) {
			chmod(at_card("Apps"), 0555);
			check(!apps_remove(g_card, "block-drop", &bytes) && there("Apps/block-drop/app.zyper") &&
			      !there("Apps/" APPS_GONE "block-drop"),
			      "a card that does not take the move aside: Remove App removes nothing, and the app is whole");
			chmod(at_card("Apps"), 0755);
		}
		check(apps_remove(g_card, "block-drop", &bytes) && bytes >= all && !there("Apps/block-drop"),
		      "Remove App removes the app's folder whatever its depth: all 2000 levels, the twenty folders "
		      "beside the way and the link, under the same limit");
		check(!there("Apps/" APPS_GONE "block-drop"),
		      "and nothing of it is left under the name it is emptied by (Apps/.gone-<id>)");
		setrlimit(RLIMIT_NOFILE, &was);
		k = open("/dev/null", O_RDONLY);
		close(k);
		check(k == probe, "and it leaves no file open");
		check(there("Books/mine.txt") && there("Books"),
		      "the link out of the tree was removed as a link: the folder it named, and its file, stay");
	}
	/* Names as long as a filesystem lets them be, well below the levels
	 * the walk keeps open, where it comes back to a folder by its name:
	 * forty levels of 255 bytes each, which is a path of ten thousand
	 * bytes, far past PATH_MAX; and under them a folder whose name is 255
	 * characters of three bytes each, 765 bytes, as an exFAT card holds
	 * one (where this computer's filesystem takes a name that long). A
	 * computer whose AppArmor watches the check opens nothing at a path
	 * over 8192 bytes, however it is reached (its path_max): there the
	 * way ends at the last level it takes, still past PATH_MAX. */
	{
		char ascii[256], cjk[766];
		int at, level, made, long_names = 0, probe, k, why = 0;

		mkdir(at_card("Apps/block-drop"), 0755);
		put("Apps/block-drop/app.zyper", "pack");
		mkdir(at_card("Apps/block-drop/data"), 0755);
		memset(ascii, 'n', 255);
		ascii[255] = '\0';
		for (k = 0; k < 255; k++) memcpy(cjk + 3 * k, "\xe6\xbc\xa2", 3);   /* U+6F22 */
		cjk[765] = '\0';
		made = (at = open(at_card("Apps/block-drop/data"), O_RDONLY | O_DIRECTORY)) >= 0;
		for (level = 0; made && level < 40; level++) {
			int f, next;

			errno = 0;
			made = (f = openat(at, "f", O_WRONLY | O_CREAT, 0644)) >= 0 && write(f, "long", 4) == 4;
			if (made) close(f);
			made = made && mkdirat(at, "beside", 0755) == 0 && (f = openat(at, "beside/f", O_WRONLY | O_CREAT, 0644)) >= 0;
			if (made) close(f);
			made = made && mkdirat(at, ascii, 0755) == 0 && (next = openat(at, ascii, O_RDONLY | O_DIRECTORY)) >= 0;
			if (made) {
				close(at);
				at = next;
			} else {
				why = errno;
				break;
			}
		}
		if (!made && why == ENAMETOOLONG && level * 256 > PATH_MAX) {
			made = 1;
			printf("       (this computer opens nothing deeper than %d of the forty folders, a path of %d bytes)\n", level, level * 256);
		}
		if (made && mkdirat(at, cjk, 0755) == 0) {
			int f, in = openat(at, cjk, O_RDONLY | O_DIRECTORY);

			long_names = 1;
			if (in >= 0) {
				if (mkdirat(in, "under", 0755) == 0 && (f = openat(in, "under/f", O_WRONLY | O_CREAT, 0644)) >= 0) close(f);
				close(in);
			}
		}
		if (at >= 0) close(at);
		if (!made) printf("       (level %d: %s)\n", level, strerror(why));
		check(made, "forty folders of 255 bytes' name each, one in the other (a path of ten thousand bytes), a file "
		            "and a second folder beside each (made here)");
		if (!long_names)
			printf("       (this computer's filesystem takes no name of 765 bytes: Remove App over one is looked at on a card)\n");
		probe = open("/dev/null", O_RDONLY);
		close(probe);
		check(apps_size(g_card, "block-drop", &all, &pack) && all > 0,
		      "their room is counted to the bottom, each long name kept whole on the way back up");
		check(apps_remove(g_card, "block-drop", &bytes) && !there("Apps/block-drop"),
		      long_names ? "Remove App removes them all, the folder with a name of 765 bytes and what is in it too"
		                 : "Remove App removes them all");
		k = open("/dev/null", O_RDONLY);
		close(k);
		check(k == probe, "and it leaves no file open");
	}
	/* The way itself, with no filesystem to say how long a name may be: a
	 * name of 765 bytes and one of 4096 kept and given back whole, byte for
	 * byte, after each other and over each other */
	{
		struct deepwalk_way w = { NULL, 0, 0 };
		static char n765[766], n4096[4097];
		const char *got;
		ino_t parent = 0;
		int ok;

		memset(n765, 'x', 765);
		memset(n4096, 'y', 4096);
		ok = deepwalk_push(&w, "short", 11) && deepwalk_push(&w, n765, 22) && deepwalk_push(&w, n4096, 33);
		got = ok ? deepwalk_pop(&w, &parent) : "";
		ok = ok && strlen(got) == 4096 && memcmp(got, n4096, 4097) == 0 && parent == 33;
		got = ok ? deepwalk_pop(&w, &parent) : "";
		ok = ok && strlen(got) == 765 && memcmp(got, n765, 766) == 0 && parent == 22;
		ok = ok && deepwalk_push(&w, n4096, 44);
		got = ok ? deepwalk_pop(&w, &parent) : "";
		ok = ok && strlen(got) == 4096 && parent == 44;
		got = ok ? deepwalk_pop(&w, &parent) : "";
		ok = ok && strcmp(got, "short") == 0 && parent == 11 && w.used == 0;
		check(ok, "the way down keeps a name of 765 bytes and one of 4096 whole, and gives each back as long as it is");
		free(w.buf);
	}
	/* The yes (the app again, as it was before) */
	mkdir(at_card("Apps/block-drop"), 0755);
	put("Apps/block-drop/app.zyper", "pack");
	mkdir(at_card("Apps/block-drop/data"), 0755);
	put("Apps/block-drop/data/save.bin", "0123456789");
	if (symlink("../../../Books/mine.txt", at_card("Apps/block-drop/data/link-out")) != 0) perror("symlink");
	check(apps_remove(g_card, "block-drop", &bytes) && bytes > 0, "Remove App removes the app's folder");
	check(!there("Apps/block-drop"), "the folder is gone, its saves and the links in them too");
	check(there("Books/mine.txt"), "the card folder it named stays, and the file its link pointed at");
	check(there("Apps/moss-quest/app.zyper") && there("Apps/dice-tray/zyper.manifest") &&
	      there("Apps/lap-timer/from-card") && there("Apps/.store/state-2.txt") && there("Apps/link-app"),
	      "every other app and the store's files stay");
	check(!apps_remove(g_card, "block-drop", &bytes), "an app already gone: nothing to remove, said");
	n = apps_list(g_card, &v, NULL);
	check(n == 6 && !find(v, n, "block-drop"), "and it is off the list");
	free(v);

	/* An Apps folder that is itself a link: nothing listed, nothing removed */
	mkdir(at_card("Elsewhere"), 0755);
	mkdir(at_card("Elsewhere/moved-app"), 0755);
	put("Elsewhere/moved-app/app.zyper", "pack");
	mkdir(at_card("card2"), 0755);
	if (symlink("../Elsewhere", at_card("card2/Apps")) != 0) perror("symlink");
	n = apps_list(at_card("card2"), &v, NULL);
	check(n == 0 && !v, "an Apps folder that is a link lists nothing");
	check(!apps_remove(at_card("card2"), "moved-app", &bytes) && there("Elsewhere/moved-app/app.zyper"),
	      "and Remove App through it refuses everything");

	char away[sizeof g_card + 16];
	snprintf(away, sizeof away, "rm -rf '%s'", g_card);
	if (system(away) != 0) printf("       could not remove %s\n", g_card);
	if (fails) { printf("appshelf: %d FAILED\n", fails); return 1; }
	printf("appshelf: ok\n");
	return 0;
}
