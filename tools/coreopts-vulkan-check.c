/* SPDX-License-Identifier: GPL-3.0-only */
/* Core Settings over a PSP game whose Vulkan start crashed (src/vkstart.h):
 * the page itself (src/coreopts_page.c), its keys and its Reset, with a real
 * settings store and a stand-in for the emulator that runs the game. No
 * window: nothing is drawn. */
#include <sqlite3.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../src/coreopts_page.c"
#include "../src/vkstart.h"

#define GAME "Tekken 6 (USA).iso"
#define OTHER "LocoRoco (USA).iso"
#define KEY "ppsspp_backend"

#define RATE "parallel-n64-framerate"
static bool n64;

static int g_fails;
static int g_backend_sent;
static char g_sent[256];   /* the last SETOPT */

/* What the page asks of the launcher */
const char *P_ROOT = "/nonexistent", *P_USERDATA = "/nonexistent";
const char *i18n_blob = "\0Now\0Next: %s";
static const uint32_t g_words[S_COUNT] = { [S_MEDIA_NOW] = 1, [S_MP4_NEXT] = 5 };
static const char *g_context;
const uint32_t *i18n_off = g_words;
bool plat_resident_ready(void) { return true; }
bool plat_resident_options(void (*fn)(const char *line, void *ctx), void *ctx, int ms)
{
	(void)ms;
	char line[256];

	if (n64) {
		fn("OPTION\tkey=" RATE "\tvalue=fullspeed\tdefault=original\tvalues=original|fullspeed\tdesc=Framerate (restart)", ctx);
		fn("OPTION\tkey=parallel-n64-pak1\tvalue=rumble\tdefault=memory\tvalues=memory|rumble\tdesc=Pak", ctx);
		return true;
	}
	snprintf(line, sizeof line, "OPTION\tkey=" KEY "\tvalue=vulkan\tdefault=auto%s%s"
	         "\tvalues=auto|opengl|vulkan|none\tdesc=Backend\tlabels=Automatic|OpenGL|Vulkan|None",
	         g_context ? "\tactive=" : "", g_context ? g_context : "");
	fn(line, ctx);
	fn("OPTION\tkey=ppsspp_fast_memory\tvalue=enabled\tdefault=enabled\tvalues=enabled|disabled\tdesc=Fast Memory", ctx);
	return true;
}
bool plat_resident_line(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(g_sent, sizeof g_sent, fmt, ap);
	if (strstr(g_sent, "key=" KEY "\t")) g_backend_sent++;
	va_end(ap);
	return true;
}
/* The RK3326 handhelds' default, under the player's row */
const char *plat_coreopt_default(const char *tag, const char *opt)
{
	if (!strcmp(tag, "N64") && !strcmp(opt, RATE)) return "fullspeed";
	return !strcmp(tag, "PSP") && !strcmp(opt, KEY) ? "vulkan" : NULL;
}
int plat_coreopt_count(const char *tag) { return !strcmp(tag, "PSP") || !strcmp(tag, "N64") ? 1 : 0; }
const char *plat_coreopt(const char *tag, int i)
{
	static char kv[160];
	char v[128];

	(void)i;
	if (!strcmp(tag, "N64")) {
		db_get_str(db_lib(), "coreopt.N64." RATE, v, sizeof v, "fullspeed");
		snprintf(kv, sizeof kv, RATE "=%s", v);
		return kv;
	}
	db_get_str(db_lib(), "coreopt.PSP." KEY, v, sizeof v, "vulkan");
	snprintf(kv, sizeof kv, KEY "=%s", v);
	return kv;
}
void plat_coreopts_invalidate(void) {}

/* And the rest of the page, which this check never comes to */
void plat_note_power_pressed(void) {}
int  core_offered_count(const system_cfg *s) { (void)s; return 0; }
bool core_offered_at(const system_cfg *s, int i, char *out, int cap)
{
	(void)s; (void)i; (void)out; (void)cap;
	return false;
}
void cq_text(cq_id q, char *out, size_t n, ...) { (void)q; if (n) out[0] = '\0'; }
bool confirm_ask(app *a, cq_id q, const char *text) { (void)a; (void)q; (void)text; return false; }
bool confirm_ask_over(app *a, cq_id q, const char *text, const menu_style *over, void *ctx)
{
	(void)a; (void)q; (void)text; (void)over; (void)ctx;
	return false;
}
menu_exit menu_run(app *a, const menu_style *st, menu_build_fn build, menu_key_fn on_key, void *ctx)
{
	(void)a; (void)st; (void)build; (void)on_key; (void)ctx;
	return (menu_exit){ 0 };
}
void menu_draw(app *a, const char *heading, const menu_row *rows, int n, int sel, int fixed_w, unsigned accent)
{
	(void)a; (void)heading; (void)rows; (void)n; (void)sel; (void)fixed_w; (void)accent;
}
void uisound_play(ds_sound s) { (void)s; }
void ui_scrim(SDL_Renderer *r, int game) { (void)r; (void)game; }
void paused_backdrop(app *a, SDL_Texture *bg, float k) { (void)a; (void)bg; (void)k; }
int  gm_width(app *a) { (void)a; return 0; }
const char MENU_TICK[] = "";
int  shot_pick_at = -1;
const menu_choice *menu_choice_at(const menu_choice *c, int n, int sel) { (void)c; (void)n; (void)sel; return NULL; }
mb_choice mk_menu_button(void) { return (mb_choice)0; }

