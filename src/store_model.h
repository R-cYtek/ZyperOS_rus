/* SPDX-License-Identifier: GPL-3.0-only */
/* What the store's screens show (DESIGN.md 11.103 to 11.105, docs/apps.md "On
 * the handheld"), from what the store's engine left on the card and what the
 * Apps shelf read there: the status file's lines, the kept list, which apps
 * each tab holds on this handheld, what an app's one button says, what it
 * asks for, and when a download that stopped goes on. Like src/sysupdate.h,
 * nothing here touches SDL, a device or the launcher, and but for the kept
 * list's read it opens no file: src/store_run.c reads the card and starts
 * zystore, the screens draw, and tools/store-model-check.c holds every rule
 * here on a computer.
 *
 * The launcher links no crypto library (src/appcat.h), so it cannot check
 * the list's signature. It reads the file zystore kept, and only for what a
 * screen SHOWS: an install, an update and an app's start each go through
 * zystore, which checks that file's signature again before it believes a
 * line of it (store/store.h). */
#ifndef ZYPEROS_STORE_MODEL_H
#define ZYPEROS_STORE_MODEL_H

#include "appcat.h"
#include "appshelf.h"
#include "zypack.h"

#include <stdbool.h>
#include <stddef.h>

/* ---- the status file (store/store.h, "The status file") -------------------- */

typedef enum {
	STM_ST_NONE,          /* no file yet, or a state word of a later store */
	/* while it works */
	STM_ST_REFRESHING, STM_ST_DOWNLOADING, STM_ST_VERIFYING, STM_ST_INSTALLING, STM_ST_REMOVING,
	STM_ST_FETCHING,
	/* how it ended */
	STM_ST_DONE, STM_ST_NOTHING, STM_ST_FAILED, STM_ST_REFUSED, STM_ST_NEEDS_SYSTEM, STM_ST_NOLIST,
	STM_ST_UNKNOWN, STM_ST_RUNNING, STM_ST_CANCELLED, STM_ST_NOSTORE, STM_ST_STOPPED, STM_ST_ASKS,
	STM_ST_SPACE, STM_ST_OFFLINE, STM_ST_PAUSED, STM_ST_NONE_YET,
} stm_state;

typedef enum {
	STM_CMD_NONE, STM_CMD_REFRESH, STM_CMD_STATE, STM_CMD_INSTALL, STM_CMD_UPDATE, STM_CMD_REMOVE,
	STM_CMD_ART, STM_CMD_AUTO,
} stm_cmd;

/* The catalog's reason for a stop is the longest message there is */
#define STM_MESSAGE (APPCAT_STOP_CHARS * 4 + 64)

typedef struct {
	stm_state state;
	stm_cmd cmd;
	char id[ZYPACK_ID_MAX + 1];
	long build;
	char version[ZYPACK_VERSION_MAX + 1];
	long long seq;
	int apps;
	unsigned long long done, total, need;
	int files_done, files_total;
	unsigned more;             /* state asks: ZYAPP_RUMBLE and the rest (src/zyapp.h) */
	int updated, waiting;
	char message[STM_MESSAGE];
	long pid;
	long long time;
} stm_status;

/* The file's text, `len` bytes with or without a NUL after them. A missing
 * or empty one is STM_ST_NONE. A line it does not know is read past, as a
 * later store's would be; a number that is none is 0. */
void stm_status_parse(const char *text, size_t len, stm_status *out);
/* Whether a state is one zystore is at work in */
bool stm_working(stm_state s);
/* zystore's word for a command ("install"), "" for none */
const char *stm_cmd_word(stm_cmd c);

/* ---- the kept list ------------------------------------------------------------ */

typedef struct {
	void *arena;               /* the file's bytes and the list's tables (free it: stm_list_free) */
	appcat cat;
	bool have;                 /* `cat` is a list that read whole */
	appcat_result res;         /* APPCAT_NONE: the card keeps none */
	char why[APPCAT_WHY_MAX];
	long long mtime, size;     /* the file's as it was read, 0 for none: to see that it changed */
} stm_list;

