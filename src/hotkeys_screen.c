/* SPDX-License-Identifier: GPL-3.0-only */
/* See hotkeys_screen.h. The Hotkeys list, its capture screen and its swap
 * question, and Rewind and Speed's list, the other half of the same table; the rules are src/hotkeys.c's and what is kept src/hkstore.c's. */
#include "hotkeys_screen.h"
#include "ctltab.h"

#include <stdio.h>
#include <string.h>

#include "aout_route.h"
#include "app.h"
#include "controls.h"
#include "design.h"
#include "device/profile.h"
#include "ds/button.h"
#include "gamedel_screen.h"
#include "hkstore.h"
#include "home.h"
#include "hotkeys.h"
#include "menukeys_screen.h"
#include "i18n.h"
#include "inmodel.h"   /* the MENU Button's button by name */
#include "menu.h"
#include "menu_pick.h"   /* menu_rows_print: --rows-report */
#include "platform.h"
#include "remapstore.h"
#include "storage_screen.h"
#include "sysrec_screen.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"

/* The rows that are no action (the actions are 0 to HK_ACTS - 1); their
 * numbers are the shots' (--hotkeys), so a row gone keeps its number free */
enum { HKR_SCOPE = 100, HKR_HOME, HKR_FOOT_RULE, HKR_RESET, HKR_ALL,
       /* MENU's chords on every screen, MENU > System's alone (src/menukeys.h) */
       HKR_MK_RULE, HKR_FOOT, HKR_MK_SHOT, HKR_MK_LOCK, HKR_MK_HOLD,
       /* Which button opens MENU (src/menubutton.h), first of MENU's */
       HKR_MK_BUTTON };
#define HKR_MAX (HK_ACTS + 16)

/* The capture screen's glyphs, as the keyboard's big keys: 11.9's 112 */
#define HK_CAPTURE_GLYPH 112
/* ...and the room for them, a glyph and the grid's eight above and below */
#define HK_CAPTURE_H     (HK_CAPTURE_GLYPH + DS_GRID * 8)

/* Rewind and Speed's rows, every one a choice of a few words */
enum { HKR_FF_SPEED = 120, HKR_FF_SOUND, HKR_REWIND, HKR_LENGTH, HKR_SLOW, HKR_VHS, HKR_ALONE, HKR_LAST, HKR_SAVES,
       HKR_GUIDE };
#define SPD_ROWS 9

/* The Button Guide's rows: what every button does as a game is played, and
 * then with Rewind held */
enum { HKR_G_REWIND = 140, HKR_G_SLOW, HKR_G_FF, HKR_G_FF_ON, HKR_G_RULE, HKR_G_WHILE,
       HKR_G_FORWARD, HKR_G_PICTURE, HKR_G_MARK, HKR_G_RETRY, HKR_G_JUMP, HKR_G_UNDO,
       HKR_G_CUT, HKR_G_VIDEO, HKR_G_END };
#define GUIDE_ROWS (HKR_G_END - HKR_G_REWIND)

typedef struct {
	app              *a;
	const system_cfg *s;          /* NULL: MENU > System's, Every Game */
	const char       *file, *title;
	bool              running;
	bool              speed;      /* Rewind and Speed's list, not Hotkeys' */
	char              guide_val[GUIDE_ROWS][CTL_KEYS_MAX];
	hks_scope         scope;
	/* the screen this opened over, and its context (a game's Controls tab) */
	const menu_style *over;
	void             *over_ctx;
	menu_style        st;         /* this list's, and its own screens' */
	int               ids[HKR_MAX];
	int               n;
	unsigned          vcol[HKR_MAX];
	unsigned char     sound[HKR_MAX];
	char              val[HK_ACTS][CTL_KEYS_MAX];
	char              home[CTL_KEYS_MAX];
	char              scope_val[CFG_STR];
	char              mk_val[MK_ACTS][CTL_KEYS_MAX];
	char              hold_val[24];
	char              mb_val[CTL_KEYS_MAX];
	/* The footer's line, for the group the cursor is in (foot_for) */
	char              foot[160];
	/* The option rows' choices by place (menu.h's menu_choice): Applies To,
	 * Fast Forward's speed, MENU Button and Hold to Unlock open their list
	 * on A, Left and Right step them in place (DESIGN.md 11.3), and their
	 * words for the lists */
	menu_choice       choice[HKR_MAX];
	const char       *scope_lab[3], *spd_lab[SPD_ROWS][4], *mb_lab[MB_COUNT], *hold_lab[MK_HOLDS];
	char              scope_txt[3][CFG_STR], spd_txt[SPD_ROWS][4][32], mb_txt[MB_COUNT][CTL_KEYS_MAX],
	                  hold_txt[MK_HOLDS][24];
} hk_page;

static const str_id ACT_LABEL[] = {
	S_HOTKEYS_QUICK_SAVE, S_HOTKEYS_QUICK_LOAD, S_CONTROLS_FASTER, S_CONTROLS_SLOWER,
	S_HOTKEYS_SHADER, S_HOTKEYS_DISPLAY, S_HOTKEYS_RESET, S_GAMEMENU_QUIT,
	S_HOTKEYS_FFWD, S_HOTKEYS_MIC, S_HOTKEYS_REWIND
};
_Static_assert(sizeof ACT_LABEL / sizeof ACT_LABEL[0] == HK_ACTS, "a name for every hotkey");


/* ---- what is shown --------------------------------------------------------- */

void speed_said(int quarters, char *out, size_t n)
{
	/* Slow motion's as fractions, the same in every language */
	static const char *const SLOW[] = { "1/4x", "1/2x", "3/4x" };

	if (quarters <= 0)         snprintf(out, n, "%s", T(S_POPUP_SPEED_MAX));
	else if (quarters < 4)     snprintf(out, n, "%s", SLOW[quarters - 1]);
	else if (quarters % 4)     snprintf(out, n, T(S_POPUP_SPEED_HALF), quarters / 4);
	else                       snprintf(out, n, T(S_POPUP_SPEED_WHOLE), quarters / 4);
}

/* One of them, by what the game is sent: nothing on it, it is free; the
 * player's choice for it, the game's, whatever its core reads; and as the
 * system has it, free where `idle` says so. A stick's key (the PSP's R2) is
 * Diatom's. */
static bool trigger_free(const rm_table *def, const rm_table *sent, int b, bool idle)
{
	if (sent->b[b].to == RM_NONE) return true;
	return idle && !rm_changed(def, sent, b) && !RM_IS_STICK(sent->b[b].to);
}

/* Which of L2 and R2 are free in a game of `s`: `alone` (HK_RW_*) Auto by
 * its core, On whatever the core reads, Off neither */
static void free_triggers(const system_cfg *s, const char *file, int alone, bool *l2, bool *r2)
{
	const char *dot = file ? strrchr(file, '.') : NULL;
	char core[CFG_STR];
	rm_table def, sent;
	bool idle;

	*l2 = *r2 = false;
	if (!s || alone == HK_RW_OFF) return;
	if (!file || !file[0] || !core_game_get(s, file, core, sizeof core)) snprintf(core, sizeof core, "%s", s->core);
	/* A program of its own (run:) and a port read the buttons themselves */
	idle = alone == HK_RW_ON ? ctl_game_known(s->tag) && strncmp(core, "run:", 4) != 0
	                         : ctl_free_triggers(s->tag, dot ? dot + 1 : NULL, core);
	rms_default(s, &def);
	rms_sent(s, file ? file : "", rms_stick_get(s, file ? file : ""), &sent);
	*l2 = trigger_free(&def, &sent, RM_L2, idle);
	*r2 = trigger_free(&def, &sent, RM_R2, idle);
	/* A DS game's are Diatom's own (ct_held_of) */
	if (ct_held_of(s->tag)) *l2 = *r2 = false;
}

