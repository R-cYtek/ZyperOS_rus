/* SPDX-License-Identifier: GPL-3.0-only */
/* See src/coreopts_page.h. */
#include "coreopts_page.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "confirmq.h"
#include "coreopts.h"
#include "db.h"
#include "i18n.h"
#include "inmodel.h"
#include "ingame_screen.h"
#include "menubutton.h"
#include "menu_panel.h"
#include "menu_pick.h"
#include "menukeys_screen.h"
#include "panel.h"
#include "platform.h"
#include "shots.h"
#include "ui.h"
#include "uisound.h"
#include "vkstart.h"

static void on_option_line(const char *line, void *ctx)
{
	codefs_line(ctx, line);
}

static bool game_rate(const coreopts_ui *ui, const char *key)
{
	return !strcmp(ui->tag, "N64") && !strcmp(ui->core, "parallel_n64") &&
	       !strcmp(key, N64_FRAMERATE) && ui->file[0];
}

/* Last SETOPT wins. A game can also inherit an older shelf-wide pick. */
static const char *inherited(const coreopts_ui *ui, const codef *o)
{
	const char *pick = o->value[0] && !game_rate(ui, o->key) ? o->value :
	                   o->deflt[0] ? o->deflt : (o->nvals ? o->vals[0] : "");
	size_t len = strlen(o->key);
	int k, n = plat_coreopt_count(ui->tag);

	for (k = 0; k < n; k++) {
		const char *kv = plat_coreopt(ui->tag, k);

		if (kv && !strncmp(kv, o->key, len) && kv[len] == '=') pick = kv + len + 1;
	}
	return pick;
}

static void load_current(coreopts_ui *ui)
{
	int i;

	for (i = 0; i < ui->defs.n; i++) {
		codef *o = &ui->defs.opt[i];
		const char *pick = inherited(ui, o);

		if (game_rate(ui, o->key)) {
			const char *rate = n64_framerate(db_lib(), ui->tag, ui->core, ui->file);
			if (rate) pick = rate;
		}
		/* What the game draws with, where that is not what it was sent */
		pick = vkstart_shown(ui->tag, ui->file, ZYPEROS_VERSION, o->key, pick);
		snprintf(ui->cur[i], sizeof ui->cur[i], "%s", pick);
		if (codef_value_index(o, ui->cur[i]) < 0 && o->nvals > 0)
			snprintf(ui->cur[i], sizeof ui->cur[i], "%s", o->vals[0]);
	}
}

/* The core's options by key, for the library's rows of them */
static int opt_keys(const coreopts_ui *ui, const char **keys)
{
	int i;

	for (i = 0; i < ui->defs.n; i++) keys[i] = ui->defs.opt[i].key;
	return ui->defs.n;
}

/* What the game gets with no row of the player's (keep's rule): ZyperOS's
 * default where it gives one the core offers, else the core's own */
static const char *no_row(const coreopts_ui *ui, const codef *o)
{
	const char *zy = plat_coreopt_default(ui->tag, o->key);

	if (zy && codef_value_index(o, zy) >= 0) return zy;
	return o->deflt[0] ? o->deflt : (o->nvals > 0 ? o->vals[0] : "");
}

/* Whether some option has a row of the player's for this system: Reset
 * Core Settings is live while one has, as Reset Buttons is while the
 * buttons shown differ from their default (11.28). A Vulkan crash kept for
 * the running game counts, where a reset would let it go. */
static void find_own(coreopts_ui *ui)
{
	const char *keys[CODEFS_MAX];
	int i, n = opt_keys(ui, keys);

	ui->own = !ui->empty && coreopts_own(db_lib(), ui->tag, keys, n) > 0;
	for (i = 0; !ui->own && i < ui->defs.n; i++) {
		const char *to = no_row(ui, &ui->defs.opt[i]);

		ui->own = strcmp(vkstart_shown(ui->tag, ui->file, ZYPEROS_VERSION, keys[i], to), to) != 0;
	}
}

/* Live OPTIONS from the resident only. No userdata cache: Core Settings is
 * in-game, and without a running core there is nothing to show. */