static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) g_fails++;
}

static coreopts_ui g_ui;

/* The handheld's own database stops taking writes, and takes them again: a
 * trigger, as db.h gives no way to its handle */
static void stuck(bool on)
{
	sqlite3 *h = *(sqlite3 **)db_dev();   /* struct db's one member (src/db.c) */

	sqlite3_exec(h, on ? "CREATE TRIGGER stuck BEFORE DELETE ON settings BEGIN SELECT RAISE(ABORT, 'stuck'); END;"
	                   : "DROP TRIGGER stuck;", NULL, NULL, NULL);
}

/* The page opened over `file`, and what its first row says */
static const char *row(const char *file)
{
	menu_row rows[CODEFS_MAX + 4];

	coreopts_ui_finish(&g_ui);
	coreopts_ui_init(&g_ui, n64 ? "N64" : "PSP", n64 ? "parallel_n64" : "ppsspp", file);
	coreopts_ui_rows(&g_ui, rows, CODEFS_MAX + 4);
	return g_ui.cur[0];
}
static bool noted(const char *file) { return vkstart_failed("PSP", file, ZYPEROS_VERSION); }
static bool own_row(void) { return db_has(db_lib(), "coreopt.PSP." KEY); }

static void timing(void)
{
	const char *one = "US/A.z64", *two = "EU/A.z64";
	const char *shelf = "coreopt.N64." RATE;
	char v[40];
	system_cfg system = { .tag = "N64", .core = "parallel_n64" };
	static char picks[COREOPTS_PICKS][COREOPTS_KEY];

	n64 = true;
	db_set_str(db_lib(), "pak.N64.US/A.z64", "memory");
	ck(!strcmp(row(one), "fullspeed") && !g_ui.own, "N64 starts at the device default");
	{
		sqlite3 *h = *(sqlite3 **)db_lib();
		ck(sqlite3_exec(h, "CREATE TRIGGER noinsert BEFORE INSERT ON settings "
		                    "WHEN NEW.key LIKE 'n64timing.%' BEGIN SELECT RAISE(IGNORE); END;",
		                NULL, NULL, NULL) == SQLITE_OK, "ignore an N64 timing insert");
		g_sent[0] = 0;
		coreopts_ui_key(&g_ui, IN_LEFT, 0);
		ck(!strcmp(g_ui.cur[0], "fullspeed") && !g_ui.own && !g_sent[0],
		   "ignored insert keeps the inherited row and sends no live change");
		ck(!strcmp(row(one), "fullspeed") && !db_has(db_lib(), "n64timing.N64.US/A.z64"),
		   "ignored insert still inherits after reopening");
		ck(sqlite3_exec(h, "DROP TRIGGER noinsert", NULL, NULL, NULL) == SQLITE_OK, "allow timing inserts");
	}
	coreopts_ui_key(&g_ui, IN_LEFT, 0);
	ck(!strcmp(row(one), "original") && g_ui.own, "original remembered for this game");
	ck(!db_has(db_lib(), shelf) && !strcmp(row(two), "fullspeed"), "same basename, other folder keeps fullspeed");
	ck(coreopts_shelf_picks(&system, picks, COREOPTS_PICKS) == 1, "shelf can reset a game-only pick");
	ck(picks_for(&system, two, picks, COREOPTS_PICKS) == 0 &&
	   picks_for(&system, one, picks, COREOPTS_PICKS) == 1, "failed start asks only for the affected game");
	ck(!n64_framerate(db_lib(), "N64", "mupen64plus_next", one) &&
	   !n64_framerate(db_lib(), "SNES", "parallel_n64", one), "timing cannot reach another core or system");
	ck(!n64_framerate_put(db_lib(), one, "broken", "fullspeed") &&
	   !n64_framerate_put(db_lib(), "", "original", "fullspeed"), "reject a bad rate and a missing path");
	{
		sqlite3 *h = *(sqlite3 **)db_lib();
		sqlite3_exec(h, "CREATE TRIGGER no_rate BEFORE DELETE ON settings WHEN OLD.key LIKE 'n64timing.%' "
		                "BEGIN SELECT RAISE(ABORT, 'blocked'); END;", NULL, NULL, NULL);
		row(one);
		g_sent[0] = 0;
		coreopts_ui_key(&g_ui, IN_RIGHT, 0);
		ck(!strcmp(g_ui.cur[0], "original") && !g_sent[0], "failed write restores the row without a live change");
		coreopts_ui_reset(&g_ui);
		ck(!strcmp(g_ui.cur[0], "original") && g_ui.own, "failed reset shows the retained game setting");
		sqlite3_exec(h, "DROP TRIGGER no_rate;", NULL, NULL, NULL);
		ck(sqlite3_exec(h, "CREATE TRIGGER nodel BEFORE DELETE ON settings "
		                    "WHEN OLD.key LIKE 'n64timing.%' BEGIN SELECT RAISE(IGNORE); END;",
		                NULL, NULL, NULL) == SQLITE_OK, "ignore an N64 timing deletion");
		g_sent[0] = 0;
		coreopts_ui_key(&g_ui, IN_RIGHT, 0);
		ck(!strcmp(g_ui.cur[0], "original") && g_ui.own && !g_sent[0],
		   "ignored deletion keeps this game's timing and sends no live change");
		ck(!strcmp(row(one), "original") && !strcmp(row(two), "fullspeed"),
		   "ignored deletion leaves both games unchanged after reopening");
		ck(db_get_str(db_lib(), "pak.N64.US/A.z64", v, sizeof v, NULL) && !strcmp(v, "memory"),
		   "neither ignored write changes the Controller Pak");
		ck(sqlite3_exec(h, "DROP TRIGGER nodel", NULL, NULL, NULL) == SQLITE_OK, "allow timing deletions");
	}
	row(one);
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(!strcmp(row(one), "fullspeed") && !g_ui.own, "back to the inherited value drops the game pick");

	db_set_str(db_lib(), shelf, "original");
	ck(!strcmp(row(one), "original"), "old system choice still applies");
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(!strcmp(row(one), "fullspeed") && !strcmp(row(two), "original"), "one game can choose fullspeed over original");
	ck(db_get_str(db_lib(), shelf, v, sizeof v, NULL) && !strcmp(v, "original"), "old system choice survives");
	ck(picks_for(&system, one, picks, COREOPTS_PICKS) == 1, "one effective rate even with an inherited pick");
	coreopts_start_kept(db_lib(), "N64", "parallel_n64", one, picks, 1);
	ck(!coreopts_start_asks(db_lib(), "N64", "parallel_n64", one, picks, 1) &&
	   coreopts_start_asks(db_lib(), "N64", "parallel_n64", two, picks, 1),
	   "failed start remembers the effective timing, not the shelf value");
	ck(coreopts_ui_reset(&g_ui) > 0 && !strcmp(row(one), "fullspeed") && !strcmp(row(two), "fullspeed") &&
	   !g_ui.own, "Reset Core Settings restores the whole shelf");
	row(one);
	coreopts_ui_key(&g_ui, IN_LEFT, 0);
	row(two);
	coreopts_ui_key(&g_ui, IN_LEFT, 0);
	ck(coreopts_shelf_picks(&system, picks, COREOPTS_PICKS) == 1 && forget(&system, picks, 1) == 2 &&
	   !n64_framerate_any(db_lib()), "shelf reset clears both games");
	ck(db_get_str(db_lib(), "pak.N64.US/A.z64", v, sizeof v, NULL) && !strcmp(v, "memory"), "Controller Pak untouched");
}