void hotkeys_alone(const system_cfg *s, const char *file, const char **l2, const char **r2, bool *taken)
{
	hk_table t;
	bool f2, b2;

	*l2 = *r2 = NULL;
	if (taken) taken[0] = taken[1] = false;
	if (!s) return;
	hks_get(HKS_GAME, s->tag, file, &t);
	free_triggers(s, file, t.alone, &b2, &f2);
	if (taken) {
		bool l, r;

		free_triggers(s, file, HK_RW_AUTO, &l, &r);
		taken[0] = b2 && !l;
		taken[1] = f2 && !r;
	}
	/* With no tape L2 is slow motion while it is held */
	if (b2) *l2 = T(hk_rewinds(&t, s->rewind_on) && !s->needs_gpu_frames ? S_HOTKEYS_REWIND : S_SPEED_G_SLOW);
	if (f2) *r2 = T(S_HOTKEYS_FFWD);
}

void hotkeys_run(const system_cfg *s, const char *file, char *keys, size_t kn, char *speed, size_t sn)
{
	hk_table t;
	bool l2, r2;

	hks_get(HKS_GAME, s->tag, file, &t);
	hk_run(&t, keys, kn);
	free_triggers(s, file, t.alone, &l2, &r2);
	hk_run_speed(&t, s->rewind_on, l2, r2, speed, sn);
}

void hotkeys_send(const system_cfg *s, const char *file)
{
	char keys[200], speed[160];

	hotkeys_run(s, file, keys, sizeof keys, speed, sizeof speed);
	fprintf(stderr, "hotkeys: %s %s %s\n", s->tag, keys, speed);
	plat_resident_line("SETHOTKEYS\tkeys=%s\t%s", keys, speed);
}

static void shown(const hk_page *p, hk_table *t, hk_table *back, bool *own)
{
	const char *tag = p->s ? p->s->tag : NULL;
	bool o = hks_get(p->scope, tag, p->file, t);

	hks_fallback(p->scope, tag, p->file, back);
	if (own) *own = o;
}

/* What the game under the list plays with now, sent at once while it is
 * paused there: the table in force for it (src/hkstore.h), whatever scope
 * the list shows */
static void send(const hk_page *p)
{
	if (p->running && p->s) hotkeys_send(p->s, p->file);
}

static const char *scope_said(hk_page *p)
{
	if (p->scope == HKS_GAME) return T(S_GAMEMENU_THIS_GAME);
	if (p->scope == HKS_SYSTEM && p->s) {
		snprintf(p->scope_val, sizeof p->scope_val, "%s", home_label(p->s->tag, p->s->name));
		return p->scope_val;
	}
	return T(S_HOTKEYS_EVERY_GAME);
}

/* The footer under the list says what the row under the cursor is, or
 * nothing where there is nothing to say (the Pixel 2 test of 1.1.1-test.3:
 * it said "Home Screen is fixed" on every row, where Home is a quiet row
 * the cursor never lands on). The game's hotkeys work in a game, with
 * SELECT held; MENU's chords on every screen, in a game too; Hold to
 * Unlock is how long SELECT and START open the lock; the Screenshot's is
 * its hold, a recording of the screen, where the handheld makes one; Applies To, Reset
 * Hotkeys and All Controls say what they are themselves. The Microphone
 * says its own: it is held, and only a DS game hears it. One line under a
 * rule, pinned under the rows as an option list's note is, the same
 * height whatever it says (an empty line too), so the panel holds still
 * as the cursor moves. (2026-11-26, the test of 1.1.1-test.2: the quiet
 * lines between the rows read as observations among them, so they went
 * under the list.) */
static str_id foot_id(int id)
{
	if (id == HK_MIC) return S_HOTKEYS_MIC_NOTE;
	if (id == HK_REWIND) return S_HOTKEYS_REWIND_NOTE;
	if (id == HK_FFWD) return S_HOTKEYS_FFWD_NOTE;
	if (id >= 0 && id < HK_ACTS) return S_HOTKEYS_GAME_NOTE;
	if (id == HKR_MK_SHOT && sysrec_can()) return S_HOTKEYS_SHOT_NOTE;
	if (id == HKR_MK_SHOT || id == HKR_MK_LOCK) return S_HOTKEYS_MENU_NOTE;
	if (id == HKR_MK_HOLD) return S_HOTKEYS_HOLD_NOTE;
	if (id == HKR_MK_BUTTON) return S_HOTKEYS_MENU_BUTTON_NOTE;
	return S_COUNT;
}

/* The same for Rewind and Speed's rows: what a choice does, and for Rewind
 * what Auto is, or that a system it is not on for from the start may
 * stutter with it */
static str_id speed_foot_id(const hk_page *p, int id)
{
	hk_table t, back;
	bool l2, r2;

	shown(p, &t, &back, NULL);
	switch (id) {
	case HKR_REWIND:
		if (!p->s) return t.rewind == HK_RW_AUTO ? S_SPEED_REWIND_AUTO_NOTE : S_SPEED_REWIND_NOTE;
		return p->s->rewind_on ? S_SPEED_REWIND_NOTE : S_SPEED_REWIND_HEAVY_NOTE;
	case HKR_LENGTH:   return S_SPEED_LENGTH_NOTE;
	case HKR_FF_SPEED: return S_HOTKEYS_FFWD_NOTE;
	case HKR_SLOW:     return S_SPEED_SLOW_NOTE;
	case HKR_FF_SOUND: return S_SPEED_SOUND_NOTE;
	case HKR_VHS:      return S_SPEED_VHS_NOTE;
	case HKR_ALONE:
		if (!p->s) return t.alone == HK_RW_AUTO ? S_SPEED_ALONE_AUTO_NOTE
		                : t.alone == HK_RW_ON ? S_SPEED_ALONE_ON_NOTE : S_SPEED_ALONE_NOTE;
		free_triggers(p->s, p->file, HK_RW_AUTO, &l2, &r2);
		return (l2 && r2) || ctl_spare_triggers(p->s->tag) ? S_SPEED_ALONE_NOTE : S_SPEED_ALONE_USED_NOTE;
	case HKR_LAST:
		return S_SPEED_LAST_NOTE;
	case HKR_GUIDE:    return S_SPEED_GUIDE_NOTE;
	case HKR_G_REWIND: return S_SPEED_G_REWIND_NOTE;
	case HKR_G_SLOW:
	case HKR_G_FF_ON:  return S_SPEED_G_FF_ON_NOTE;
	case HKR_G_FF:     return S_SPEED_G_FF_NOTE;
	case HKR_G_FORWARD: return S_SPEED_G_FORWARD_NOTE;
	case HKR_G_PICTURE: return S_SPEED_G_PICTURE_NOTE;
	case HKR_G_MARK:   return S_SPEED_G_MARK_NOTE;
	case HKR_G_RETRY:  return S_SPEED_G_RETRY_NOTE;
	case HKR_G_JUMP:   return S_SPEED_G_JUMP_NOTE;
	case HKR_G_UNDO:   return S_SPEED_G_UNDO_NOTE;
	case HKR_G_CUT:    return S_SPEED_G_CUT_NOTE;
	case HKR_G_VIDEO:  return S_SPEED_G_VIDEO_NOTE;
	case HKR_SAVES:    return (p->s ? p->s->rewind_on : t.saves != HK_RW_ON) ? S_SPEED_SAVES_NOTE : S_SPEED_SAVES_BIG_NOTE;
	default:           return S_COUNT;
	}
}

