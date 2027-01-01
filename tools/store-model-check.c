/* SPDX-License-Identifier: GPL-3.0-only */
/* check-store-ui, its first part: what the store's screens show, without a
 * screen (src/store_model.h). The status file's lines as store/store.h
 * writes them; the kept list read from a card as a stranger's file; which
 * apps each tab holds on a handheld; what an app's one button says for each
 * state zystore can leave; what it asks for and what a waiting update adds;
 * the whole card as one of those things, and the card folder that has no
 * row beside it; when a download cut by the network goes on, and when
 * `zystore auto` is started by itself. */
#include "../src/appneeds.h"
#include "../src/store_model.h"
#include "../src/zyapp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails;

static void check(int ok, const char *what)
{
	if (!ok) {
		fails++;
		printf("FAIL %s\n", what);
	}
}

#define SIGN "sign 0123456789abcdef AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAQ==\n"
#define REC(id, build, ver, kind, more) \
	"app " id " " build " " ver "\nname " id "\nby me\nkind " kind "\nwhat A thing\nline One line.\napi 1\n" \
	"runtime native\n" more "size 1000 2000\n" \
	"sha256 0000000000000000000000000000000000000000000000000000000000000000\n" \
	"url https://a.example.org/" id ".zyper\nlicense MIT\nend-app\n"

static const char LIST[] =
	"zyper-catalog 1\nseq 7\napi 1\n"
	REC("alpha", "3", "1.2.0", "games", "asks rumble When it shakes\nasks lights They blink\n")
	REC("bravo", "2", "2.0", "games", "needs stick\n")
	REC("charlie", "5", "0.5", "apps", "asks internet To fetch\nfolder Books\n")
	REC("delta", "9", "0.9.3", "tools", "")
	REC("echo", "4", "4.0", "tools", "")
	REC("tidewater", "1", "1.0", "apps", "needs video\n")
	REC("umbra", "1", "1.0", "apps", "needs lantern\n")
	REC("vista", "1", "1.0", "games", "needs stick\nneeds video\n")
	"left foxtrot\nstop delta 9 It sent data.\nstop golf 2 Old and unsafe.\nend 8\n" SIGN;

static void status(void)
{
	static const char TEXT[] =
		"state downloading\r\ncmd install\nid block-drop\nbuild 32\nversion 3.2.0\nseq 12\napps 15\n"
		"done 450000\ntotal 1800000\nfiles 2 6\nneed 200900000\nmore rumble folder later-word\n"
		"updated 1\nwaiting 2\nmessage it \x01goes\nlater-key and its words\npid 4242\ntime 1797960000\n";
	stm_status s;

	stm_status_parse(TEXT, sizeof TEXT - 1, &s);
	check(s.state == STM_ST_DOWNLOADING && s.cmd == STM_CMD_INSTALL && !strcmp(s.id, "block-drop") && s.build == 32 &&
	      !strcmp(s.version, "3.2.0") && s.seq == 12 && s.apps == 15, "the status file's first lines, CRLF or LF");
	check(s.done == 450000 && s.total == 1800000 && s.files_done == 2 && s.files_total == 6 && s.need == 200900000ull,
	      "done, total, files and need");
	check(s.more == (ZYAPP_RUMBLE | ZYAPP_FOLDER), "more: the words the store knows as bits, a later word read past");
	check(s.updated == 1 && s.waiting == 2 && s.pid == 4242 && s.time == 1797960000ll, "updated, waiting, pid, time");
	check(!strcmp(s.message, "it  goes"), "a message's control character is a space on the screen");
	{
		static const char ALL[] = "state asks\nmore rumble lights internet card folder\n";
		static const char ONE[] = "state asks\nmore card\n", NONE[] = "state asks\nmore cards Card card2\n";

		stm_status_parse(ALL, sizeof ALL - 1, &s);
		check(s.more == (ZYAPP_RUMBLE | ZYAPP_LIGHTS | ZYAPP_INTERNET | ZYAPP_CARD | ZYAPP_FOLDER),
		      "more: all five words, the whole card among them");
		stm_status_parse(ONE, sizeof ONE - 1, &s);
		check(s.state == STM_ST_ASKS && s.more == ZYAPP_CARD, "more: the whole card alone");
		stm_status_parse(NONE, sizeof NONE - 1, &s);
		check(s.state == STM_ST_ASKS && s.more == 0, "a word that only looks like card gives nothing");
	}
	stm_status_parse("", 0, &s);
	check(s.state == STM_ST_NONE && s.cmd == STM_CMD_NONE, "an empty file is no state");
	stm_status_parse(NULL, 0, &s);
	check(s.state == STM_ST_NONE, "no file is no state");
	stm_status_parse("state a-later-word\ncmd refresh\nid ../../etc\ndone 12x\n", 46, &s);
	check(s.state == STM_ST_NONE && s.cmd == STM_CMD_REFRESH && !s.id[0] && s.done == 0,
	      "a later state is none, an id that is no id is dropped, a number that is none is 0");
	{
		static const char *const END[] = { "done", "nothing", "failed", "refused", "needs-system", "nolist", "unknown",
		                                   "running", "cancelled", "nostore", "stopped", "asks", "space", "offline",
		                                   "paused", "none-yet" };
		static const char *const WORK[] = { "refreshing", "downloading", "verifying", "installing", "removing",
		                                    "fetching" };
		char text[64];
		size_t i;

		for (i = 0; i < sizeof END / sizeof END[0]; i++) {
			snprintf(text, sizeof text, "state %s\n", END[i]);
			stm_status_parse(text, strlen(text), &s);
			check(s.state != STM_ST_NONE && !stm_working(s.state), END[i]);
		}
		for (i = 0; i < sizeof WORK / sizeof WORK[0]; i++) {
			snprintf(text, sizeof text, "state %s\n", WORK[i]);
			stm_status_parse(text, strlen(text), &s);
			check(stm_working(s.state), WORK[i]);
		}
	}
}