static void gather(coreopts_ui *ui)
{
	char path[512];
	char allow[CODEFS_ALLOW_MAX][CODEFS_KEY_MAX];
	int n_allow;

	codefs_clear(&ui->defs);
	ui->empty = false;

	if (plat_resident_ready())
		plat_resident_options(on_option_line, &ui->defs, 400);
	/* Every option the core declared, before the page's list cuts it to
	 * coreopts-show.cfg's: which of the system's picks are this core's, for
	 * the system's menu and a start that fails, when it does not run
	 * (coreopts_core_picks) */
	if (ui->defs.n > 0) {
		const char *keys[CODEFS_MAX];

		coreopts_keys_note(db_lib(), ui->core, keys, opt_keys(ui, keys));
	}

	snprintf(path, sizeof path, "%s/coreopts-show.cfg", P_ROOT);
	n_allow = codefs_load_allow(path, ui->core, allow, CODEFS_ALLOW_MAX);
	codefs_filter(&ui->defs, allow, n_allow);
	if (ui->defs.n == 0) ui->empty = true;
	else load_current(ui);
	find_own(ui);
}

/* A core that hides some of its options (codefs_hides) hides or shows them as
 * others change: PPSSPP's Pro Ad Hoc server address has its rows only while
 * the server is one the player types. So the list is asked for again after a
 * change, before the rows are next built, and not between the steps of a pick
 * from a list, which are sent to one row by its place. The cursor stays on
 * its option (row_id). */
static void follow_core(coreopts_ui *ui)
{
	codefs *now;

	if (!ui->sent) return;
	ui->sent = false;
	if (!codefs_hides(&ui->defs)) return;
	now = calloc(1, sizeof *now);
	if (!now) return;
	plat_resident_options(on_option_line, now, 400);
	codefs_follow(&ui->defs, now);
	codefs_clear(now);
	free(now);
}

/* A pick that restores Vulkan can change two stores. Stage the library
 * change first, so a refused write keeps the game's crash note, and a
 * refused removal of that note leaves the shelf's choice alone. */
static bool store_pick(const coreopts_ui *ui, const codef *o, const char *to, bool drop)
{
	char key[160], value[CODEFS_VAL_MAX];
	db *lib = db_lib();
	const bool noted = strcmp(vkstart_shown(ui->tag, ui->file, ZYPEROS_VERSION, o->key, to), to) != 0;
	bool ok;

	codef_db_key(ui->tag, o->key, key, sizeof key);
	if (noted && !db_begin(lib)) return false;
	ok = drop ? db_del(lib, key) && !db_has(lib, key)
	          : db_set_str(lib, key, to) && db_get_str(lib, key, value, sizeof value, NULL) && !strcmp(value, to);
	if (!noted) return ok;
	if (ok && vkstart_picked(ui->tag, ui->file, o->key, to) &&
	    !vkstart_failed(ui->tag, ui->file, ZYPEROS_VERSION)) {
		if (db_commit(lib)) return true;
		/* The library refused the commit after the handheld took its
		 * change. Put the recovery record back for this version. */
		vkstart_note(ui->tag, ui->file, ZYPEROS_VERSION);
		if (!vkstart_failed(ui->tag, ui->file, ZYPEROS_VERSION))
			fprintf(stderr, "coreopts: could not restore the Vulkan crash note\n");
	}
	if (!db_rollback(lib)) fprintf(stderr, "coreopts: could not roll back %s\n", o->key);
	return false;
}

static void keep(coreopts_ui *ui, int i, const char *to)
{
	codef *o;
	const char *deflt;

	if (i < 0 || i >= ui->defs.n) return;
	o = &ui->defs.opt[i];
	if (game_rate(ui, o->key)) {
		/* ParallelN64 reads the row only at startup. Do not send a live
		 * SETOPT: the option in the running core keeps its actual value. */
		if (!n64_framerate_put(db_lib(), ui->file, to, inherited(ui, o))) {
			fprintf(stderr, "coreopts: could not keep this game's N64 framerate\n");
		} else snprintf(ui->cur[i], sizeof ui->cur[i], "%s", to);
		find_own(ui);
		return;
	}
	/* A pick of the value the game gets with no row drops the key, so
	 * a later device default can still apply. The core's default counts
	 * only where ZyperOS gives none. */
	deflt = o->deflt[0] ? o->deflt : (o->nvals > 0 ? o->vals[0] : "");
	if (!store_pick(ui, o, to, coreopt_at_default(plat_coreopt_default(ui->tag, o->key), deflt, to))) {
		fprintf(stderr, "coreopts: %s not kept, the settings could not be written\n", o->key);
		return;
	}
	snprintf(ui->cur[i], sizeof ui->cur[i], "%s", to);
	plat_coreopts_invalidate();
	plat_resident_line("SETOPT\tkey=%s\tvalue=%s", o->key, ui->cur[i]);
	ui->sent = true;
	find_own(ui);
}