static void foot_for(hk_page *p, int id)
{
	const str_id f = p->speed ? speed_foot_id(p, id) : foot_id(id);

	snprintf(p->foot, sizeof p->foot, "%s", f < S_COUNT ? T(f) : "");
	/* Said as it changes, for check-menukeys: the line each row has */
	{
		static char said[160] = "-";

		if (strcmp(said, p->foot)) {
			snprintf(said, sizeof said, "%s", p->foot);
			fprintf(stderr, "hotkeys: the footer says '%s'\n", p->foot);
		}
	}
}

/* The cursor's row each pass, before the frame: the footer follows it in
 * the frame it lands (the rows point at p->foot) */
static void at_row(app *a, void *ctx, int sel)
{
	hk_page *p = ctx;

	(void)a;
	if (sel >= 0 && sel < p->n) foot_for(p, p->ids[sel]);
}

/* Rewind and Speed's rows from the top, and what each says and has on:
 * `count` choices in p->spd_txt[at] (none: no such row here; one: a row that
 * only says something), `cur` the one on and `was` the one the scope under
 * this has. Returns the row's name. */
static const int SPD_ORDER[SPD_ROWS] = {
	HKR_REWIND, HKR_LENGTH, HKR_FF_SPEED, HKR_SLOW, HKR_FF_SOUND, HKR_VHS, HKR_ALONE,
	HKR_LAST, HKR_SAVES
};

static str_id speed_row(hk_page *p, int id, const hk_table *t, const hk_table *back, int at,
                        int *count, int *cur, int *was)
{
	/* A system whose cores draw with the GPU has no picture to go back to,
	 * and none to draw a tape's faults on */
	const bool gpu = p->s && p->s->needs_gpu_frames;
	char (*txt)[32] = p->spd_txt[at];
	str_id name = S_SPEED_REWIND;
	int k;

	*count = 2;
	*cur = *was = 0;
	switch (id) {
	case HKR_REWIND:
		if (gpu) {
			*count = 1;
			snprintf(txt[0], sizeof txt[0], "%s", T(S_SPEED_NOT_HERE));
		} else if (p->s) {
			/* A system's or a game's: On or Off, whatever says so */
			*cur = hk_rewinds(t, p->s->rewind_on);
			*was = hk_rewinds(back, p->s->rewind_on);
		} else {
			*count = HK_RW_STATES;
			*cur = t->rewind;
			*was = back->rewind;
			snprintf(txt[HK_RW_AUTO], sizeof txt[0], "%s", T(S_SLOTS_AUTO));
			snprintf(txt[HK_RW_ON], sizeof txt[0], "%s", T(S_MENU_ON_TITLE));
			snprintf(txt[HK_RW_OFF], sizeof txt[0], "%s", T(S_MENU_OFF_TITLE));
		}
		break;
	case HKR_LENGTH:
		name = S_SPEED_LENGTH;
		*count = gpu ? 0 : HK_RL_STEPS;
		*cur = t->length;
		*was = back->length;
		for (k = 0; k < HK_RL_STEPS; k++) snprintf(txt[k], sizeof txt[k], T(S_SPEED_SECONDS), hk_seconds(k));
		break;
	case HKR_FF_SPEED:
		name = S_HOTKEYS_FF_SPEED;
		*count = HK_FF_STEPS;
		*cur = t->ff;
		*was = back->ff;
		for (k = 0; k < HK_FF_STEPS; k++) speed_said(hk_ff_quarters(k), txt[k], sizeof txt[k]);
		break;
	case HKR_SLOW:
		name = S_SPEED_SLOW;
		*count = HK_SM_STEPS;
		*cur = t->slow;
		*was = back->slow;
		for (k = 0; k < HK_SM_STEPS; k++) speed_said(hk_slow_quarters(k), txt[k], sizeof txt[k]);
		break;
	case HKR_FF_SOUND:
		name = S_SPEED_SOUND;
		*cur = !t->ff_mute;
		*was = !back->ff_mute;
		break;
	case HKR_VHS:
		name = S_SPEED_VHS;
		if (gpu) *count = 0;
		*cur = t->vhs;
		*was = back->vhs;
		break;
	case HKR_LAST:
		/* Nothing to play where no rewind is saved */
		name = S_SPEED_LAST;
		if (gpu) *count = 0;
		else if (!hk_saves(t, !p->s || p->s->rewind_on)) {
			*count = 1;
			snprintf(txt[0], sizeof txt[0], "%s", T(S_SPEED_NEEDS_SAVES));
			break;
		} else *count = HK_LT_STEPS;
		*cur = t->last;
		*was = back->last;
		snprintf(txt[HK_LT_OFF], sizeof txt[0], "%s", T(S_MENU_OFF_TITLE));
		snprintf(txt[HK_LT_DAY], sizeof txt[0], "%s", T(S_SPEED_LAST_DAY));
		snprintf(txt[HK_LT_ALWAYS], sizeof txt[0], "%s", T(S_SPEED_LAST_ALWAYS));
		break;
	case HKR_SAVES:
		name = S_SPEED_SAVES;
		if (gpu) {
			*count = 0;
		} else if (p->s) {
			*cur = hk_saves(t, p->s->rewind_on);
			*was = hk_saves(back, p->s->rewind_on);
		} else {
			*count = HK_RW_STATES;
			*cur = t->saves;
			*was = back->saves;
			snprintf(txt[HK_RW_AUTO], sizeof txt[0], "%s", T(S_SLOTS_AUTO));
			snprintf(txt[HK_RW_ON], sizeof txt[0], "%s", T(S_MENU_ON_TITLE));
			snprintf(txt[HK_RW_OFF], sizeof txt[0], "%s", T(S_MENU_OFF_TITLE));
		}
		break;
	default:
		name = S_SPEED_ALONE;
		*count = HK_RW_STATES;
		*cur = t->alone;
		*was = back->alone;
		snprintf(txt[HK_RW_AUTO], sizeof txt[0], "%s", T(S_SLOTS_AUTO));
		snprintf(txt[HK_RW_ON], sizeof txt[0], "%s", T(S_MENU_ON_TITLE));
		snprintf(txt[HK_RW_OFF], sizeof txt[0], "%s", T(S_MENU_OFF_TITLE));
		if (p->s) {
			bool l2, r2;

			/* Neither can be, whatever the choice: nothing to turn on */
			free_triggers(p->s, p->file, HK_RW_ON, &l2, &r2);
			if (!l2 && !r2) {
				*count = 1;
				*cur = *was = 0;
				snprintf(txt[0], sizeof txt[0], "%s", T(S_SPEED_NOT_HERE));
				break;
			}
			/* What Auto comes to here: both, neither, or the one */
			free_triggers(p->s, p->file, HK_RW_AUTO, &l2, &r2);
			snprintf(txt[HK_RW_AUTO], sizeof txt[0], "%s \xc2\xb7 %s", T(S_SLOTS_AUTO),
			         l2 && r2 ? T(S_MENU_ON_TITLE) : l2 ? "L2" : r2 ? "R2" : T(S_MENU_OFF_TITLE));
		}
		break;
	}
	/* Off and On, but Sound, whose other choice is how it plays */
	if (*count == 2) {
		snprintf(txt[0], sizeof txt[0], "%s", T(S_MENU_OFF_TITLE));
		snprintf(txt[1], sizeof txt[1], "%s", T(id == HKR_FF_SOUND ? S_HOTKEYS_FF_FOLLOW : S_MENU_ON_TITLE));
	}
	for (k = 0; k < 4; k++) p->spd_lab[at][k] = txt[k];
	return name;
}