/* <card>/Apps/.store/apps-<level>.txt into `out`: opened as itself (never
 * through a link), a plain file of APPCAT_FILE_MAX at most, read whole, its
 * lines held to every rule of src/appcat.h. The signature is zystore's to
 * check (above). */
void stm_list_load(const char *card, int level, stm_list *out);
void stm_list_free(stm_list *l);
/* That file's place, for whoever asks when it changed. False, and no path,
 * where it does not fit `n`: a path that was cut is another file's. */
bool stm_list_path(const char *card, int level, char *out, size_t n);

/* ---- the apps of the store ---------------------------------------------------- */

typedef enum { STM_TAB_GAMES, STM_TAB_APPS, STM_TAB_TOOLS, STM_TAB_INSTALLED, STM_TABS } stm_tab;

/* What an app is to the player, before anything is downloading */
typedef enum {
	STM_GET,       /* in the store, not on the card */
	STM_OPEN,      /* on the card, nothing waits for it */
	STM_UPDATE,    /* on the card, a newer version waits */
	STM_STOPPED,   /* on the card, and the catalog stopped it */
	STM_BROKEN,    /* on the card, and its files do not read */
} stm_kind;

typedef struct {
	const char *id;
	const appcat_app *rec;     /* the list's record; NULL where the list has none for it */
	const app_item *inst;      /* the app on the card; NULL when it is not installed */
	stm_kind kind;
	bool safe;                 /* STM_STOPPED: the list has a build that is not stopped */
	bool left;                 /* on the card, and the list no longer has it */
	bool from_card;            /* a pack that came over the cable (Developer Mode) */
} stm_app;

/* Every app the store knows of: the list's records in the list's order,
 * then the apps on the card that the list has no record of. Each tab is
 * indexes into `app`: Games, Apps and Tools hold the records of that kind
 * this handheld can run (appcat_fits: its level, its needs, a build the
 * catalog did not stop), in the list's order; Installed holds every app on
 * the card, in the shelf's order. The set owns its copy of the card's apps;
 * the list is the caller's and outlives the set. */
typedef struct {
	app_item *inst;
	int ninst;
	stm_app *app;
	int napp;
	int *tab[STM_TABS];
	int ntab[STM_TABS];
} stm_set;

/* `list` NULL or not `have`: the apps on the card alone, every other tab
 * empty. `has`: what this handheld has that an app may need ("stick").
 * `first`: allowed id=digest pairs, NULL only when unrestricted. */
bool stm_set_build(stm_set *s, const stm_list *list, const app_item *inst, int ninst, int level,
                   const char *const *has, int nhas, const char *first);
void stm_set_free(stm_set *s);
/* An app by its id, or -1 */
int stm_set_find(const stm_set *s, const char *id);

/* ---- what an app's one button says (11.104) ----------------------------------- */

typedef enum {
	STM_ACT_NONE,      /* no button: a stopped app with no safe version, a broken one */
	STM_ACT_GET, STM_ACT_UPDATE, STM_ACT_OPEN,
	STM_ACT_BUSY,      /* a download: the ring and its percent */
	STM_ACT_PAUSED,    /* a download that waits for the network */
	STM_ACT_CHECK,     /* the check after it */
	STM_ACT_INSTALL,   /* into place */
} stm_act;

/* How the last try ended, when it did not end well: said in full under the
 * page's top (11.104) */
typedef enum {
	STM_SAID_NONE, STM_SAID_SPACE, STM_SAID_REFUSED, STM_SAID_NEEDS_SYSTEM, STM_SAID_FAILED,
	STM_SAID_STOPPED,
} stm_said;