static app_item item(const char *id, const char *version, appstate_kind state, bool from_card, bool broken)
{
	app_item it;

	memset(&it, 0, sizeof it);
	snprintf(it.id, sizeof it.id, "%s", id);
	snprintf(it.name, sizeof it.name, "%s", id);
	snprintf(it.version, sizeof it.version, "%s", version);
	it.known = !broken;
	it.broken = broken;
	it.state = state;
	it.from_card = from_card;
	return it;
}

static const stm_app *app_of(const stm_set *s, const char *id)
{
	int at = stm_set_find(s, id);

	return at >= 0 ? &s->app[at] : NULL;
}

/* The apps the store's tabs offer a handheld that has what `says` says, in
 * the words the launcher tells zystore (ZYPEROS_STORE_HAS) */
static bool offered(const stm_list *l, const char *says, const char *want)
{
	const appneeds h = appneeds_read(says);
	char got[256] = "";
	stm_set s;

	if (!stm_set_build(&s, l, NULL, 0, 1, h.word, h.n, NULL)) return false;
	for (int i = 0; i < l->cat.napps; i++)
		for (int t = STM_TAB_GAMES; t <= STM_TAB_TOOLS; t++)
			for (int k = 0; k < s.ntab[t]; k++)
				if (!strcmp(s.app[s.tab[t][k]].id, l->cat.apps[i].id))
					snprintf(got + strlen(got), sizeof got - strlen(got), "%s%s", *got ? " " : "", l->cat.apps[i].id);
	stm_set_free(&s);
	if (strcmp(got, want)) printf("  one that has \"%s\" is offered: %s\n", says, got);
	return !strcmp(got, want);
}