/* Left and Right on one of them, round: true for a row of this list */
static bool speed_step(hk_page *p, int id, int d)
{
	hk_table t, back;
	int at, count, cur, was;

	for (at = 0; at < SPD_ROWS && SPD_ORDER[at] != id; at++) ;
	if (at == SPD_ROWS) return false;
	shown(p, &t, &back, NULL);
	speed_row(p, id, &t, &back, at, &count, &cur, &was);
	if (count < 2) return true;
	cur = (cur + count + d) % count;
	switch (id) {
	case HKR_REWIND:
		if (!p->s) t.rewind = (signed char)cur;
		/* What the scope under it says already is that scope's, so a
		 * system set back to Auto's answer keeps nothing of its own */
		else if (cur == was) t.rewind = back.rewind;
		else t.rewind = cur ? HK_RW_ON : HK_RW_OFF;
		break;
	case HKR_LENGTH:   t.length = (signed char)cur; break;
	case HKR_FF_SPEED: t.ff = (signed char)cur; break;
	case HKR_SLOW:     t.slow = (signed char)cur; break;
	case HKR_FF_SOUND: t.ff_mute = !cur; break;
	case HKR_VHS:      t.vhs = cur; break;
	case HKR_LAST:     t.last = (signed char)cur; break;
	case HKR_SAVES:
		if (!p->s) t.saves = (signed char)cur;
		else if (cur == was) t.saves = back.saves;
		else t.saves = cur ? HK_RW_ON : HK_RW_OFF;
		break;
	default:           t.alone = (signed char)cur; break;
	}
	hks_put(p->scope, p->s ? p->s->tag : NULL, p->file, &t);
	send(p);
	return true;
}

/* The keys of an action, and the shoulder that does it alone here */
static void guide_keys(const hk_table *t, hk_act a, const char *alone, char *out, size_t n)
{
	char chord[24];

	hk_chord(t, a, chord, sizeof chord);
	if (!chord[0] && !alone) snprintf(out, n, "%s", T(S_HOTKEYS_NONE));
	else snprintf(out, n, "%s%s%s%s", MENU_KEYS_MARK, chord, chord[0] && alone ? "/" : "", alone ? alone : "");
}

static int guide_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static const struct { int id; str_id name; const char *keys; } HELD[] = {
		{ HKR_G_FORWARD, S_SPEED_G_FORWARD, "R2" }, { HKR_G_PICTURE, S_SPEED_G_PICTURE, "< >" },
		{ HKR_G_MARK, S_SPEED_G_MARK, "A" }, { HKR_G_RETRY, S_SPEED_G_RETRY, "B" },
		{ HKR_G_JUMP, S_SPEED_G_JUMP, "^ v" }, { HKR_G_UNDO, S_SPEED_G_UNDO, "Y" },
		{ HKR_G_VIDEO, S_SPEED_G_VIDEO, "X" }
	};
	hk_page *p = ctx;
	const bool gpu = p->s && p->s->needs_gpu_frames;
	hk_table t, back;
	bool l2, r2;
	int n = 0;
	size_t i;

	shown(p, &t, &back, NULL);
	free_triggers(p->s, p->file, t.alone, &l2, &r2);
	*heading = T(S_SPEED_GUIDE);
#define VAL(id_) p->guide_val[(id_) - HKR_G_REWIND]
#define ROW(id_, r_) do { if (n < max && n < HKR_MAX) { p->ids[n] = (id_); rows[n] = (r_); \
	p->vcol[n] = 0u; p->sound[n] = MENU_SND_NO_A; p->choice[n] = (menu_choice){ 0 }; n++; } } while (0)
	if (!gpu) {
		guide_keys(&t, HK_REWIND, l2 ? "L2" : NULL, VAL(HKR_G_REWIND), CTL_KEYS_MAX);
		ROW(HKR_G_REWIND, ((menu_row){ T(S_SPEED_G_REWIND), VAL(HKR_G_REWIND), true }));
	}
	guide_keys(&t, HK_REWIND, NULL, VAL(HKR_G_SLOW), CTL_KEYS_MAX);
	ROW(HKR_G_SLOW, ((menu_row){ T(S_SPEED_G_SLOW), VAL(HKR_G_SLOW), true }));
	guide_keys(&t, HK_FFWD, r2 ? "R2" : NULL, VAL(HKR_G_FF), CTL_KEYS_MAX);
	ROW(HKR_G_FF, ((menu_row){ T(S_SPEED_G_FF), VAL(HKR_G_FF), true }));
	guide_keys(&t, HK_FFWD, NULL, VAL(HKR_G_FF_ON), CTL_KEYS_MAX);
	ROW(HKR_G_FF_ON, ((menu_row){ T(S_SPEED_G_FF_ON), VAL(HKR_G_FF_ON), true }));
	if (!gpu) {
		ROW(HKR_G_RULE, MENU_RULE);
		ROW(HKR_G_WHILE, MENU_NOTE(T(S_SPEED_G_WHILE)));
		for (i = 0; i < sizeof HELD / sizeof HELD[0]; i++) {
			snprintf(VAL(HELD[i].id), CTL_KEYS_MAX, "%s%s", MENU_KEYS_MARK, HELD[i].keys);
			ROW(HELD[i].id, ((menu_row){ T(HELD[i].name), VAL(HELD[i].id), true }));
		}
		guide_keys(&t, HK_REWIND, l2 ? "L2" : NULL, VAL(HKR_G_CUT), CTL_KEYS_MAX);
		ROW(HKR_G_CUT, ((menu_row){ T(S_SPEED_G_CUT), VAL(HKR_G_CUT), true }));
	}
	ROW(HKR_FOOT_RULE, MENU_RULE);
	ROW(HKR_FOOT, MENU_NOTE(p->foot));
#undef ROW
#undef VAL
	p->n = n;
	return n;
}

static menu_result guide_key(app *a, void *ctx, in_button k, int sel)
{
	(void)a; (void)ctx; (void)k; (void)sel;
	return MENU_STAY;
}