void coreopts_ui_init(coreopts_ui *ui, const char *tag, const char *core, const char *file)
{
	memset(ui, 0, sizeof *ui);
	snprintf(ui->tag, sizeof ui->tag, "%s", tag ? tag : "");
	snprintf(ui->core, sizeof ui->core, "%s", core ? core : "");
	snprintf(ui->file, sizeof ui->file, "%s", file ? file : "");
	gather(ui);
}

void coreopts_ui_finish(coreopts_ui *ui)
{
	if (ui) codefs_clear(&ui->defs);
}

int coreopts_ui_count(const coreopts_ui *ui)
{
	if (!ui || ui->empty) return 0;
	return ui->nopt;
}

/* The stick's press that is the player's MENU Button, by its word, or NULL.
 * Diatom keeps it from the game (RUN menu=), so buttons together with it
 * among them never reach the core. SELECT held is another matter: a press of
 * it with other buttons is the game's. */
static const char *taken_button(void)
{
	const mb_choice c = mk_menu_button();

	return c == MB_R3 || c == MB_L3 ? mb_word(c) : NULL;
}

/* Option `i`'s row and list where some of its choices are buttons together
 * with the MENU Button among them (the PlayStation's switch to analog on
 * L3 + R3, R3 the MENU Button): each such choice says so in its own words,
 * on the row and in the list, where the ones that work stand beside it.
 * Nothing is changed for the player. False for an option with none. */
static bool say_taken(coreopts_ui *ui, int i, int cur, menu_row *row)
{
	const char *word = taken_button(), *name;
	const codef *o = &ui->defs.opt[i];
	int k;
	bool any = false;

	if (!word) return false;
	name = in_info_of(mb_stand_in(mk_menu_button()))->name;
	for (k = 0; k < o->nvals && k < CODEFS_VALUES_MAX; k++) {
		if (!codef_combo_has(o->vals[k], word)) continue;
		snprintf(ui->taken[k], sizeof ui->taken[k], T(S_SYSMENU_CORE_OPT_MENU_HAS), codef_label(o, k), name);
		ui->labels[i][k] = ui->taken[k];
		any = true;
	}
	if (codef_combo_has(ui->cur[i], word)) row->value = ui->labels[i][cur];
	return any;
}

int coreopts_ui_rows(coreopts_ui *ui, menu_row *rows, int max)
{
	bool said = false;
	int n = 0;

	ui->nopt = codefs_rows(&ui->defs, ui->opt);
	memset(ui->sound, 0, sizeof ui->sound);
	memset(ui->choice, 0, sizeof ui->choice);

	if (ui->empty || ui->nopt == 0) {
		ui->row_id[0] = CODEFS_MAX;
		if (max > 0) rows[n++] = MENU_NOTE(T(S_SYSMENU_CORE_SETTINGS_EMPTY));
		return n;
	}

	/* Options, then Reset Core Settings: no rule/note footer. The row's
	 * label is already the option's words; a pinned caption that repeated
	 * them said nothing. */
	while (n < ui->nopt && n < max) {
		const int i = ui->opt[n];
		codef *o = &ui->defs.opt[i];
		int v, k;

		v = codef_value_index(o, ui->cur[i]);
		if (v < 0) v = 0;
		/* The core's words for the value where it has some (FBNeo's
		 * "AES Japan (Japanese)", not AES_JAP); what is kept and sent
		 * stays the value */
		rows[n] = (menu_row){ o->desc[0] ? o->desc : o->key,
		                      o->nvals ? codef_label(o, v) : ui->cur[i], true };
		if (game_rate(ui, o->key)) {
			snprintf(ui->rate_label, sizeof ui->rate_label, "%s · %s", T(S_GAMEMENU_THIS_GAME), rows[n].label);
			rows[n].label = ui->rate_label;
		}
		if (o->active[0] && !strcmp(o->key, "ppsspp_backend")) {
			const int active = codef_value_index(o, o->active);

			/* Keep the cursor, choices and saved value on the next
			 * start's pick. Only the row describes the running game. */
			if (active >= 0 && active != v) {
				snprintf(ui->backend, sizeof ui->backend, "%s (%s %s)",
				         rows[n].label, T(S_MEDIA_NOW), codef_label(o, active));
				snprintf(ui->next, sizeof ui->next, T(S_MP4_NEXT), rows[n].value);
				rows[n].label = ui->backend;
				rows[n].value = ui->next;
			}
		}
		ui->sound[n] = MENU_SND_RING;
		ui->row_id[n] = (unsigned char)i;
		for (k = 0; k < o->nvals && k < CODEFS_VALUES_MAX; k++)
			ui->labels[i][k] = codef_label(o, k);
		ui->choice[n] = (menu_choice){
			.n = (unsigned char)(o->nvals > 255 ? 255 : o->nvals),
			.cur = (unsigned char)v,
			.labels = ui->labels[i],
		};
		if (!said) said = say_taken(ui, i, v, &rows[n]);
		n++;
	}
	/* Last, as Cheats' Turn All Off is: live while some option has a pick
	 * of the player's, quiet otherwise, as Reset Buttons is; no value and
	 * no choices, so A is the page's, which asks first (11.65) */
	if (n < max) {
		ui->row_id[n] = CODEFS_MAX;
		rows[n++] = (menu_row){ T(S_SYSMENU_CORE_SETTINGS_RESET), NULL, ui->own };
	}
	return n;
}