static bool says(const char *label, const char *value)
{
	menu_row rows[4];

	return coreopts_ui_rows(&g_ui, rows, 4) > 0 &&
	       !strcmp(rows[0].label, label) && !strcmp(rows[0].value, value);
}

/* Refuse just this option in the library, separately from the handheld's
 * crash note. All other rows still take writes. */
static void deny(const char *op)
{
	sqlite3 *h = *(sqlite3 **)db_lib();
	char sql[256];

	if (op)
		snprintf(sql, sizeof sql, "CREATE TRIGGER denied BEFORE %s ON settings "
		         "WHEN %s.key='coreopt.PSP." KEY "' BEGIN SELECT RAISE(ABORT,'blocked'); END;",
		         op, !strcmp(op, "INSERT") ? "NEW" : "OLD");
	else
		snprintf(sql, sizeof sql, "DROP TRIGGER denied");
	ck(sqlite3_exec(h, sql, NULL, NULL, NULL) == SQLITE_OK, op ? "refuse the library write" : "allow writes again");
	g_backend_sent = 0;
	g_sent[0] = 0;
}

static int refuse_commit(void *unused)
{
	(void)unused;
	return 1;
}

static void rejected(void)
{
	g_context = "vulkan";
	row(GAME);
	deny("INSERT");
	coreopts_ui_key(&g_ui, IN_LEFT, 0);
	ck(says("Backend", "Vulkan") && !own_row() && !g_ui.own && !g_backend_sent && !g_ui.sent,
	   "blocked insert: the active default stays, nothing sent");
	row(GAME);
	ck(says("Backend", "Vulkan") && !g_ui.own, "reopen after the blocked insert");
	deny(NULL);
	coreopts_ui_key(&g_ui, IN_LEFT, 0);
	ck(own_row() && g_backend_sent == 1 && says("Backend (Now Vulkan)", "Next: OpenGL"),
	   "the next successful choice is saved and sent once");

	g_context = "opengl";
	row(GAME);
	deny("DELETE");
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(says("Backend", "OpenGL") && g_ui.own && own_row() && !g_backend_sent && !g_ui.sent,
	   "blocked delete: keep OpenGL, nothing sent");
	ck(!strcmp(row(GAME), "opengl"), "reopen after the blocked delete");
	ck(coreopts_ui_reset(&g_ui) == 0 && says("Backend", "OpenGL") && !g_backend_sent && g_ui.own,
	   "blocked reset: keep OpenGL and Reset live, nothing sent");
	ck(!strcmp(row(GAME), "opengl"), "reopen after the blocked reset");
	g_context = "vulkan";
	row(GAME);
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(says("Backend (Now Vulkan)", "Next: OpenGL") && g_ui.choice[0].cur == 1 && !g_backend_sent,
	   "a rejected change keeps the saved choice separate from the active context");
	g_context = "opengl";

	vkstart_note("PSP", GAME, ZYPEROS_VERSION);
	row(GAME);
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(noted(GAME) && noted(OTHER) && !g_backend_sent && says("Backend", "OpenGL"),
	   "a failed library choice keeps both crash notes");
	ck(db_set_str(db_lib(), "coreopt.PSP.ppsspp_fast_memory", "disabled"), "a second saved option");
	row(GAME);
	ck(coreopts_ui_reset(&g_ui) == 1 && !g_backend_sent && noted(GAME) && noted(OTHER) &&
	   says("Backend", "OpenGL") && g_ui.own && !db_has(db_lib(), "coreopt.PSP.ppsspp_fast_memory") &&
	   strstr(g_sent, "key=ppsspp_fast_memory\tvalue=enabled"),
	   "a partial reset sends only the option that the store accepted");
	deny(NULL);
	stuck(true);
	row(GAME);
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(noted(GAME) && own_row() && !g_backend_sent && says("Backend", "OpenGL"),
	   "a refused device write also keeps the library override");
	ck(coreopts_ui_reset(&g_ui) == 0 && noted(GAME) && own_row() && !g_backend_sent && says("Backend", "OpenGL"),
	   "Reset with a refused device write keeps the library override");
	stuck(false);
	{
		sqlite3 *dev = *(sqlite3 **)db_dev();

		ck(sqlite3_exec(dev, "CREATE TRIGGER skipped BEFORE DELETE ON settings "
		                "BEGIN SELECT RAISE(IGNORE); END;", NULL, NULL, NULL) == SQLITE_OK,
		   "leave the note in place without an SQL error");
		coreopts_ui_key(&g_ui, IN_RIGHT, 0);
		ck(noted(GAME) && own_row() && !g_backend_sent && says("Backend", "OpenGL"),
		   "a note still present also refuses the change");
		ck(sqlite3_exec(dev, "DROP TRIGGER skipped", NULL, NULL, NULL) == SQLITE_OK, "release the note");
	}
	sqlite3_commit_hook(*(sqlite3 **)db_lib(), refuse_commit, NULL);
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	sqlite3_commit_hook(*(sqlite3 **)db_lib(), NULL, NULL);
	ck(noted(GAME) && own_row() && !g_backend_sent && says("Backend", "OpenGL"),
	   "a refused library commit keeps the note and override");
	ck(coreopts_ui_reset(&g_ui) == 1 && !own_row() && !noted(GAME) && noted(OTHER) &&
	   g_backend_sent == 1 && says("Backend (Now OpenGL)", "Next: Vulkan") && !g_ui.own,
	   "a successful reset clears this game's note, then shows and sends the saved selection");
}