static int build(void *ctx, menu_row *rows, int max, const char **heading)
{
	hk_page *p = ctx;
	hk_table t, back;
	const char *home = dev_role_keys(&plat_profile()->chords, DEV_ROLE_HOME);
	bool own, differs;
	int n = 0, j;

#define ROW(id_, r_, c_, snd_) do { if (n < max && n < HKR_MAX) { p->ids[n] = (id_); rows[n] = (r_); \
	p->vcol[n] = (c_); p->sound[n] = (snd_); p->choice[n] = (menu_choice){ 0 }; n++; } } while (0)
	/* The row just made an option row: its choices, the one on, their words */
#define CHOICES(n_, cur_, lab_) do { p->choice[n - 1] = (menu_choice){ .n = (unsigned char)(n_), \
	.cur = (unsigned char)(cur_), .labels = (lab_) }; } while (0)
	shown(p, &t, &back, &own);
	/* This list's half of the table is what it says it changed */
	differs = own && (p->speed ? !hk_speed_equal(&t, &back) : !hk_keys_equal(&t, &back));
	*heading = p->speed ? T(S_SPEED_PAGE) : ctl_page_name(CTL_HOTKEYS);
	/* Applies To, in a game: Every Game, the system, This Game, round; its
	 * value in accent-ink when the scope shown has hotkeys of its own */
	if (p->s) {
		const hks_scope was = p->scope;
		int k;

		/* Every Game, the system, This Game: their words as the row says
		 * each */
		for (k = 0; k < 3; k++) {
			p->scope = (hks_scope)k;
			snprintf(p->scope_txt[k], sizeof p->scope_txt[k], "%s", scope_said(p));
			p->scope_lab[k] = p->scope_txt[k];
		}
		p->scope = was;
		ROW(HKR_SCOPE, ((menu_row){ T(S_GAMEMENU_APPLIES_TO), scope_said(p), true }),
		    differs && p->scope != HKS_EVERY ? 1u : 0u, MENU_SND_RING);
		CHOICES(3, p->scope, p->scope_lab);
	}
	if (p->speed) {
		for (j = 0; j < SPD_ROWS; j++) {
			int count, cur, was;
			const str_id name = speed_row(p, SPD_ORDER[j], &t, &back, j, &count, &cur, &was);

			if (!count) continue;
			ROW(SPD_ORDER[j], ((menu_row){ T(name), p->spd_txt[j][cur], count > 1 }),
			    cur != was ? 1u : 0u, count > 1 ? MENU_SND_RING : MENU_SND_NO_A);
			if (count > 1) CHOICES(count, cur, p->spd_lab[j]);
		}
	}
	if (p->speed) ROW(HKR_GUIDE, ((menu_row){ T(S_SPEED_GUIDE), NULL, true }), 0u, 0);
	for (j = 0; j < HK_ACTS && !p->speed; j++) {
		const hk_act i = hk_order[j];
		char chord[24];

		hk_chord(&t, i, chord, sizeof chord);
		if (chord[0]) snprintf(p->val[i], sizeof p->val[i], "%s%s", MENU_KEYS_MARK, chord);
		else snprintf(p->val[i], sizeof p->val[i], "%s", T(S_HOTKEYS_NONE));
		ROW(i, ((menu_row){ T(ACT_LABEL[i]), p->val[i], true }),
		    t.key[i] != back.key[i] ? 1u : 0u, 0);
	}
	/* Home, the way out of anything, the same on every card: fixed, a quiet
	 * row the cursor passes */
	if (home && !p->speed) {
		snprintf(p->home, sizeof p->home, "%s%s", MENU_KEYS_MARK, home);
		ROW(HKR_HOME, ((menu_row){ T(S_CONTROLS_HOME), p->home, false }), 0u, 0);
	}
	if (!p->speed)
		ROW(HKR_RESET, ((menu_row){ T(S_HOTKEYS_RESET_ALL), NULL, differs }), 0u, differs ? 0 : MENU_SND_NO_A);
	if (p->s && !p->speed) ROW(HKR_ALL, ((menu_row){ T(S_HOTKEYS_ALL_CONTROLS), NULL, true }), 0u, 0);
	/* MENU held with a button, on every screen and in a game (2026-11-22):
	 * a screenshot, the lock, and how long SELECT+START is held to open it.
	 * The launcher's own, so only on MENU > System's list, not a game's */
	if (!p->s && !p->speed) {
		const mk_table *m = mk_now();
		mk_table def;
		int i;

		mk_default(&def);
		ROW(HKR_MK_RULE, MENU_RULE, 0u, 0);
		/* MENU Button (src/menubutton.h): the button that opens MENU, from
		 * the ones this handheld has, round on Left and Right; drawn as
		 * that button's glyph (MENU's own for its own key), or the words
		 * where it is held */
		{
			const mb_choice c = mk_menu_button();
			mb_choice o[MB_COUNT];
			const int no = mb_options(plat_profile(), o);
			int k, on = 0;

			/* Each choice as the row says it: the button's glyph, or the
			 * words where it is held */
			for (k = 0; k < no; k++) {
				if (mb_held(o[k])) snprintf(p->mb_txt[k], sizeof p->mb_txt[k], "%s", T(S_HOTKEYS_MENU_BUTTON_HOLD));
				else snprintf(p->mb_txt[k], sizeof p->mb_txt[k], "%s%s", MENU_KEYS_MARK,
				              o[k] == MB_OWN ? DS_MENU_KEY : in_info_of(mb_button(o[k]))->name);
				p->mb_lab[k] = p->mb_txt[k];
				if (o[k] == c) on = k;
			}
			snprintf(p->mb_val, sizeof p->mb_val, "%s", p->mb_txt[on]);
			ROW(HKR_MK_BUTTON, ((menu_row){ T(S_HOTKEYS_MENU_BUTTON), p->mb_val, true }),
			    c != mb_default(plat_profile()) ? 1u : 0u, MENU_SND_RING);
			if (no >= 2) CHOICES(no, on, p->mb_lab);
		}
		for (i = 0; i < MK_ACTS; i++) {
			char chord[24];

			mk_chord(m, (mk_act)i, chord, sizeof chord);
			snprintf(p->mk_val[i], sizeof p->mk_val[i], "%s%s", MENU_KEYS_MARK, chord);
		}
		ROW(HKR_MK_SHOT, ((menu_row){ T(S_HOTKEYS_SHOT), p->mk_val[MK_SHOT], true }),
		    m->key[MK_SHOT] != def.key[MK_SHOT] ? 1u : 0u, 0);
		ROW(HKR_MK_LOCK, ((menu_row){ T(S_SYSMENU_MP4_LOCK), p->mk_val[MK_LOCK], true }),
		    m->key[MK_LOCK] != def.key[MK_LOCK] ? 1u : 0u, 0);
		{
			/* "0.5 s" or "0,5 s", the language's decimal mark: each of the
			 * holds, and the one on */
			char secs[12];
			int k, on = 0;

			for (k = 0; k < MK_HOLDS; k++) {
				mk_secs(MK_HOLD_MS[k], i18n_decimal_comma(), secs, sizeof secs);
				snprintf(p->hold_txt[k], sizeof p->hold_txt[k], T(S_HOTKEYS_UNLOCK_SECS), secs);
				p->hold_lab[k] = p->hold_txt[k];
				if (MK_HOLD_MS[k] == m->hold_ms) on = k;
			}
			snprintf(p->hold_val, sizeof p->hold_val, "%s", p->hold_txt[on]);
		}
		ROW(HKR_MK_HOLD, ((menu_row){ T(S_HOTKEYS_UNLOCK_HOLD), p->hold_val, true }),
		    m->hold_ms != def.hold_ms ? 1u : 0u, MENU_SND_RING);
		{
			int k, on = 0;

			for (k = 0; k < MK_HOLDS; k++)
				if (MK_HOLD_MS[k] == m->hold_ms) on = k;
			CHOICES(MK_HOLDS, on, p->hold_lab);
		}
	}
	ROW(HKR_FOOT_RULE, MENU_RULE, 0u, 0);
	ROW(HKR_FOOT, MENU_NOTE(p->foot), 0u, 0);