typedef struct {
	stm_act act;
	float frac;                /* BUSY and PAUSED: how far, 0 to 1 */
	int percent;
	unsigned long long done, total;
	stm_said said;
	unsigned long long need;   /* STM_SAID_SPACE: the free room it needs */
	bool asks;                 /* the try ended at what it asks for (status 6): `more` is what */
	unsigned more;
	bool installed_now;        /* the status says this app was installed or updated: done */
} stm_stage;

/* `st`: the status file as last read. `alive`: a copy of zystore runs now.
 * `waits`: the launcher holds this app's install to go on when the network
 * is back (stm_resume). A status about another app, or another command than
 * install and update, says nothing of this one. */
void stm_stage_of(const stm_app *a, const stm_status *st, bool alive, bool waits, stm_stage *out);

/* A row's word at its end in the store's list (11.103) */
typedef enum { STM_ROW_NONE, STM_ROW_TICK, STM_ROW_UPDATE, STM_ROW_STOPPED, STM_ROW_PERCENT } stm_row;
stm_row stm_row_of(const stm_app *a, const stm_stage *g, bool on_installed);

/* ---- what it asks for (11.104, 11.105) --------------------------------------------- */

#define STM_ASKS 5   /* rumble, the LEDs, the internet, the whole card, a card folder */

typedef struct {
	unsigned bit;              /* ZYAPP_RUMBLE, ZYAPP_LIGHTS, ZYAPP_INTERNET, ZYAPP_CARD or ZYAPP_FOLDER */
	const char *reason;        /* the maker's; "" for a card folder, which has none */
	const char *folder;        /* ZYAPP_FOLDER: its name */
	bool added;                /* the version that waits asks for it, and the one on the card does not */
} stm_ask;

/* What the app asks for, in that order: the list's record's where there is
 * one (what an install or an update would get), else the app on the card's.
 * How many. */
int stm_asks(const stm_app *a, stm_ask out[STM_ASKS]);
/* The same as bits, and of them the ones `only` names (0: all): the rows of
 * a question about what an update adds */
unsigned stm_ask_bits(const stm_ask *asks, int n);
int stm_asks_only(const stm_ask *asks, int n, unsigned only, stm_ask out[STM_ASKS]);

/* ---- a yes (11.105) ---------------------------------------------------------------- */

/* What a yes is given to, and nothing wider: the rows the player saw, of
 * the record they were made from. It is what zystore is given (--allow,
 * --build, --folder), what is kept with an install that waits for the
 * network, and what is compared with the list again before that install
 * goes on. */
typedef struct {
	unsigned words;                      /* the bits of the rows shown, exactly */
	long build;                          /* the record's build */
	char folder[ZYPACK_FOLDER_MAX + 1];  /* ...and its card folder's name, "" for none */
	char digest[65];                     /* the exact pack behind the question */
} stm_consent;

/* A question's row: one thing, with the maker's reason. Its own copy of
 * every word, as the whole question is: a question is on the screen while
 * frames go on, and the list it was made from may be read again under it.
 * The whole card's row stands for the app's card folder too (`folder` its
 * name, "" where it stands for none): see stm_question_of. */
typedef struct {
	unsigned bit;
	char folder[ZYPACK_FOLDER_MAX + 1];
	char reason[ZYPACK_TEXT(ZYPACK_REASON_CHARS)];
} stm_qrow;

typedef struct {
	char name[ZYPACK_TEXT(ZYPACK_NAME_CHARS)];
	char version[ZYPACK_VERSION_MAX + 1];    /* the record's */
	char had[ZYPACK_VERSION_MAX + 1];        /* the version on the card, "" for none */
	stm_qrow row[STM_ASKS];
	int n;
	bool card;                               /* The whole card is one of its rows: the question says what that means */
	stm_consent consent;                     /* what a yes to exactly these rows is */
} stm_question;