static void list_and_tabs(const char *card)
{
	static const char *const STICK[] = { "stick" };
	char dir[600], path[700], cmd[1500];
	app_item inst[6];
	stm_question q_install, q_more;
	stm_list l;
	stm_set s;
	FILE *f;
	int n = 0;

	stm_list_load(card, 1, &l);
	check(!l.have && l.res == APPCAT_NONE, "a card with no kept list: none, and no fault");
	snprintf(dir, sizeof dir, "%s/Apps/.store", card);
	snprintf(cmd, sizeof cmd, "mkdir -p '%s'", dir);
	if (system(cmd) != 0) check(0, "the scratch card could not be made");
	stm_list_path(card, 1, path, sizeof path);
	f = fopen(path, "w");
	if (f) { fputs(LIST, f); fclose(f); }
	stm_list_load(card, 1, &l);
	check(l.have && l.cat.napps == 8 && l.cat.seq == 7 && l.mtime > 0, "the kept list is read whole");
	if (!l.have) { printf("  (%s)\n", l.why); return; }

	/* On the card: alpha one build behind, delta stopped, foxtrot left,
	 * echo from the cable, hotel of no list, india broken */
	inst[n++] = item("alpha", "1.1.0", APPSTATE_UPDATE, false, false);
	snprintf(inst[0].asks[0].what, sizeof inst[0].asks[0].what, "rumble");
	inst[0].nasks = 1;
	inst[n++] = item("delta", "0.9.3", APPSTATE_STOPPED, false, false);
	inst[n++] = item("echo", "9.9", APPSTATE_NONE, true, false);
	inst[n++] = item("foxtrot", "1.0", APPSTATE_LEFT, false, false);
	inst[n++] = item("hotel", "1.0", APPSTATE_NONE, false, false);
	inst[n++] = item("india", "", APPSTATE_NONE, false, true);

	{
		app_item installed = item("bravo", "1.0", APPSTATE_UPDATE, false, false);

		check(stm_set_build(&s, &l, &installed, 1, 1, NULL, 0, NULL), "old update notice without a stick");
		const stm_app *old = app_of(&s, "bravo");
		check(old && !old->rec && old->kind == STM_OPEN, "keep the installed app without its stick-only update");
		stm_set_free(&s);
	}
	check(stm_set_build(&s, &l, inst, n, 1, NULL, 0, NULL), "the set is built");
	check(s.ntab[STM_TAB_GAMES] == 1 && !strcmp(s.app[s.tab[STM_TAB_GAMES][0]].id, "alpha"),
	      "Games on a handheld with no stick: the game that needs one is left out");
	check(s.ntab[STM_TAB_APPS] == 1 && !strcmp(s.app[s.tab[STM_TAB_APPS][0]].id, "charlie"), "Apps has the app");
	check(s.ntab[STM_TAB_TOOLS] == 1 && !strcmp(s.app[s.tab[STM_TAB_TOOLS][0]].id, "echo"),
	      "Tools: the build the catalog stopped is offered nowhere");
	check(s.ntab[STM_TAB_INSTALLED] == 6, "Installed has every app on the card, the list's or not");
	check(!strcmp(s.app[s.tab[STM_TAB_INSTALLED][3]].id, "foxtrot") && !strcmp(s.app[s.tab[STM_TAB_INSTALLED][5]].id, "india"),
	      "in the shelf's order");
	{
		const stm_app *alpha = app_of(&s, "alpha"), *delta = app_of(&s, "delta"), *echo = app_of(&s, "echo");
		const stm_app *fox = app_of(&s, "foxtrot"), *hotel = app_of(&s, "hotel"), *india = app_of(&s, "india");
		const stm_app *charlie = app_of(&s, "charlie");
		stm_ask asks[STM_ASKS];
		stm_stage g;
		stm_status st;
		int k;

		check(alpha && alpha->kind == STM_UPDATE && alpha->rec && alpha->inst, "an app with a newer build: Update");
		check(delta && delta->kind == STM_STOPPED && !delta->safe,
		      "a stopped app whose build in the list is the stopped one: no safe version");
		check(echo && echo->kind == STM_OPEN && echo->from_card, "a pack from the cable is never offered an update");
		check(fox && fox->kind == STM_OPEN && fox->left && !fox->rec, "an app that left the store still opens");
		check(hotel && hotel->kind == STM_OPEN && !hotel->rec, "an app the list never had opens");
		check(india && india->kind == STM_BROKEN, "an app whose files do not read is broken");
		check(charlie && charlie->kind == STM_GET && !charlie->inst, "an app not on the card: Get");

		/* what it asks for */
		k = stm_asks(alpha, asks);
		check(k == 2 && asks[0].bit == ZYAPP_RUMBLE && !asks[0].added && asks[1].bit == ZYAPP_LIGHTS && asks[1].added &&
		      !strcmp(asks[1].reason, "They blink"), "a waiting update's new thing is marked, with the maker's reason");
		check(stm_ask_bits(asks, k) == (ZYAPP_RUMBLE | ZYAPP_LIGHTS), "what it asks for as bits");
		check(stm_asks_only(asks, k, ZYAPP_LIGHTS, asks) == 1 && asks[0].bit == ZYAPP_LIGHTS, "and the rows of one of them");
		k = stm_asks(charlie, asks);
		check(k == 2 && asks[0].bit == ZYAPP_INTERNET && asks[1].bit == ZYAPP_FOLDER && !strcmp(asks[1].folder, "Books") &&
		      !asks[0].added && !asks[1].added, "the internet, and a card folder by its name; nothing added on a first install");
		check(stm_asks(hotel, asks) == 0, "an app that asks for nothing has no row");

		/* the button */
		memset(&st, 0, sizeof st);
		stm_stage_of(charlie, &st, false, false, &g);
		check(g.act == STM_ACT_GET && g.said == STM_SAID_NONE, "no status: Get");
		stm_stage_of(alpha, &st, false, false, &g);
		check(g.act == STM_ACT_UPDATE, "Update");
		stm_stage_of(hotel, &st, false, false, &g);
		check(g.act == STM_ACT_OPEN, "Open");
		stm_stage_of(delta, &st, false, false, &g);
		check(g.act == STM_ACT_NONE, "a stopped app with no safe version has no button");
		stm_stage_of(india, &st, false, false, &g);
		check(g.act == STM_ACT_NONE, "nor a broken one");
		st.cmd = STM_CMD_INSTALL;
		snprintf(st.id, sizeof st.id, "charlie");
		st.state = STM_ST_DOWNLOADING;
		st.done = 250;
		st.total = 1000;
		stm_stage_of(charlie, &st, true, false, &g);
		check(g.act == STM_ACT_BUSY && g.percent == 25 && g.frac > 0.24f && g.frac < 0.26f, "downloading: the ring at its percent");
		check(stm_row_of(charlie, &g, false) == STM_ROW_PERCENT, "and its row says the percent");
		stm_stage_of(alpha, &st, true, false, &g);
		check(g.act == STM_ACT_UPDATE, "a status about another app says nothing of this one");
		stm_stage_of(charlie, &st, false, false, &g);
		check(g.act == STM_ACT_GET, "downloading, and no copy runs: the word of one that is gone");
		stm_stage_of(charlie, &st, false, true, &g);
		check(g.act == STM_ACT_PAUSED, "...and it waits to go on: Paused");
		st.state = STM_ST_VERIFYING;
		stm_stage_of(charlie, &st, true, false, &g);
		check(g.act == STM_ACT_CHECK && g.percent == 100, "verifying: the ring full, Checking");
		st.state = STM_ST_INSTALLING;
		stm_stage_of(charlie, &st, true, false, &g);
		check(g.act == STM_ACT_INSTALL, "installing");
		st.state = STM_ST_OFFLINE;
		stm_stage_of(charlie, &st, false, true, &g);
		check(g.act == STM_ACT_PAUSED && g.said == STM_SAID_NONE, "no network: Paused, and it is no fault");
		st.state = STM_ST_SPACE;
		st.need = 200900000ull;
		stm_stage_of(charlie, &st, false, false, &g);
		check(g.act == STM_ACT_GET && g.said == STM_SAID_SPACE && g.need == 200900000ull, "no room: Get again, and how much it needs");
		st.state = STM_ST_REFUSED;
		stm_stage_of(charlie, &st, false, false, &g);
		check(g.said == STM_SAID_REFUSED, "refused is said");
		st.state = STM_ST_NEEDS_SYSTEM;
		stm_stage_of(charlie, &st, false, false, &g);
		check(g.said == STM_SAID_NEEDS_SYSTEM, "needs a newer ZyperOS is said");
		st.state = STM_ST_FAILED;
		stm_stage_of(charlie, &st, false, false, &g);
		check(g.said == STM_SAID_FAILED, "failed is said");
		st.state = STM_ST_STOPPED;
		stm_stage_of(charlie, &st, false, false, &g);
		check(g.said == STM_SAID_STOPPED, "a stopped build is said");
		st.state = STM_ST_ASKS;
		st.more = ZYAPP_LIGHTS;
		st.cmd = STM_CMD_UPDATE;
		snprintf(st.id, sizeof st.id, "alpha");
		stm_stage_of(alpha, &st, false, false, &g);
		check(g.act == STM_ACT_UPDATE && g.asks && g.more == ZYAPP_LIGHTS && g.said == STM_SAID_NONE,
		      "status 6: the button stays Update, and what it asks for more is known");
		st.state = STM_ST_DONE;
		stm_stage_of(alpha, &st, false, false, &g);
		check(g.installed_now, "done is done");
		st.cmd = STM_CMD_ART;
		st.state = STM_ST_FAILED;
		stm_stage_of(alpha, &st, false, false, &g);
		check(g.said == STM_SAID_NONE, "a look for pictures that failed is no fault of the app's");

		/* A yes (11.105): the one rule of both questions. What is granted is
		 * the rows shown, of the record they were made from. */
		{
			stm_question q;
			stm_consent c;

			check(stm_question_of(charlie, 0, 0, &q_install) && q_install.n == 2 &&
			      q_install.row[0].bit == ZYAPP_INTERNET && q_install.row[1].bit == ZYAPP_FOLDER &&
			      !strcmp(q_install.row[0].reason, "To fetch") && !strcmp(q_install.row[1].folder, "Books"),
			      "Install App's question: a row for each thing the record asks for, with its reason");
			check(q_install.consent.words == (ZYAPP_INTERNET | ZYAPP_FOLDER) && q_install.consent.build == 5 &&
			      !strcmp(q_install.consent.folder, "Books") && !strcmp(q_install.name, "charlie") &&
			      !strcmp(q_install.version, "0.5") && !q_install.had[0],
			      "...and its consent is those rows' bits, the record's build and its card folder");
			check(stm_question_of(alpha, ZYAPP_LIGHTS, 3, &q_more) && q_more.n == 1 && q_more.row[0].bit == ZYAPP_LIGHTS &&
			      q_more.consent.words == ZYAPP_LIGHTS && q_more.consent.build == 3 && !q_more.consent.folder[0] &&
			      !strcmp(q_more.version, "1.2.0") && !strcmp(q_more.had, "1.1.0"),
			      "Update App's question: the one row zystore's status names, and a consent of that row alone");
			check(!stm_question_of(alpha, ZYAPP_LIGHTS | ZYAPP_INTERNET, 3, &q) && !q.n && !q.consent.words,
			      "a status that names a thing the record has no row for: no question, nothing to grant");
			check(!stm_question_of(alpha, ZYAPP_FOLDER, 3, &q) && !q.consent.words,
			      "...nor for a card folder the record does not name");
			check(!stm_question_of(alpha, ZYAPP_LIGHTS, 4, &q) && !q.n && !q.consent.build,
			      "a status about another build than the record's: no question");
			check(stm_question_of(alpha, ZYAPP_LIGHTS, 0, &q) && q.consent.words == ZYAPP_LIGHTS,
			      "a status that names no build is held to its rows alone");
			check(!stm_question_of(hotel, 0, 0, &q) && !stm_question_of(echo, 0, 0, &q) && !stm_question_of(NULL, 0, 0, &q),
			      "no record of the app, or a pack from the cable: no question");
			check(!app_of(&s, "bravo"), "no question for a stick-only app without a stick");
			stm_consent_none(alpha->rec, &c);
			check(c.words == 0 && c.build == 3 && !c.folder[0], "an update's first ask names the record and carries no word");
			/* a consent kept while a download waits, held to the record again */
			check(stm_consent_holds(&q_install.consent, charlie->rec), "a consent holds for the record it was given for");
			check(!stm_consent_holds(&q_install.consent, alpha->rec) && !stm_consent_holds(&q_install.consent, NULL) &&
			      !stm_consent_holds(NULL, charlie->rec), "not for another record, nor for none");
			c = q_install.consent;
			appcat_app other = *charlie->rec;
			other.sha256 = "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210";
			check(!stm_consent_holds(&c, &other), "a different pack cannot reuse consent for the same build");
			c.build = 4;
			check(!stm_consent_holds(&c, charlie->rec), "a record of another build drops it");
			c = q_install.consent;
			snprintf(c.folder, sizeof c.folder, "Shelf");
			check(!stm_consent_holds(&c, charlie->rec), "a record whose card folder has another name drops it");
			memset(&c, 0, sizeof c);
			check(!stm_consent_holds(&c, charlie->rec), "a consent that names no build holds nothing");
		}

		/* a row's end */
		memset(&st, 0, sizeof st);
		stm_stage_of(alpha, &st, false, false, &g);
		check(stm_row_of(alpha, &g, false) == STM_ROW_UPDATE, "a row: Update");
		stm_stage_of(delta, &st, false, false, &g);
		check(stm_row_of(delta, &g, true) == STM_ROW_STOPPED, "Stopped");
		stm_stage_of(hotel, &st, false, false, &g);
		check(stm_row_of(hotel, &g, false) == STM_ROW_TICK && stm_row_of(hotel, &g, true) == STM_ROW_NONE,
		      "a tick on an installed app, but not on Installed");
		stm_stage_of(charlie, &st, false, false, &g);
		check(stm_row_of(charlie, &g, false) == STM_ROW_NONE, "nothing on an app that is not on the card");
	}
	stm_set_free(&s);

	/* A restricted image still lists what is installed, but never offers a
	 * package it could not start. A stopped build stays stopped. */
	{
		const appcat_app *allowed = appcat_find(&l.cat, "charlie");
		char names[200];
		const stm_app *old, *stopped;

		if (!allowed) { check(0, "the sample catalog has charlie"); return; }
		snprintf(names, sizeof names, "other=%s", allowed->sha256);
		check(stm_set_build(&s, &l, inst, n, 1, STICK, 1, names), "restricted view");
		check(!s.ntab[STM_TAB_GAMES] && !s.ntab[STM_TAB_APPS] && !s.ntab[STM_TAB_TOOLS],
		      "an unrelated ID with the same sum grants no download");
		old = app_of(&s, "alpha");
		stopped = app_of(&s, "delta");
		check(s.ntab[STM_TAB_INSTALLED] == n && old && !old->rec && old->kind == STM_OPEN,
		      "the installed build stays available without an ineligible update");
		check(stopped && stopped->kind == STM_STOPPED && !stopped->safe,
		      "a stopped build does not gain an ineligible replacement");
		stm_set_free(&s);
		snprintf(names, sizeof names, "charlie=%064d charlie=%s", 1, allowed->sha256);
		check(stm_set_build(&s, &l, inst, n, 1, STICK, 1, names), "restricted view with one match");
		check(s.ntab[STM_TAB_APPS] == 1 && !strcmp(s.app[s.tab[STM_TAB_APPS][0]].id, "charlie") &&
		      !s.ntab[STM_TAB_GAMES] && !s.ntab[STM_TAB_TOOLS], "an exact second entry enables only that app");
		stm_set_free(&s);
		check(stm_set_build(&s, &l, inst, n, 1, NULL, 0, ""), "no first packs");
		check(s.ntab[STM_TAB_INSTALLED] == n && !s.ntab[STM_TAB_APPS], "no downloads with an empty list");
		stm_set_free(&s);
	}
	check(stm_set_build(&s, &l, inst, n, 1, STICK, 1, NULL), "the set again, for a handheld with a stick");
	check(s.ntab[STM_TAB_GAMES] == 2, "Games on a handheld with a stick has the game that needs one");
	/* Each handheld by what it has (plat_app_needs) */
	check(offered(&l, "", "alpha charlie echo"), "a handheld with no stick and no video: neither app that needs one");
	check(offered(&l, "video", "alpha charlie echo tidewater"), "one that plays video and has no stick: the app that needs video");
	check(offered(&l, "stick", "alpha bravo charlie echo"), "one with a stick and no video: no app that needs video");
	check(offered(&l, "stick video", "alpha bravo charlie echo tidewater vista"), "one with both: the game that needs both");
	check(offered(&l, "lantern stick vide videos video-2", "alpha bravo charlie echo"),
	      "a word nobody knows is on no handheld, and part of a word is not the word");
	{
		stm_question q;

		check(stm_question_of(app_of(&s, "bravo"), 0, 0, &q) && q.n == 0 && q.consent.words == 0 && q.consent.build == 2,
		      "an app that asks for nothing: no row, and a consent with no word for its build");
	}
	stm_set_free(&s);
	check(stm_set_build(&s, NULL, inst, n, 1, NULL, 0, NULL) && s.ntab[STM_TAB_INSTALLED] == 6 && !s.ntab[STM_TAB_GAMES] &&
	      !s.ntab[STM_TAB_TOOLS], "with no list: the card's apps alone");
	check(app_of(&s, "delta") && app_of(&s, "delta")->kind == STM_STOPPED && app_of(&s, "alpha")->kind == STM_OPEN,
	      "and a stop is still a stop, while an update with no list to come from is none");
	stm_set_free(&s);
	stm_list_free(&l);

	/* A question is its own copy of every word it shows: the list it was
	 * made from and the set are read again under it while it is on the
	 * screen. Both are freed here, and then every byte of the two questions
	 * is read: under the address sanitizer (this check's build), a word
	 * still in the list's or the set's memory stops it. */
	{
		const stm_question *both[2] = { &q_install, &q_more };
		size_t sum = 0;

		for (int k = 0; k < 2; k++) {
			const unsigned char *b = (const unsigned char *)both[k];

			for (size_t i = 0; i < sizeof *both[k]; i++) sum += b[i];
			sum += strlen(both[k]->name) + strlen(both[k]->version) + strlen(both[k]->had) + strlen(both[k]->consent.folder);
			for (int i = 0; i < both[k]->n; i++) sum += strlen(both[k]->row[i].reason) + strlen(both[k]->row[i].folder);
		}
		check(sum > 0 && !strcmp(q_install.row[0].reason, "To fetch") && !strcmp(q_install.row[1].folder, "Books") &&
		      !strcmp(q_install.name, "charlie") && !strcmp(q_more.had, "1.1.0") && q_more.consent.words == ZYAPP_LIGHTS,
		      "a question and its consent outlive the list and the set they were made from");
	}

	/* The file as a stranger's: a link is not followed, and a list for a
	 * later level says so */
	{
		char real[sizeof path + 8];

		snprintf(real, sizeof real, "%s.real", path);
		if (rename(path, real) != 0 || symlink("apps-1.txt.real", path) != 0) check(0, "the link could not be made");
	}
	stm_list_load(card, 1, &l);
	check(!l.have && l.res == APPCAT_FILE, "a kept list that is a link is not read");
	unlink(path);
	f = fopen(path, "w");
	if (f) { fputs("zyper-catalog 1\nseq 8\napi 2\nend 0\n" SIGN, f); fclose(f); }
	stm_list_load(card, 1, &l);
	check(!l.have && l.res == APPCAT_NEWER, "a list for a later level needs a newer ZyperOS");
	stm_list_free(&l);
	f = fopen(path, "w");
	if (f) { fputs("zyper-catalog 1\nseq 8\napi 1\napp x\n", f); fclose(f); }
	stm_list_load(card, 1, &l);
	check(!l.have && l.res == APPCAT_BAD && !l.arena, "a file that is no list is none, and nothing of it is kept");
}