bool coreopts_ui_key(coreopts_ui *ui, in_button key, int sel)
{
	int d = 0;

	if (ui->empty) return false;
	if (sel < 0 || sel >= ui->nopt) return false;
	/* A is the runner's (menu_choice): two values flip, more open a list,
	 * each applied as Left/Right here. */
	if (key == IN_LEFT) d = -1;
	else if (key == IN_RIGHT) d = 1;
	else return false;

	{
		const int i = ui->opt[sel];
		codef *o = &ui->defs.opt[i];
		int cur = codef_value_index(o, ui->cur[i]);
		int to = codef_value_step(o, cur < 0 ? 0 : cur, d);

		if (o->nvals <= 0) return true;
		keep(ui, i, o->vals[to]);
	}
	return true;
}

bool coreopts_ui_is_reset(const coreopts_ui *ui, int sel)
{
	return ui && !ui->empty && ui->nopt > 0 && sel == ui->nopt;
}

int coreopts_ui_reset(coreopts_ui *ui)
{
	int i, gone = 0;

	if (!ui || ui->empty) return 0;
	for (i = 0; i < ui->defs.n; i++) {
		codef *o = &ui->defs.opt[i];
		const char *key = o->key;
		const char *to = no_row(ui, o);
		const bool had = coreopts_own(db_lib(), ui->tag, &key, 1) > 0;

		if (game_rate(ui, key)) {
			gone += coreopts_reset(db_lib(), ui->tag, &key, 1);
			continue;
		}
		/* A refused row stays selected and available to reset. Other
		 * options can still go back to their defaults. */
		if (!had && (!to[0] || !strcmp(ui->cur[i], to))) continue;
		if (!store_pick(ui, o, to, true)) {
			fprintf(stderr, "coreopts: could not reset %s\n", key);
			continue;
		}
		if (had) gone++;
		if (!to[0]) continue;
		plat_resident_line("SETOPT\tkey=%s\tvalue=%s", key, to);
		ui->sent = true;
		fprintf(stderr, "coreopts: %s back to %s\n", key, to);
		snprintf(ui->cur[i], sizeof ui->cur[i], "%s", to);
	}
	plat_coreopts_invalidate();
	/* A startup-only option has no live SETOPT. Re-read what the store
	 * actually kept, including on a failed delete. */
	for (i = 0; i < ui->defs.n; i++) {
		const codef *o = &ui->defs.opt[i];
		if (game_rate(ui, o->key)) {
			const char *rate = n64_framerate(db_lib(), ui->tag, ui->core, ui->file);
			snprintf(ui->cur[i], sizeof ui->cur[i], "%s", rate ? rate : inherited(ui, o));
		}
	}
	find_own(ui);
	fprintf(stderr, "coreopts: Reset Core Settings, %d rows of %s forgotten\n", gone, ui->tag);
	return gone;
}

typedef struct {
	coreopts_ui       ui;
	SDL_Texture      *bg;
	const char       *name;   /* the system's, for the question */
	const menu_style *st;
	bool              quit;
} cop_page;

static int cop_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	cop_page *pg = ctx;

	*heading = T(S_SYSMENU_CORE_SETTINGS);
	follow_core(&pg->ui);
	return coreopts_ui_rows(&pg->ui, rows, max);
}