/* The one rule of both questions. The question about `a` from its record
 * as the list has it now: with `more` 0, Install App's, a row for each
 * thing the record asks for; else Update App's, of those rows the ones
 * `more` names (zystore's status 6). Its consent is the bits of the rows it
 * has, the record's build and its card folder.
 *
 * One thing has no row of its own: a card folder beside The whole card. The
 * folder is inside the card, so the question asks for the card once, and a
 * yes to that row is a yes to both (the app still finds its folder at
 * /media/<Folder>, which only the folder's own word gives it: src/zyapp.c).
 * The row keeps the folder's name, and the consent has both bits. Where the
 * whole card is not among the question's rows (an update that adds a folder
 * to an app that has the card already), the folder has its row as ever.
 *
 * False, and nothing to show or to grant, when the question cannot be made
 * from this record: the list has no record of the app, or the app came
 * over the cable; `build` (the status's; 0 for none said) is not the
 * record's; or the rows are not exactly `more` (the status names a thing
 * the record has no row for). The list in hand is then not the one zystore
 * answered from: it is read again before anyone is asked anything. */
bool stm_question_of(const stm_app *a, unsigned more, long build, stm_question *q);
/* The consent of a first ask that carries no word: an update's, which
 * names the record the page shows so that zystore's answer is about it */
void stm_consent_none(const appcat_app *rec, stm_consent *c);
/* Whether a consent given earlier still holds for the record as it is now:
 * the same build, the same card folder. NULL holds nothing. */
bool stm_consent_holds(const stm_consent *c, const appcat_app *rec);

/* ---- a download that stopped ---------------------------------------------------- */

/* An install or an update that ended with no network (status 8) goes on by
 * itself, as System Update's download does (src/sysupdate.h): as the
 * network comes back, and then after 2, 4, 8 ... up to 32 minutes while it
 * keeps stopping. Never over a phone's mobile data: there it waits for A.
 * It goes on with the consent it was started with only while that still
 * holds for the list's record (stm_consent_holds); a record that changed
 * meanwhile drops it, and the question is put again. */
typedef struct {
	bool net_was;
	unsigned tried_at;         /* 0 for not since the wait began */
	unsigned backoff;
} stm_resume;

/* True when it is time to start it again. `net`: a way out to the internet;
 * `metered`: a phone's. Asked only while something waits and no zystore
 * runs. */
bool stm_resume_due(stm_resume *r, bool net, bool metered, unsigned now_ms);

/* ---- updates by themselves ------------------------------------------------------ */

/* `zystore auto` is started by itself, never during a game: each time the
 * network comes, unless one was started in the last 5 minutes, and once a
 * day; and when the store was left with an update waiting. zystore itself
 * asks for the list once a day at most (STORE_DAY). */
typedef struct {
	bool net_was;
	long long refreshed;       /* last catalog response for this level, 0 for none */
	long long started;         /* unix seconds of the last start, 0 for never */
	long long reached;         /* ...of the last one that did not end with no network */
	bool due;                  /* the store was left with updates waiting */
} stm_auto;

bool stm_auto_due(stm_auto *a, bool net, bool metered, long long now_s);
/* How the last start ended: the start to keep for the launcher's next one. A
 * look with no network is no look of the day, however many follow each other. */
long long stm_auto_ended(stm_auto *a, bool offline);

/* A look for the list that ended with no network is made again when one
 * comes, and not before: the network it failed with is no reason to ask
 * again. `lease` is a number that changes each time a link's lease is
 * written, 0 for none (net_lease, src/main.c). It is part of the question because an
 * address is there before its name servers are: a look that starts between
 * the two has a network and finds no name, and the lease being whole is what
 * comes then. */
typedef struct {
	bool missed;               /* the last look ended with no network */
	bool down;                 /* ...and there was none since */
	unsigned long long lease;  /* the lease that look started with */
} stm_again;

void stm_again_start(stm_again *a, unsigned long long lease);
void stm_again_end(stm_again *a, bool offline);
/* True once for each network that came since: asked while no look runs */
bool stm_again_due(stm_again *a, bool net, unsigned long long lease);

#endif