/* The whole card (docs/apps.md, "The whole card"): the fifth thing an app
 * can ask for, and the one that can lose a player's files. On the card:
 * kilo and mike one build behind, each asking for less than its record. */
static const char CARD_LIST[] =
	"zyper-catalog 1\nseq 9\napi 1\n"
	REC("juliet", "1", "1.0", "tools", "asks card To move your files between folders\n")
	REC("kilo", "4", "2.0", "tools", "asks rumble On a copy done\nasks card To copy and rename files\nfolder Inbox\n")
	REC("lima", "2", "1.1", "apps",
	    "asks rumble A\nasks lights B\nasks internet C\nasks card To back up your saves\nfolder Backups\n")
	REC("mike", "3", "3.0", "tools", "asks card To list every file\nfolder Notes\n")
	"end 4\n" SIGN;

static void the_whole_card(const char *card)
{
	char path[700];
	app_item inst[2];
	stm_ask asks[STM_ASKS];
	stm_question q;
	stm_list l;
	stm_set s;
	FILE *f;
	int k;

	stm_list_path(card, 1, path, sizeof path);
	unlink(path);
	f = fopen(path, "w");
	if (f) { fputs(CARD_LIST, f); fclose(f); }
	stm_list_load(card, 1, &l);
	check(l.have && l.cat.napps == 4, "a kept list whose records ask for the whole card is read whole");
	if (!l.have) { printf("  (%s)\n", l.why); return; }
	check(l.cat.apps[0].nasks == 1 && !strcmp(l.cat.apps[0].asks[0].what, "card") &&
	      !strcmp(l.cat.apps[0].asks[0].reason, "To move your files between folders"),
	      "the record keeps the word and the maker's reason");
	check(l.cat.apps[2].nasks == 4 && !strcmp(l.cat.apps[2].asks[3].what, "card") && !strcmp(l.cat.apps[2].folder, "Backups"),
	      "a record with all four words and a card folder keeps every one");

	/* kilo on the card asks for rumble and its folder; mike for the whole
	 * card, with no folder yet */
	inst[0] = item("kilo", "1.9", APPSTATE_UPDATE, false, false);
	snprintf(inst[0].asks[0].what, sizeof inst[0].asks[0].what, "rumble");
	inst[0].nasks = 1;
	snprintf(inst[0].folder, sizeof inst[0].folder, "Inbox");
	inst[1] = item("mike", "2.9", APPSTATE_UPDATE, false, false);
	snprintf(inst[1].asks[0].what, sizeof inst[1].asks[0].what, "card");
	inst[1].nasks = 1;
	check(stm_set_build(&s, &l, inst, 2, 1, NULL, 0, NULL), "the set is built");
	{
		const stm_app *juliet = app_of(&s, "juliet"), *kilo = app_of(&s, "kilo"), *lima = app_of(&s, "lima");
		const stm_app *mike = app_of(&s, "mike");

		/* the rows of a page, and what Asks for counts */
		k = stm_asks(juliet, asks);
		check(k == 1 && asks[0].bit == ZYAPP_CARD && !asks[0].added &&
		      !strcmp(asks[0].reason, "To move your files between folders"),
		      "the whole card is a thing an app asks for, with the maker's reason");
		k = stm_asks(lima, asks);
		check(k == 5 && asks[0].bit == ZYAPP_RUMBLE && asks[1].bit == ZYAPP_LIGHTS && asks[2].bit == ZYAPP_INTERNET &&
		      asks[3].bit == ZYAPP_CARD && asks[4].bit == ZYAPP_FOLDER && !strcmp(asks[4].folder, "Backups"),
		      "five things at the most: the four words and a card folder");
		check(stm_ask_bits(asks, k) == (ZYAPP_RUMBLE | ZYAPP_LIGHTS | ZYAPP_INTERNET | ZYAPP_CARD | ZYAPP_FOLDER),
		      "...and their bits");
		k = stm_asks(kilo, asks);
		check(k == 3 && asks[1].bit == ZYAPP_CARD && asks[1].added && !asks[0].added && !asks[2].added,
		      "a waiting update that adds the whole card: marked, and what it had is not");
		k = stm_asks(mike, asks);
		check(k == 2 && asks[0].bit == ZYAPP_CARD && !asks[0].added && asks[1].bit == ZYAPP_FOLDER && asks[1].added,
		      "a waiting update that adds a folder to an app with the whole card: the folder is marked");

		/* Install App */
		check(stm_question_of(juliet, 0, 0, &q) && q.n == 1 && q.card && q.row[0].bit == ZYAPP_CARD &&
		      !q.row[0].folder[0] && !strcmp(q.row[0].reason, "To move your files between folders") &&
		      q.consent.words == ZYAPP_CARD && q.consent.build == 1 && !q.consent.folder[0],
		      "Install App for the whole card: its row, and a consent of that word");
		check(stm_question_of(kilo, 0, 0, &q) && q.n == 2 && q.card && q.row[0].bit == ZYAPP_RUMBLE &&
		      q.row[1].bit == ZYAPP_CARD && !strcmp(q.row[1].folder, "Inbox"),
		      "the whole card and a card folder: the folder has no row, The whole card's row stands for both");
		check(q.consent.words == (ZYAPP_RUMBLE | ZYAPP_CARD | ZYAPP_FOLDER) && q.consent.build == 4 &&
		      !strcmp(q.consent.folder, "Inbox"), "...and a yes grants both, for that folder by its name");
		check(stm_question_of(lima, 0, 0, &q) && q.n == 4 && q.card && q.row[3].bit == ZYAPP_CARD &&
		      !strcmp(q.row[3].folder, "Backups") &&
		      q.consent.words == (ZYAPP_RUMBLE | ZYAPP_LIGHTS | ZYAPP_INTERNET | ZYAPP_CARD | ZYAPP_FOLDER),
		      "an app that asks for everything: four rows, and a consent of all five");

		/* Update App: the rows are zystore's `more`, exactly */
		check(stm_question_of(kilo, ZYAPP_CARD, 4, &q) && q.n == 1 && q.card && q.row[0].bit == ZYAPP_CARD &&
		      !q.row[0].folder[0] && q.consent.words == ZYAPP_CARD,
		      "Update App: an update that adds the whole card to an app that has its folder asks for the card alone");
		check(stm_question_of(mike, ZYAPP_FOLDER, 3, &q) && q.n == 1 && !q.card && q.row[0].bit == ZYAPP_FOLDER &&
		      !strcmp(q.row[0].folder, "Notes") && q.consent.words == ZYAPP_FOLDER,
		      "...one that adds a folder to an app that has the card: the folder's own row, and no word of the card");
		check(stm_question_of(lima, ZYAPP_CARD | ZYAPP_FOLDER, 2, &q) && q.n == 1 && q.card &&
		      q.row[0].bit == ZYAPP_CARD && !strcmp(q.row[0].folder, "Backups") &&
		      q.consent.words == (ZYAPP_CARD | ZYAPP_FOLDER),
		      "...one that adds both: one row, both granted");
		check(!stm_question_of(app_of(&s, "juliet"), ZYAPP_CARD | ZYAPP_FOLDER, 1, &q) && !q.n && !q.consent.words && !q.card,
		      "a status wider than the record (the card and a folder, of a record with no folder): no question");
		check(!stm_question_of(mike, ZYAPP_CARD | ZYAPP_INTERNET, 3, &q) && !q.consent.words,
		      "...nor one that names the internet beside the card the record asks for");
		check(!stm_question_of(juliet, ZYAPP_CARD, 2, &q) && !q.consent.words,
		      "...nor the whole card for another build than the record's");
	}
	stm_set_free(&s);
	stm_list_free(&l);
	/* A record with a word of a later level is no list this reader takes:
	 * the list's grammar refuses it (src/appcat.h), so no screen shows a
	 * thing it has no row for */
	f = fopen(path, "w");
	if (f) {
		fputs("zyper-catalog 1\nseq 10\napi 1\n" REC("november", "1", "1.0", "tools", "asks camera To see\n") "end 1\n" SIGN, f);
		fclose(f);
	}
	stm_list_load(card, 1, &l);
	check(!l.have && l.res == APPCAT_BAD, "a list whose record asks for a word this level does not know is no list");
	stm_list_free(&l);
}