#undef CHOICES
#undef ROW
	p->n = n;
	return n;
}

/* ---- the screens it opens -------------------------------------------------- */

static void backdrop(app *a, void *ctx, float k)
{
	hk_page *p = ctx;

	if (p->over && p->over->backdrop) {
		p->over->backdrop(a, p->over_ctx, k);
		return;
	}
	draw_shelf(a);
	ui_scrim_k(a->r, 0, k);
}

static menu_result power(app *a, void *ctx)
{
	hk_page *p = ctx;

	if (p->over && p->over->on_power) return p->over->on_power(a, p->over_ctx);
	power_off(a);
	return MENU_DONE;
}

/* The capture screen's keys, for its header (menu_style.header has no
 * context): SELECT (or MENU) while held, and the button with it. Kept as
 * they were when the capture ends, until the next one starts: the panel's
 * copy draws the header again as it leaves (snap_draw), and a MENU chord's
 * glyph turned into SELECT's in that leave when `menu` was cleared at the
 * end (the Pixel 2 test of 1.1.1-test.3) */
static struct { bool sel; int key; bool menu; } g_cap;

static void capture_header(app *a, const SDL_Rect *r)
{
	const int cx = r->x + r->w / 2, cy = r->y + r->h / 2;
	char keys[24];

	if (!g_cap.sel) {
		TTF_Font *f = ui_font(UI_F_LABEL);

		ui_text(a->r, f, T(S_HOTKEYS_CAPTURE_WAIT), cx, ui_cap_y(f, cy), 0, UI_TEXT_DIM);
		return;
	}
	if (g_cap.key >= 0) snprintf(keys, sizeof keys, "%s+%s", g_cap.menu ? "MENU" : "SELECT", hk_key_name(g_cap.key));
	else snprintf(keys, sizeof keys, "%s", g_cap.menu ? "MENU" : "SELECT");
	/* Said when it changes, for check-menukeys: the keys never turn into
	 * another's, the leave included */
	{
		static char said[24];

		if (strcmp(said, keys)) {
			snprintf(said, sizeof said, "%s", keys);
			fprintf(stderr, "hotkeys: the capture shows %s\n", keys);
		}
	}
	/* lit as they go down, the tutorial's pressed look */
	ui_button_pressed(a->r, keys, cx, cy, HK_CAPTURE_GLYPH, UI_BUTTON_PLAIN, 1.0f, 1.0f, 1.0f);
}

static void capture_draw_as(app *a, hk_page *p, const char *heading, float k)
{
	menu_row rows[2];
	menu_style st = p->st;
	static char hint[128];

	/* MENU's as the handheld prints it: FN on the R36S, or the MENU Button
	 * where it has no such key */
	if (g_cap.menu) snprintf(hint, sizeof hint, T(S_HOTKEYS_MENU_CAPTURE_HINT), mk_menu_word());
	rows[0] = MENU_NOTE(g_cap.menu ? hint : T(S_HOTKEYS_CAPTURE_HINT));
	rows[1] = MENU_NOTE(T(g_cap.key >= 0 ? S_HOTKEYS_CAPTURE_KEEP : S_HOTKEYS_CAPTURE_BACK));
	/* the widest panel, the lab's 800, so the line under the keys stays
	 * whole in every language */
	st.fixed_w = menu_most_w();
	st.header = capture_header;
	st.header_h = HK_CAPTURE_H;
	st.sound = NULL;
	st.vcolors = NULL;
	st.at = NULL;
	st.pin_foot = false;
	backdrop(a, p, k);
	menu_draw_styled(a, &st, heading, rows, 2, -1);
}

static void capture_draw(app *a, hk_page *p, hk_act act, float k)
{
	capture_draw_as(a, p, T(ACT_LABEL[act]), k);
}

/* A MENU chord's row's name: Screenshot or Lock Screen */
static const char *mk_label(mk_act m)
{
	return T(m == MK_SHOT ? S_HOTKEYS_SHOT : S_SYSMENU_MP4_LOCK);
}

/* A on Screenshot or Lock Screen under MENU's rule: MENU held, then a
 * button, taken by the platform as a chord would be (mk_capture) so no
 * screenshot or lock comes of it; MENU let go keeps it. MENU tapped alone
 * or B with nothing held leaves with no change. The key (HK_*) or -1. */