static menu_result cop_key(app *a, void *ctx, in_button key, int sel)
{
	cop_page *pg = ctx;

	/* X is Quit here too, as from any row of the in-game menu this page
	 * opened from (DESIGN.md 11.28, gm_x_row): heard as A is, and done by
	 * the menu's own Quit once the page has closed */
	if (key == IN_X) {
		uisound_play(DS_SOUND_ACCEPT);
		pg->quit = true;
		return MENU_DONE;
	}
	/* Reset Core Settings asks first, on Cancel, as Reset Buttons does
	 * (11.3's question): every game of the system loses its picks */
	if (key == IN_ACCEPT && coreopts_ui_is_reset(&pg->ui, sel)) {
		char q[512];

		if (!pg->ui.own) return MENU_STAY;
		cq_text(CQ_COREOPTS_RESET, q, sizeof q, pg->name);
		if (confirm_ask_over(a, CQ_COREOPTS_RESET, q, pg->st, pg)) coreopts_ui_reset(&pg->ui);
		return MENU_STAY;
	}
	coreopts_ui_key(&pg->ui, key, sel);
	return MENU_STAY;
}

static void cop_backdrop(app *a, void *ctx, float k)
{
	cop_page *pg = ctx;

	if (pg->bg) paused_backdrop(a, pg->bg, k);
}

static menu_result cop_power(app *a, void *ctx)
{
	(void)a; (void)ctx;
	plat_note_power_pressed();
	plat_resident_line("STOP");
	return MENU_DONE;
}

bool coreopts_page(app *a, const system_cfg *s, const char *file, SDL_Texture *bg)
{
	/* On the heap: with libretro's 128 values an option (CODEFS_VALUES_MAX)
	 * the page's state is about 1 MB */
	cop_page *pg = calloc(1, sizeof *pg);
	menu_style st;
	bool quit;

	if (!pg) return false;
	coreopts_ui_init(&pg->ui, s->tag, s->core, file);
	pg->bg = bg;
	pg->name = s->name;
	pg->st = &st;

	memset(&st, 0, sizeof st);
	st.fixed_w = gm_width(a);
	st.follow_tint = true;
	st.sound = pg->ui.sound;
	st.choices = pg->ui.choice;
	st.sel_out = &pg->ui.sel;
	st.ids = pg->ui.row_id;
	st.backdrop = cop_backdrop;
	st.on_power = cop_power;
	menu_run(a, &st, cop_build, cop_key, pg);
	coreopts_ui_finish(&pg->ui);
	quit = pg->quit;
	free(pg);
	if (quit) fprintf(stderr, "coreopts: X on the page, Quit\n");
	return quit;
}

/* ---- with no game running (DESIGN.md 11.65) ---------------------------- */

static int picks_for(const system_cfg *s, const char *file, char (*picks)[COREOPTS_KEY], int max)
{
	char others[8][CFG_STR], alt[CFG_STR];
	const char *op[8];
	int i, k = 0, n;

	if (!s || !s->core[0] || !strncmp(s->core, "run:", 4)) return 0;
	/* The shelf's other cores with options: its Core row's other choices,
	 * a program of its own ("run:") not among them */
	n = core_offered_count(s);
	for (i = 0; i < n && k < 8; i++)
		if (core_offered_at(s, i, alt, sizeof alt) && strcmp(alt, s->core) && strncmp(alt, "run:", 4)) {
			snprintf(others[k], sizeof others[k], "%s", alt);
			op[k] = others[k];
			k++;
		}
	n = coreopts_core_picks(db_lib(), s->tag, s->core, op, k, picks, max);
	/* The shelf resets every game's settings. A failed start only asks
	 * about a game-specific pick when that game actually used it. */
	if (n < max && !strcmp(s->tag, "N64") && !strcmp(s->core, "parallel_n64") &&
	    (file ? n64_framerate(db_lib(), s->tag, s->core, file) != NULL : n64_framerate_any(db_lib()))) {
		for (i = 0; i < n; i++) if (!strcmp(picks[i], N64_FRAMERATE)) return n;
		snprintf(picks[n++], COREOPTS_KEY, "%s", N64_FRAMERATE);
	}
	return n;
}

int coreopts_shelf_picks(const system_cfg *s, char (*picks)[COREOPTS_KEY], int max)
{
	return picks_for(s, NULL, picks, max);
}

/* The picks forgotten, so each option goes back to what the game gets with
 * no row, as coreopts_ui_reset does with no core to send them to: its next
 * game is sent the defaults */