static void by_itself(void)
{
	stm_resume r = { 0 };
	stm_auto a = { 0 };
	stm_again g = { 0 };
	{
		stm_auto late = { .net_was = true, .started = 1000000, .refreshed = 1000010 };
		check(!stm_auto_due(&late, true, false, 1086400) &&
		      stm_auto_due(&late, true, false, 1086410), "the worker reached the catalog ten seconds after launch");
		late.refreshed = 1087010;
		check(!stm_auto_due(&late, true, false, 1172810) &&
		      stm_auto_due(&late, true, false, 1173410), "manual refresh starts a new catalog day");
		late.refreshed = 1173420;
		late.due = true;
		check(stm_auto_due(&late, true, false, 1259800) &&
		      !stm_auto_due(&late, true, false, 1259820) &&
		      stm_auto_due(&late, true, false, 1260100), "a waiting update keeps the five-minute floor without losing a day");
	}


	check(!stm_resume_due(&r, false, false, 1000), "a download that waits: nothing with no network");
	check(stm_resume_due(&r, true, false, 2000), "the network comes: it goes on at once");
	check(!stm_resume_due(&r, true, false, 60000), "it stopped again: not within 2 minutes");
	check(stm_resume_due(&r, true, false, 2000 + 120000), "after 2 minutes");
	check(!stm_resume_due(&r, true, false, 2000 + 120000 + 200000), "then not within 4");
	check(stm_resume_due(&r, true, false, 2000 + 120000 + 240000), "after 4");
	check(!stm_resume_due(&r, false, false, 900000), "the network gone: nothing");
	check(stm_resume_due(&r, true, false, 901000), "and back: at once");
	memset(&r, 0, sizeof r);
	check(!stm_resume_due(&r, true, true, 1000), "never by itself over a phone's mobile data");

	check(!stm_auto_due(&a, false, false, 1000000), "zystore auto: nothing with no network");
	check(stm_auto_due(&a, true, false, 1000010) && a.started == 1000010, "the network comes, never run: now");
	check(!stm_auto_due(&a, true, false, 1000100), "not again a minute later");
	check(!stm_auto_due(&a, false, false, 1000200) && !stm_auto_due(&a, true, false, 1000210),
	      "the network back within 5 minutes of a run: not again");
	check(!stm_auto_due(&a, false, false, 1000500) && stm_auto_due(&a, true, false, 1000600),
	      "the network back later: again");
	check(!stm_auto_due(&a, true, false, 1000600 + 3600), "an hour on: nothing");
	check(stm_auto_due(&a, true, false, 1000600 + 24 * 3600), "a day on: again");
	a.due = true;
	check(!stm_auto_due(&a, true, false, a.started + 60) && a.due, "the store left with updates waiting, a minute after a run: it waits");
	check(stm_auto_due(&a, true, false, a.started + 301) && !a.due, "and goes once 5 minutes are past");
	a.due = true;
	check(!stm_auto_due(&a, true, true, a.started + 100000), "never over a phone's mobile data");
	{
		stm_auto o = { .started = 5000, .reached = 5000 };

		o.started = 900000;
		check(stm_auto_ended(&o, true) == 5000, "a look that found no network: the one before it is kept");
		o.started = 900400;
		check(stm_auto_ended(&o, true) == 5000, "a second one after it: still the last that found one");
		o.started = 900800;
		check(stm_auto_ended(&o, false) == 900800, "a look that found the network is kept");
	}

	/* A look that had no network, by the network and never by the clock */
	stm_again_start(&g, 7);
	check(!stm_again_due(&g, true, 8), "a look that is not known to have failed: nothing");
	stm_again_end(&g, false);
	check(!stm_again_due(&g, true, 8), "a look that ended well: nothing, whatever lease comes");
	stm_again_start(&g, 7);
	stm_again_end(&g, true);
	check(!stm_again_due(&g, true, 7) && !stm_again_due(&g, true, 7), "no network, and the same lease still: not again");
	check(stm_again_due(&g, true, 8), "the lease was written after the look began: again, at once");
	check(!stm_again_due(&g, true, 9), "...and once");
	stm_again_start(&g, 0);
	stm_again_end(&g, true);
	check(!stm_again_due(&g, true, 0), "an address and no name server: nothing");
	check(stm_again_due(&g, true, 5), "...and the name servers after it: again");
	stm_again_start(&g, 8);
	stm_again_end(&g, true);
	check(!stm_again_due(&g, false, 8), "the network gone: nothing");
	check(stm_again_due(&g, true, 8), "...and back: again, though a minute ago it was asked");
}

int main(int argc, char **argv)
{
	char card[] = "/tmp/store-model-check.XXXXXX";

	(void)argc; (void)argv;
	if (!mkdtemp(card)) { printf("FAIL no scratch folder\n"); return 1; }
	status();
	list_and_tabs(card);
	the_whole_card(card);
	by_itself();
	{
		char cmd[128];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", card);
		if (system(cmd) != 0) printf("  (%s is left behind)\n", card);
	}
	printf("store-model: %d failed\n", fails);
	return fails != 0;
}