static int capture_menu(app *a, hk_page *p, mk_act m)
{
	int lv = panel_open(), key = -1;
	bool done = false;
	float k;

	g_cap.sel = false;
	g_cap.key = -1;
	g_cap.menu = true;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	mk_capture(true);
	while (!done && !want_quit && a->running) {
		bool held;

		plat_input_poll(&a->in);
		ui_sounds_follow();
		held = a->in.held[IN_MENU];
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power(a, p); break; }
		if (mk_caught() >= 0 && mk_caught() != g_cap.key) {
			g_cap.key = mk_caught();
			uisound_play(DS_SOUND_ACCEPT);
		}
		if (held && !g_cap.sel) {
			g_cap.sel = true;
			uisound_play(DS_SOUND_MOVE);
		}
		if (!held && g_cap.sel && g_cap.key >= 0) {
			key = g_cap.key;
			done = true;
		} else if (a->in.pressed[IN_MENU]) {
			break;                      /* MENU alone: no change */
		} else if (!g_cap.sel && a->in.pressed[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		capture_draw_as(a, p, mk_label(m), k);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	mk_capture(false);
	/* g_cap stays MENU's: the panel leaving draws it again */
	panel_close(a, lv, !a->running);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return key;
}

/* Screenshot or Lock Screen given `key`: the other's already, the swap
 * question first, as a game's hotkeys ask it */
/* The swap question's words for a MENU chord, as a game's hotkeys say it
 * (CQ_HOTKEYS_SWAP): MENU+L2 to this one? the other has it and moves to
 * this one's keys */
static void mk_swap_text(const mk_table *t, mk_act m, int key, int other, char *q, size_t n)
{
	char chord[24], was[24];

	/* the keys in words, MENU as the handheld prints it (FN on the R36S), or
	 * the MENU Button where it has no such key */
	snprintf(chord, sizeof chord, "%s+%s", mk_menu_word(), hk_key_name(key));
	if (hk_key_name(t->key[m])) snprintf(was, sizeof was, "%s+%s", mk_menu_word(), hk_key_name(t->key[m]));
	else was[0] = '\0';
	cq_text(CQ_HOTKEYS_SWAP, q, n, chord, mk_label(m), mk_label((mk_act)other), was);
}

static void mk_take_key(app *a, hk_page *p, mk_act m, int key)
{
	mk_table t = *mk_now();
	int other = mk_act_on(&t, key);

	if (t.key[m] == key) return;
	if (other >= 0) {
		char q[320];

		mk_swap_text(&t, m, key, other, q, sizeof q);
		if (!confirm_ask_over(a, CQ_HOTKEYS_SWAP, q, &p->st, p)) return;
	}
	mk_swap(&t, m, key);
	mk_put(&t);
}

/* A on an action's row: every button read as a key until SELECT is let go,
 * A and B too. The key with SELECT (HK_*), or -1 for none: B with nothing
 * held, MENU, POWER */
static int capture(app *a, hk_page *p, hk_act act)
{
	int lv = panel_open(), key = -1, i;
	bool done = false;
	float k;

	g_cap.sel = false;
	g_cap.key = -1;
	g_cap.menu = false;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	/* SELECT is the hotkeys' holder here, however long it is held: where
	 * SELECT held is the MENU Button, it is not MENU on this screen */
	if (mb_held(mk_menu_button())) plat_menu_as(IN_NONE);
	while (!done && !want_quit && a->running) {
		plat_input_poll(&a->in);
		ui_sounds_follow();
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power(a, p); break; }
		if (a->in.pressed[IN_MENU]) break;
		if (!g_cap.sel) {
			if (a->in.down[IN_SELECT]) {
				g_cap.sel = true;
				uisound_play(DS_SOUND_MOVE);
			} else if (a->in.pressed[IN_BACK]) {
				uisound_play(DS_SOUND_BACK);
				break;
			}
		} else {
			for (i = 0; i < HK_KEYS; i++)
				if (a->in.pressed[hk_button(i)]) {
					g_cap.key = i;
					uisound_play(DS_SOUND_ACCEPT);
				}
			if (!a->in.down[IN_SELECT]) {
				/* let go: kept, or SELECT alone and back to waiting */
				if (g_cap.key >= 0) {
					key = g_cap.key;
					done = true;
				} else {
					g_cap.sel = false;
				}
			}
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		capture_draw(a, p, act, k);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, !a->running);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	plat_menu_as(mb_stand_in(mk_menu_button()));
	return key;
}

/* The swap question: `key` is another action's; true for Swap */
static bool ask_swap(app *a, hk_page *p, const hk_table *t, hk_act act, int key, int other)
{
	char q[320], chord[24], was[24];

	snprintf(chord, sizeof chord, "SELECT+%s", hk_key_name(key));
	hk_chord(t, act, was, sizeof was);
	cq_text(CQ_HOTKEYS_SWAP, q, sizeof q, chord, T(ACT_LABEL[act]), T(ACT_LABEL[other]),
	        was[0] ? was : T(S_HOTKEYS_NONE));
	return confirm_ask_over(a, CQ_HOTKEYS_SWAP, q, &p->st, p);
}

static void reset_ask(app *a, hk_page *p)
{
	char q[CFG_STR * 3];
	cq_id which = p->scope == HKS_GAME && p->s ? CQ_HOTKEYS_RESET_GAME
	            : p->scope == HKS_SYSTEM && p->s ? CQ_HOTKEYS_RESET_SYSTEM : CQ_HOTKEYS_RESET_EVERY;

	cq_text(which, q, sizeof q, p->s ? p->s->name : "", p->title ? p->title : "");
	if (!confirm_ask_over(a, which, q, &p->st, p)) return;
	/* The keys alone: Rewind and Speed's half stays the player's */
	{
		hk_table t, back;

		shown(p, &t, &back, NULL);
		memcpy(t.key, back.key, sizeof t.key);
		hks_put(p->scope, p->s ? p->s->tag : NULL, p->file, &t);
	}
	send(p);
}

static void guide_open(app *a, hk_page *p);

static menu_result key(app *a, void *ctx, in_button k, int sel)
{
	hk_page *p = ctx;
	const int id = sel >= 0 && sel < p->n ? p->ids[sel] : -1;
	const bool side = k == IN_LEFT || k == IN_RIGHT;

	if (id < 0 || (!side && k != IN_ACCEPT)) return MENU_STAY;
	if (id == HKR_GUIDE) {
		if (!side) guide_open(a, p);
		return MENU_STAY;
	}
	/* The option rows step on Left and Right alone: A opens their list,
	 * the runner's (menu_choose), and comes back as those steps */
	if (!side && (id == HKR_MK_BUTTON || id == HKR_MK_HOLD || id == HKR_SCOPE || p->speed))
		return MENU_STAY;
	if (id == HKR_MK_BUTTON) {
		const mb_choice c = mb_step(plat_profile(), mk_menu_button(), k == IN_LEFT ? -1 : 1);

		mk_set_menu_button(c);
		fprintf(stderr, "hotkeys: MENU Button %s\n", mb_word(c));
		return MENU_STAY;
	}
	if (id == HKR_MK_HOLD) {
		mk_table t = *mk_now();

		t.hold_ms = mk_hold_step(t.hold_ms, k == IN_LEFT ? -1 : 1);
		mk_put(&t);
		return MENU_STAY;
	}
	if (!side && (id == HKR_MK_SHOT || id == HKR_MK_LOCK)) {
		const mk_act m = id == HKR_MK_SHOT ? MK_SHOT : MK_LOCK;
		int got = capture_menu(a, p, m);

		if (got >= 0 && a->running) mk_take_key(a, p, m, got);
		return MENU_STAY;
	}
	if (id == HKR_SCOPE) {
		const int d = k == IN_LEFT ? -1 : 1;

		p->scope = (hks_scope)((p->scope + 3 + d) % 3);
		return MENU_STAY;
	}
	if (speed_step(p, id, k == IN_LEFT ? -1 : 1)) return MENU_STAY;
	if (side) return MENU_STAY;
	if (id == HKR_RESET) {
		bool own;
		hk_table t, back;

		shown(p, &t, &back, &own);
		if (own && !hk_keys_equal(&t, &back)) reset_ask(a, p);
		return MENU_STAY;
	}
	if (id == HKR_ALL) {
		game_controls_pages(a, p->over, p->over_ctx);
		return MENU_STAY;
	}
	if (id >= 0 && id < HK_ACTS) {
		hk_table t, back;
		int got = capture(a, p, (hk_act)id), other;

		if (got < 0 || !a->running) return MENU_STAY;
		shown(p, &t, &back, NULL);
		if (t.key[id] == got) return MENU_STAY;
		other = hk_act_on(&t, got, id);
		/* One action a chord: a clash offers the swap, the cursor on Cancel */
		if (other >= 0) {
			if (!ask_swap(a, p, &t, (hk_act)id, got, other)) return MENU_STAY;
			hk_swap(&t, (hk_act)id, got);
		} else {
			hk_set(&t, (hk_act)id, got);
		}
		hks_put(p->scope, p->s ? p->s->tag : NULL, p->file, &t);
		send(p);
	}
	return MENU_STAY;
}

static void page_init(hk_page *p, app *a, const menu_style *over, void *ctx, const system_cfg *s,
                      const char *file, const char *title, bool running)
{
	memset(p, 0, sizeof *p);
	p->a = a;
	p->s = s;
	p->file = file;
	p->title = title;
	p->running = running;
	p->over = over;
	p->over_ctx = ctx;
	/* In a game, This Game first, as the Controls tab opens on it */
	p->scope = s ? HKS_GAME : HKS_EVERY;
	/* The widest panel, as the lab drew it: a row's name and its keys side
	 * by side, and Home's line whole, in every language */
	p->st.fixed_w = menu_most_w();
	p->st.accent = over ? over->accent : MENU_ZYPEROS;
	p->st.follow_tint = over ? over->follow_tint : false;
	p->st.backdrop = backdrop;
	p->st.on_power = power;
	p->st.sound = p->sound;
	p->st.vcolors = p->vcol;
	p->st.at = at_row;
	p->st.pin_foot = true;
	p->st.choices = p->choice;
}

static void guide_open(app *a, hk_page *p)
{
	hk_page g;

	page_init(&g, a, p->over, p->over_ctx, p->s, p->file, p->title, p->running);
	g.scope = p->scope;
	g.speed = true;
	menu_run(a, &g.st, guide_build, guide_key, &g);
}

void hotkeys_screen(app *a)
{
	hk_page p;

	page_init(&p, a, NULL, NULL, NULL, NULL, NULL, false);
	menu_run(a, &p.st, build, key, &p);
}

void hotkeys_ingame(app *a, const menu_style *over, void *ctx, const system_cfg *s,
                    const char *file, const char *title, bool running)
{
	hk_page p;

	page_init(&p, a, over, ctx, s, file, title, running);
	menu_run(a, &p.st, build, key, &p);
}

void speed_screen(app *a)
{
	hk_page p;

	page_init(&p, a, NULL, NULL, NULL, NULL, NULL, false);
	p.speed = true;
	menu_run(a, &p.st, build, key, &p);
}

void speed_ingame(app *a, const menu_style *over, void *ctx, const system_cfg *s,
                  const char *file, const char *title, bool running)
{
	hk_page p;

	page_init(&p, a, over, ctx, s, file, title, running);
	p.speed = true;
	menu_run(a, &p.st, build, key, &p);
}

void hotkeys_shot(app *a, const system_cfg *s, const char *file, int sel, int capture_at, int k,
                  int ask, int scope)
{
	static menu_row rows[HKR_MAX];
	static hk_page p;
	const char *heading;
	int n;

	page_init(&p, a, NULL, NULL, s, file, file, false);
	if (s && scope >= 0 && scope <= HKS_GAME) p.scope = (hks_scope)scope;
	/* A row of Rewind and Speed's is that list; Applies To's is Hotkeys' */
	p.speed = sel >= HKR_FF_SPEED;
	n = sel >= HKR_G_REWIND ? guide_build(&p, rows, HKR_MAX, &heading) : build(&p, rows, HKR_MAX, &heading);
	if (capture_at) {
		g_cap.sel = capture_at == 2;
		g_cap.key = capture_at == 2 ? k : -1;
		/* A MENU chord's row's capture (sel its row's id) */
		g_cap.menu = sel == HKR_MK_SHOT || sel == HKR_MK_LOCK;
		if (g_cap.menu) capture_draw_as(a, &p, mk_label(sel == HKR_MK_SHOT ? MK_SHOT : MK_LOCK), 1.0f);
		else capture_draw(a, &p, sel >= 0 && sel < HK_ACTS ? (hk_act)sel : HK_SAVE, 1.0f);
		g_cap.menu = false;
		return;
	}
	if (ask == 2 || ask == 3) {
		/* Reset Hotkeys' question for the scope shown (2), or Reset
		 * Game's over the game (3) */
		char q[CFG_STR * 3];
		cq_id which = ask == 3 ? CQ_GAME_RESET
		            : p.scope == HKS_GAME && s ? CQ_HOTKEYS_RESET_GAME
		            : p.scope == HKS_SYSTEM && s ? CQ_HOTKEYS_RESET_SYSTEM : CQ_HOTKEYS_RESET_EVERY;

		cq_text(which, q, sizeof q, s ? s->name : "", file ? file : "");
		backdrop(a, &p, 1.0f);
		confirm_preview(a, which, q);
		return;
	}
	if (ask == 1 && (sel == HKR_MK_SHOT || sel == HKR_MK_LOCK)) {
		/* A MENU chord given the other's key (--hk-key) */
		const mk_act m = sel == HKR_MK_SHOT ? MK_SHOT : MK_LOCK;
		mk_table t;
		char q[320];

		mk_default(&t);
		mk_swap_text(&t, m, t.key[m == MK_SHOT ? MK_LOCK : MK_SHOT], m == MK_SHOT ? MK_LOCK : MK_SHOT,
		             q, sizeof q);
		backdrop(a, &p, 1.0f);
		confirm_preview(a, CQ_HOTKEYS_SWAP, q);
		return;
	}
	if (ask) {
		hk_table t, back;
		char q[320], chord[24], was[24];
		int other;
		const hk_act act = sel >= 0 && sel < HK_ACTS ? (hk_act)sel : HK_SAVE;
		shown(&p, &t, &back, NULL);
		other = hk_act_on(&t, k, act);
		if (other < 0) other = HK_FFWD;
		snprintf(chord, sizeof chord, "SELECT+%s", hk_key_name(k));
		hk_chord(&t, act, was, sizeof was);
		cq_text(CQ_HOTKEYS_SWAP, q, sizeof q, chord, T(ACT_LABEL[act]), T(ACT_LABEL[other]),
		        was[0] ? was : T(S_HOTKEYS_NONE));
		backdrop(a, &p, 1.0f);
		confirm_preview(a, CQ_HOTKEYS_SWAP, q);
		return;
	}
	{
		int i = 0;

		/* the row whose id is sel's place in the list */
		for (i = 0; i < n && p.ids[i] != sel; i++) ;
		if (i >= n) i = 0;
		if (!rows[i].live) i = menu_step_sel(rows, n, i, +1);
		foot_for(&p, p.ids[i]);
		backdrop(a, &p, 1.0f);
		menu_draw_styled(a, &p.st, heading, rows, n, i);
	}
}

/* --rows-report (tools/menu-rows-check.py): MENU > System > Hotkeys' rows and
 * Rewind and Speed's, and a game's, with Applies To, on the first system's shelf */
void hotkeys_rows_report(app *a)
{
	static menu_row rows[HKR_MAX];
	static hk_page p;
	const char *heading;
	int n;

	page_init(&p, a, NULL, NULL, NULL, NULL, NULL, false);
	n = build(&p, rows, HKR_MAX, &heading);
	menu_rows_print("hotkeys", rows, n, p.sound, p.choice);
	page_init(&p, a, NULL, NULL, NULL, NULL, NULL, false);
	p.speed = true;
	n = build(&p, rows, HKR_MAX, &heading);
	menu_rows_print("speed", rows, n, p.sound, p.choice);
	if (a->sys.count > 0) {
		page_init(&p, a, NULL, NULL, &a->sys.systems[0], "game.bin", "Game", false);
		n = build(&p, rows, HKR_MAX, &heading);
		menu_rows_print("hotkeys-game", rows, n, p.sound, p.choice);
		page_init(&p, a, NULL, NULL, &a->sys.systems[0], "game.bin", "Game", false);
		p.speed = true;
		n = build(&p, rows, HKR_MAX, &heading);
		menu_rows_print("speed-game", rows, n, p.sound, p.choice);
	}
}