static int forget(const system_cfg *s, char (*picks)[COREOPTS_KEY], int n)
{
	const char *keys[COREOPTS_PICKS];
	int i, gone;

	for (i = 0; i < n && i < COREOPTS_PICKS; i++) keys[i] = picks[i];
	gone = coreopts_reset(db_lib(), s->tag, keys, i);
	plat_coreopts_invalidate();
	fprintf(stderr, "coreopts: Reset Core Settings with no game, %d rows of %s (%s) forgotten\n",
	        gone, s->tag, s->core);
	return gone;
}

bool coreopts_shelf_reset(app *a, const system_cfg *s)
{
	static char picks[COREOPTS_PICKS][COREOPTS_KEY];
	char q[512];
	int n = coreopts_shelf_picks(s, picks, COREOPTS_PICKS);

	if (n <= 0) return false;
	cq_text(CQ_COREOPTS_RESET_SHELF, q, sizeof q, s->name);
	if (!confirm_ask(a, CQ_COREOPTS_RESET_SHELF, q)) return false;
	return forget(s, picks, n) > 0;
}

bool coreopts_start_failed(app *a, const system_cfg *s, const char *file)
{
	static char picks[COREOPTS_PICKS][COREOPTS_KEY];
	char q[512];
	int n = picks_for(s, file, picks, COREOPTS_PICKS);

	if (!coreopts_start_asks(db_lib(), s->tag, s->core, file, picks, n)) return false;
	fprintf(stderr, "coreopts: %s ended before its first frame with %d picks of %s: asked\n",
	        s->core, n, s->tag);
	cq_text(CQ_COREOPTS_START, q, sizeof q, s->name);
	if (confirm_ask(a, CQ_COREOPTS_START, q)) forget(s, picks, n);
	else coreopts_start_kept(db_lib(), s->tag, s->core, file, picks, n);
	return true;
}

/* Host shots only: load the fixture cache so the page can be drawn without
 * a resident. The real page never reads that cache. */
static void gather_shot(coreopts_ui *ui)
{
	char path[512];
	char allow[CODEFS_ALLOW_MAX][CODEFS_KEY_MAX];
	int n_allow;

	codefs_clear(&ui->defs);
	ui->empty = false;
	codefs_cache_path(P_USERDATA, ui->core, path, sizeof path);
	if (!codefs_load_file(&ui->defs, path))
		ui->empty = true;
	snprintf(path, sizeof path, "%s/coreopts-show.cfg", P_ROOT);
	n_allow = codefs_load_allow(path, ui->core, allow, CODEFS_ALLOW_MAX);
	codefs_filter(&ui->defs, allow, n_allow);
	if (ui->defs.n == 0) ui->empty = true;
	else load_current(ui);
	find_own(ui);
}

void coreopts_shot_draw(app *a, int row)
{
	static coreopts_ui ui;   /* about 1 MB, so not on the stack */
	menu_row rows[CODEFS_MAX + 4];
	const system_cfg *s;
	int n, sel;

	if (!a || a->sys.count <= 0) return;
	s = &a->sys.systems[a->sys_cursor];
	memset(&ui, 0, sizeof ui);
	snprintf(ui.tag, sizeof ui.tag, "%s", s->tag);
	snprintf(ui.core, sizeof ui.core, "%s", s->core);
	gather_shot(&ui);
	n = coreopts_ui_rows(&ui, rows, CODEFS_MAX + 4);
	sel = row >= 0 && row < n ? row : 0;
	if (n > 0 && shot_pick_at >= 0 && shot_pick_at < ui.choice[sel].n) {
		/* A on the row: its list, as menu_pick draws it */
		const menu_choice *ch = &ui.choice[sel];
		static char words[CODEFS_VALUES_MAX][64];
		static menu_row pr[CODEFS_VALUES_MAX];
		int k;

		for (k = 0; k < ch->n; k++) {
			menu_pick_word(ch->labels[k], words[k], (int)sizeof words[k]);
			pr[k] = (menu_row){ words[k], k == ch->cur ? MENU_TICK : NULL, true };
		}
		ui_scrim(a->r, 0);
		menu_draw(a, rows[sel].label, pr, k, shot_pick_at, gm_width(a), MENU_ZYPEROS);
	} else if (n > 0) {
		ui_scrim(a->r, 0);
		menu_draw(a, T(S_SYSMENU_CORE_SETTINGS), rows, n, sel,
		          gm_width(a), MENU_ZYPEROS);
	}
	coreopts_ui_finish(&ui);
}