int main(void)
{
	if (!db_init(":memory:", ":memory:", NULL)) { printf("no store\n"); return 1; }

	ck(!strcmp(row(GAME), "vulkan") && !g_ui.own, "a game that never crashed: Vulkan, nothing to reset");
	vkstart_note("PSP", GAME, ZYPEROS_VERSION);
	vkstart_note("PSP", OTHER, ZYPEROS_VERSION);
	ck(!strcmp(row(GAME), "opengl"), "its Vulkan start crashed: the row says OpenGL");
	ck(g_ui.own, "and Reset Core Settings is live");
	ck(!strcmp(row("Third.iso"), "vulkan") && !g_ui.own, "a game with no note: Vulkan, nothing to reset");

	row(GAME);
	coreopts_ui_key(&g_ui, IN_RIGHT, 1);
	ck(noted(GAME), "another option changed: the note stays");
	coreopts_ui_key(&g_ui, IN_LEFT, 1);

	row(GAME);
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(!strcmp(g_ui.cur[0], "vulkan") && !noted(GAME), "one press to Vulkan: the note is gone");
	ck(noted(OTHER), "another game's stays");
	ck(!own_row(), "and no choice is kept for every PSP game, as Vulkan is the default");
	ck(!strcmp(row(GAME), "vulkan"), "the page opened again says Vulkan");

	vkstart_note("PSP", GAME, ZYPEROS_VERSION);
	ck(!strcmp(row(GAME), "opengl") && noted(GAME), "it crashes again: OpenGL again");
	coreopts_ui_reset(&g_ui);
	ck(!noted(GAME) && noted(OTHER) && !strcmp(g_ui.cur[0], "vulkan") && !g_ui.own,
	   "Reset Core Settings: this game's note is gone, another's stays, the row says Vulkan");

	/* A store that takes no write */
	vkstart_note("PSP", GAME, ZYPEROS_VERSION);
	row(GAME);
	stuck(true);
	g_sent[0] = '\0';
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(!strcmp(g_ui.cur[0], "opengl") && noted(GAME) && !g_sent[0],
	   "a write that fails: the note stays, the row still says OpenGL, nothing is sent");
	coreopts_ui_reset(&g_ui);
	ck(!strcmp(g_ui.cur[0], "opengl") && noted(GAME) && g_ui.own, "the same for Reset");
	stuck(false);

	/* OpenGL chosen by hand is every PSP game's, as before */
	vkstart_picked("PSP", GAME, KEY, "vulkan");
	row(GAME);
	coreopts_ui_key(&g_ui, IN_LEFT, 0);
	ck(own_row() && !strcmp(row("Third.iso"), "opengl"), "OpenGL chosen by hand: for every PSP game");
	ck(says("Backend", "OpenGL"), "an older resident gives the plain row");
	g_context = "vulkan";
	row(GAME);
	ck(says("Backend (Now Vulkan)", "Next: OpenGL"), "the pick did not replace the running Vulkan context");
	ck(g_ui.choice[0].cur == 1 && !strcmp(g_ui.choice[0].labels[1], "OpenGL"),
	   "the choice list still uses the core's label and index");
	coreopts_ui_key(&g_ui, IN_RIGHT, 0);
	ck(says("Backend", "Vulkan") && !own_row(), "the active choice needs no note");
	g_context = "opengl";
	row(GAME);
	ck(says("Backend (Now OpenGL)", "Next: Vulkan") && !g_ui.own,
	   "a clean fallback shows OpenGL and keeps the Vulkan preference");
	vkstart_note("PSP", GAME, ZYPEROS_VERSION);
	row(GAME);
	ck(says("Backend", "OpenGL"), "a stored crash also selects OpenGL on the next start");
	coreopts_ui_reset(&g_ui);
	ck(says("Backend (Now OpenGL)", "Next: Vulkan") && !noted(GAME) && noted(OTHER),
	   "Reset clears this game's note without changing its context");
	g_context = "unknown";
	row(GAME);
	ck(says("Backend", "Vulkan"), "a name outside the core's choices is not shown");
	rejected();
	timing();
	coreopts_ui_finish(&g_ui);
	return g_fails ? 1 : 0;
}
