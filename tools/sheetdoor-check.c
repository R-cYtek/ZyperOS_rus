/* SPDX-License-Identifier: GPL-3.0-only */
/* Quick Settings' door (src/sheetdoor.h) and the recording it can begin
 * (src/record_begin.c), on their own rules: where SELECT is the sheet and
 * where MP4, POWER's way from the sheet by what it is over, how its caller
 * goes on, SELECT in MP4, and SETREC begin=1 over a paused game alone. No
 * window. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../src/ctl_channel.h"
#include "../src/framegrab.h"
#include "../src/platform.h"
#include "../src/menukeys_screen.h"
#include "../src/private.h"
#include "../src/quick.h"
#include "../src/record.h"
#include "../src/sheetdoor.h"
#include "../src/sysrec_screen.h"
#include "../src/uisound.h"

static int checks, fails;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("  FAIL %s\n", what);
	}
}

/* ---- the launcher round it ---- */
bool g_port_menu, g_ctl_close_menu, g_message_stopped, g_menu_closing;
ctl_game_state g_ctl_game;
volatile sig_atomic_t want_quit;
static int mp4s, offs, rules, flushes, held, failed;
static bool mp4_gone, pressed, screen_can, own_can, own_runs, screen_runs, deaf, old;
static void *rule_ctx;
static char sent[64];

static bool mp4_is_up;
static const menu_style *message_st, *message_seen;   /* what a message is over: now, and as the sheet was up */
bool mp4_up(void) { return mp4_is_up; }
message_under message_over(const menu_style *st, void *ctx)
{
	const message_under was = { message_st, NULL };

	if (st) message_st = st;
	return was;
}
void message_back(message_under was) { message_st = was.st; }
static const menu_style *mp4_over;
static void *mp4_ctx;
static bool mp4_select_on;           /* SELECT is pressed in the MP4 that opens */
static void in_mp4(app *a);
bool mp4_open(app *a, const menu_style *over, void *ctx)
{
	mp4s++;
	mp4_over = over;
	mp4_ctx = ctx;
	if (mp4_select_on) in_mp4(a);
	return mp4_gone;
}
static int mp4_offs;
void mp4_power(app *a) { mp4_offs++; mp4_gone = true; }
/* The menu's rule where the page has none (src/menu_runner.c), the handheld
 * off at home: check-port-menu has the port's menu */
void panel_power(app *a) { offs++; }
static SDL_Surface *shown;           /* the frame that went up since it was asked for */
static bool frame_asked, frame_there, frame_secret, tex_no;
static int shelves, copies, marks, frees, drops;
void mk_frame_ask(void) { frame_asked = true; frame_there = false; }
bool mk_frame_there(void) { return frame_there; }
SDL_Surface *mk_frame_take(bool *secret) { *secret = frame_secret; frame_there = false; return shown; }
void mk_frame_drop(void) { drops++; frame_there = false; }
void draw_shelf(app *a) { shelves++; }
void private_mark(void) { marks++; }
SDL_Texture *SDL_CreateTextureFromSurface(SDL_Renderer *r, SDL_Surface *s) { return tex_no ? NULL : (SDL_Texture *)s; }
int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m) { return 0; }
int SDL_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *s, const SDL_Rect *d) { copies++; return 0; }
static SDL_Surface *freed;
static SDL_Surface twins[2];         /* the copies of a frame that several asked for */
static int ntwins;
void SDL_FreeSurface(SDL_Surface *s) { frees++; freed = s; }
SDL_Surface *SDL_DuplicateSurface(SDL_Surface *s) { return &twins[ntwins++]; }
void SDL_DestroyTexture(SDL_Texture *t) { frees++; }
static int idles;
void game_idle_say(const app *a) { idles++; }
static unsigned presses;
static int denies;
unsigned plat_presses(void) { return presses; }
void uisound_play(ds_sound s) { denies += s == DS_SOUND_DENY; }
bool plat_run_power_pressed(void) { return pressed; }
void plat_input_flush(void) { flushes++; }
static int opened_menu;              /* the sheet's openings that kept what came after MENU */
void plat_input_open(bool menu) { menu ? (void)opened_menu++ : plat_input_flush(); }
bool sysrec_can(void) { return screen_can; }
void sysrec_held(void) { held++; }
bool record_runs(void) { return own_runs || screen_runs; }
bool record_games_can(void) { return own_can; }
bool sysrec_runs(void) { return screen_runs; }
long sysrec_ms(void) { return 4000; }
long plat_resident_rec_ms(void) { return own_runs ? 9000 : -1; }
void record_say_failed(void) { failed++; }
bool plat_resident_begins(void) { return !old; }

bool plat_resident_line(const char *fmt, ...)
{
	va_list ap;

	if (deaf) return false;
	va_start(ap, fmt);
	vsnprintf(sent, sizeof sent, fmt, ap);
	va_end(ap);
	return true;
}

static menu_result rule(app *a, void *ctx)
{
	rules++;
	rule_ctx = ctx;
	pressed = true;
	return MENU_DONE;
}

/* ---- a sheet ---- */
static enum { S_CLOSE, S_POWER, S_UNDER, S_REC, S_AGAIN, S_MENU, S_BOTH, S_QUIT, S_STOPPED, S_MP4, S_PAGE } does;
static int opens;
static sheet_where at;
static bool stale, said, ended, inside_stay, page_asks, over_menu;
static void press(in_button b);

static void sheet(app *a, sheet_where w)
{
	opens++;
	at = w;
	message_seen = message_st;
	over_menu = sheet_over_menu();
	stale = a->in.pressed[IN_SELECT];
	a->in.pressed[IN_ACCEPT] = true;
	switch (does) {
	case S_CLOSE: break;
	case S_POWER: sheet_power(a); break;
	case S_UNDER: sheet_under(a); break;
	case S_REC: said = record_begin(); break;
	case S_AGAIN: does = S_CLOSE; inside_stay = select_open(a, NULL, NULL) == SELECT_BACK; break;
	case S_PAGE:
		press(IN_SELECT);
		page_asks = select_now(a, false, NULL) || select_waits() || frame_asked;
		break;
	case S_MENU: g_menu_closing = true; break;
	case S_BOTH: sheet_close_menu(); break;
	case S_QUIT: a->in.quit_requested = true; break;
	case S_STOPPED: g_ctl_close_menu = true; break;
	case S_MP4: sheet_mp4(); break;
	}
	ended = sheet_ends(a);
}

static app a;

static select_end go(int what, const menu_style *over, void *ctx)
{
	does = what;
	opens = mp4s = offs = rules = flushes = held = failed = 0;
	g_menu_closing = g_ctl_close_menu = pressed = said = ended = false;
	rule_ctx = NULL;
	sent[0] = '\0';
	a.running = true;
	memset(&a.in, 0, sizeof a.in);
	a.in.pressed[IN_SELECT] = true;
	return select_open(&a, over, ctx);
}

static int unders;
static void under_game(app *a, void *ctx, float scrim) { unders += scrim == 0.0f; }
static void press(in_button b)
{
	memset(&a.in, 0, sizeof a.in);
	if (b < IN_COUNT) {
		a.in.pressed[b] = true;
		presses++;
	}
}

/* One of MP4's own screens as mp4_quick asks: SELECT, the frame it draws, and
 * the sheet, on which `mp4_does` happens */
static int mp4_does;
static bool mp4_denied, mp4_sheet;
static select_end mp4_end;
static sheet_asks mp4_asks;
static void in_mp4(app *a)
{
	const int before = opens;

	mp4_is_up = true;
	does = mp4_does;
	denies = 0;
	frame_asked = false;
	press(IN_SELECT);
	mp4_denied = select_now(a, false, NULL) || !select_waits() || !frame_asked || denies;
	frame_there = true;
	press(IN_COUNT);
	mp4_end = select_now(a, false, NULL) ? select_open(a, NULL, NULL) : SELECT_NOT;
	mp4_sheet = opens == before + 1;
	mp4_asks = sheet_mp4_asks();
	mp4_is_up = false;
}

/* SELECT, A on the song, and SELECT again in the MP4 that opened */
static select_end go_mp4(int what, const menu_style *over, void *ctx)
{
	select_end end;

	mp4_does = what;
	mp4_offs = 0;
	mp4_gone = false;
	mp4_select_on = true;
	end = go(S_MP4, over, ctx);
	mp4_select_on = mp4_gone = false;
	return end;
}

/* A frame read back is one surface for each who asked, and none is freed
 * under who keeps it: the screenshot, the lock and the sheet, in every set */
static void grabs(void)
{
	static SDL_Surface frame;
	int who;

	for (who = 0; who < 8; who++) {
		const bool shot = who & 1, lock = who & 2, sheet = who & 4;
		frame_grab g;
		int asked = shot + lock + sheet;
		char what[96];

		frees = ntwins = 0;
		freed = NULL;
		g = frame_grab_share(&frame, shot, lock, sheet);
		snprintf(what, sizeof what, "a frame for%s%s%s%s: each its own, %s", shot ? " the screenshot" : "", lock ? " the lock" : "",
		         sheet ? " the sheet" : "", asked ? "" : " nobody", asked ? "and nobody's freed" : "and it is freed");
		ck(!!g.shot == shot && !!g.lock == lock && !!g.sheet == sheet &&
		   (!g.shot || (g.shot != g.lock && g.shot != g.sheet)) && (!g.lock || g.lock != g.sheet) &&
		   ntwins == (asked ? asked - 1 : 0) && (asked ? !frees : frees == 1 && freed == &frame), what);
		frees = 0;
		g = frame_grab_share(NULL, shot, lock, sheet);
		ck(!g.shot && !g.lock && !g.sheet && !frees, "a frame that was not read: nothing for anybody");
	}
}

static void page_of(app *a, quick_where where) { (void)a; (void)where; }
static void on_home(void) { g_ctl_game.paused = g_port_menu = false; }
static void game(void) { g_ctl_game.paused = true; g_port_menu = false; }

int main(void)
{
	const menu_style over = { .on_power = rule };
	int mine;
	void *ctx;

	grabs();

	/* No door yet */
	on_home();
	ck(go(S_CLOSE, NULL, NULL) == SELECT_BACK && mp4s == 1 && !opens, "no door: SELECT is MP4");
	mp4_gone = true;
	ck(go(S_CLOSE, NULL, NULL) == SELECT_GONE, "no door: MP4's end is the caller's");
	mp4_gone = false;
	ck(!sheet_opens(SHEET_HOME) && !sheet_opens(SHEET_GAME) && !sheet_opens(SHEET_PORT), "no door: it opens nowhere");

	/* The first form: not over a game */
	sheet_door(sheet, false);
	ck(go(S_CLOSE, NULL, NULL) == SELECT_BACK && opens == 1 && !mp4s && at == SHEET_HOME, "on a screen: the sheet, not MP4");
	game();
	ck(!sheet_opens(SHEET_GAME) && !sheet_opens(SHEET_PORT), "without games: MENU+SELECT is not offered");
	ck(go(S_CLOSE, &over, &mine) == SELECT_BACK && !opens && mp4s == 1, "without games: MP4 in the in-game menu");

	/* The second */
	sheet_door(sheet, true);
	ck(sheet_opens(SHEET_GAME) && go(S_CLOSE, &over, &mine) == SELECT_BACK && opens == 1 && at == SHEET_GAME && !mp4s,
	   "with games: the sheet in the in-game menu");
	g_port_menu = true;
	ck(sheet_opens(SHEET_PORT) && go(S_CLOSE, &over, &mine) == SELECT_BACK && opens == 1 && at == SHEET_PORT && !mp4s,
	   "over a port: the sheet in its menu");
	ck(go(S_POWER, &over, &mine) == SELECT_GONE && !offs && rules == 1 && rule_ctx == &mine,
	   "POWER there: the menu's rule, which ends the port first");
	ck(go(S_MP4, &over, &mine) == SELECT_BACK && mp4s == 1 && mp4_over == &over, "its song there: MP4 over the port");

	/* In MP4, its screens and its menu: as anywhere */
	game();
	mp4_is_up = true;
	ck(go(S_CLOSE, &over, &mine) == SELECT_BACK && opens == 1 && !mp4s, "in MP4's own menu: the sheet");
	mp4_is_up = false;
	ck(go_mp4(S_CLOSE, &over, &mine) == SELECT_BACK && mp4s == 1 && !mp4_denied && mp4_sheet && mp4_end == SELECT_BACK &&
	   mp4_asks == SHEET_ASKS_NOTHING, "SELECT in the MP4 the sheet opened: the sheet over it, and back on MP4");
	ck(go_mp4(S_MP4, &over, &mine) == SELECT_BACK && mp4s == 1 && mp4_end == SELECT_RESUME && mp4_asks == SHEET_ASKS_NOW,
	   "its song there: Now Playing asked of MP4, whose menus close, and no second MP4");
	ck(go_mp4(S_POWER, &over, &mine) == SELECT_GONE && mp4_offs == 1 && !rules && !offs && mp4_end == SELECT_GONE,
	   "POWER there: by MP4's rule, which is the game's, and all closes");
	own_can = true;
	ck(go_mp4(S_REC, &over, &mine) == SELECT_RESUME && mp4_end == SELECT_RESUME && mp4_asks == SHEET_ASKS_CLOSE &&
	   sheet_mp4_asks() == SHEET_ASKS_NOTHING, "a game's recording begun there: MP4 closes, and the game goes on");
	own_can = false;
	on_home();
	ck(go_mp4(S_CLOSE, NULL, NULL) == SELECT_BACK && !mp4_denied && mp4_sheet, "and over the home");
	ck(go_mp4(S_POWER, NULL, NULL) == SELECT_GONE && mp4_offs == 1 && !offs, "with POWER by MP4's rule");
	ck(go(S_MP4, NULL, NULL) == SELECT_BACK && sheet_mp4_asks() == SHEET_ASKS_NOTHING, "the next MP4 is asked nothing");
	game();
	mp4_is_up = g_port_menu = true;
	press(IN_SELECT);
	frame_asked = false;
	ck(!select_now(&a, false, NULL) && frame_asked && go(S_CLOSE, NULL, NULL) == SELECT_BACK && opens == 1,
	   "in MP4 over a port: the sheet, as anywhere");
	frame_asked = false;
	mp4_is_up = g_port_menu = false;
	ck(go(S_CLOSE, &over, &mine) == SELECT_BACK && message_seen == &over && !message_st,
	   "a message the sheet shows is over the game, and none after it");

	/* Presses stay on their side */
	on_home();
	go(S_CLOSE, NULL, NULL);
	ck(!stale, "the SELECT that opened it is not the sheet's");
	ck(!a.in.pressed[IN_ACCEPT] && flushes == 2, "a press on it is not the caller's");

	/* POWER */
	ck(go(S_POWER, NULL, NULL) == SELECT_GONE && offs == 1 && !rules && ended, "POWER on a screen: off, and all closes");
	game();
	ck(go(S_POWER, &over, &mine) == SELECT_GONE && !offs && rules == 1 && rule_ctx == &mine && ended,
	   "POWER over a game: the game's rule, which stops it first");
	ck(go(S_CLOSE, &over, &mine) == SELECT_BACK && !ended, "and the next sheet starts afresh");
	ck(go(S_MP4, &over, &mine) == SELECT_BACK && mp4s == 1 && mp4_over == &over && mp4_ctx == &mine,
	   "the Song tile over a game: MP4 over it, with the game's rule for POWER");
	mp4_gone = true;
	ck(go(S_MP4, &over, &mine) == SELECT_GONE, "POWER in that MP4: the sheet and the menu under it go too");
	mp4_gone = false;
	ck(go(S_MP4, NULL, NULL) == SELECT_BACK && !mp4_over && !mp4_ctx, "on the home: MP4 as SELECT opens it there");
	ck(sheet_over(&ctx) == NULL && ctx == NULL, "nothing of the caller's is kept after it");

	/* What is under it: on the shelf at the press, on a page the pass after,
	 * over the frame the page drew */
	{
		static SDL_Surface page;
		const menu_style drawn = { .backdrop = under_game, .on_power = rule, .follow_tint = true };

		on_home();
		does = S_UNDER;
		press(IN_SELECT);
		ck(select_now(&a, true, NULL) && !frame_asked, "SELECT on the shelf opens at once, with no frame kept");
		ck(select_open(&a, NULL, NULL) == SELECT_BACK && shelves == 1 && !copies, "the shelf is drawn under it");
		press(IN_SELECT);
		a.in.pressed[IN_BACK] = a.in.pressed[IN_POWER] = true;
		ck(!select_now(&a, false, NULL) && frame_asked && select_waits(), "SELECT on a page asks for its frame first");
		ck(!a.in.pressed[IN_SELECT] && !a.in.pressed[IN_BACK] && a.in.pressed[IN_POWER],
		   "what was pressed with it is nobody's, but POWER");
		press(IN_COUNT);
		ck(!select_now(&a, false, NULL) && select_waits(), "no sheet before the frame is there");
		shown = &page;
		frame_there = frame_secret = true;
		ck(select_now(&a, false, NULL) && !select_waits(), "the sheet in the pass after it");
		copies = marks = frees = shelves = 0;
		ck(select_open(&a, NULL, NULL) == SELECT_BACK && copies == 1 && !shelves, "the page is under it, not the shelf");
		ck(marks == 1, "a page with a secret marks the sheet's frames");
		ck(frees == 2, "its picture goes with the sheet");
		copies = marks = shelves = 0;
		ck(select_open(&a, NULL, NULL) == SELECT_BACK && shelves == 1 && !copies && !marks, "the next sheet has none of it");
		press(IN_SELECT);
		select_now(&a, false, NULL);
		frame_there = true;
		press(IN_BACK);
		drops = 0;
		ck(!select_now(&a, false, NULL) && drops == 1 && !select_waits(), "B before it came down: B's, and no sheet");
		press(IN_COUNT);
		ck(!select_now(&a, false, NULL), "nor one later");
		/* B left the page before it asked again: the next page's pass,
		 * with nothing pressed, is not the old page's */
		press(IN_SELECT);
		select_now(&a, false, NULL);
		frame_there = true;
		press(IN_BACK);
		press(IN_COUNT);
		ck(!select_now(&a, false, NULL) && !select_waits() && !frame_there, "B took the page away: no sheet on the next one");
		press(IN_SELECT);
		select_now(&a, false, &drawn);
		frame_there = true;
		press(IN_COUNT);
		ck(!select_now(&a, false, &over) && !select_waits() && !frame_there, "a menu that closed by itself: none over the one under it");
		press(IN_SELECT);
		select_now(&a, false, NULL);
		frame_there = true;
		press(IN_COUNT);
		ck(!select_now(&a, true, NULL) && !select_waits() && !frame_there, "nor over the shelf");
		/* MENU again on a menu that has it: one pressed since is the
		 * sheet's own (plat_input_open), where SELECT's sheet empties
		 * the queue */
		{
			const menu_style twice = { .quick_menu = true };

			opened_menu = flushes = 0;
			press(IN_MENU);
			select_now(&a, false, &twice);
			frame_there = true;
			press(IN_COUNT);
			ck(select_now(&a, false, &twice) && select_open(&a, &twice, NULL) == SELECT_BACK &&
			   opened_menu == 1 && flushes == 1, "MENU's sheet keeps what was pressed since MENU was let go");
			press(IN_SELECT);
			select_now(&a, false, &twice);
			frame_there = true;
			press(IN_COUNT);
			ck(select_now(&a, false, &twice) && select_open(&a, &twice, NULL) == SELECT_BACK &&
			   opened_menu == 1 && flushes == 3, "SELECT's after it keeps nothing");
			/* A third MENU before the page's frame came: what it does
			 * on the sheet, both closed, and not the sheet once more */
			press(IN_MENU);
			ck(sheet_menu_press(&a, &twice) && !select_now(&a, false, &twice) && select_waits(), "MENU on the menu asks for the sheet");
			press(IN_MENU);
			ck(!sheet_menu_press(&a, &twice), "MENU again before it is up is the menu's way out");
			press(IN_BACK);      /* the menu gone, opened again, and MENU at once */
			press(IN_MENU);
			ck(sheet_menu_press(&a, &twice), "in the next menu it asks for the sheet");
			press(IN_COUNT);
			ck(!select_now(&a, false, NULL) && !select_waits(), "nothing of it left");
		}
		/* A picture nobody took: MENU+SELECT in a game is over the game */
		game();
		frame_there = true;
		copies = unders = 0;
		ck(sheet_open(&a, &drawn, &mine) == SELECT_BACK && unders == 1 && !copies && !frame_there,
		   "a page's old picture is never under the next sheet");
		on_home();
		frame_asked = false;
		denies = 0;
		does = S_PAGE;
		press(IN_SELECT);
		ck(sheet_open(&a, NULL, NULL) == SELECT_BACK && !page_asks && denies == 1 && !frame_asked,
		   "SELECT on a page of the sheet: denied, and no picture kept");
		does = S_UNDER;
		press(IN_SELECT);
		select_now(&a, false, NULL);
		frame_there = tex_no = true;
		press(IN_COUNT);
		shelves = 0;
		ck(select_now(&a, false, NULL) && select_open(&a, NULL, NULL) == SELECT_BACK && shelves == 1,
		   "a frame that could not be kept: the shelf");
		tex_no = false;
		game();
		unders = 0;
		ck(sheet_open(&a, &drawn, &mine) == SELECT_BACK && unders == 1, "over a game its own frame, as MENU+SELECT opens it");
		/* game_sheet supplies a backdrop and power rule without opening a menu. */
		does = S_BOTH;
		ck(sheet_open(&a, &drawn, &mine) == SELECT_BACK && !over_menu,
		   "MENU over just a paused frame has no menu to close");
		does = S_POWER;
		rule_ctx = NULL;
		ck(sheet_open(&a, &drawn, &mine) == SELECT_GONE && !over_menu && rule_ctx == &mine,
		   "the direct shortcut keeps the game's POWER rule and context");
		frame_asked = false;
		sheet_door(sheet, false);
		press(IN_SELECT);
		ck(select_now(&a, false, NULL) && !frame_asked, "where SELECT is MP4: at once, with no frame kept");
		sheet_door(sheet, true);
		on_home();
	}

	/* Auto Off changed on it */
	idles = 0;
	game();
	sheet_auto_off(&a);
	ck(idles == 1, "Auto Off changed over a game: the game is told");
	on_home();
	sheet_auto_off(&a);
	g_port_menu = true;
	sheet_auto_off(&a);
	ck(idles == 1, "on the home and over a port there is no game to tell");
	on_home();

	/* X on a tile */
	{
		const quick_tile plain = { .details = page_of }, knows = { .details = page_of, .page_over_game = true };

		ck(quick_page_of(&plain, QUICK_AT_HOME) == page_of, "X on a tile opens its page");
		ck(!quick_page_of(&plain, QUICK_OVER_GAME) && !quick_page_of(&plain, QUICK_OVER_PORT),
		   "over a game a tile whose page does not know one has none");
		ck(quick_page_of(&knows, QUICK_OVER_GAME) == page_of, "one that says its page knows a game has it");
	}

	/* Ends from outside */
	ck(go(S_QUIT, &over, &mine) == SELECT_GONE && ended && !a.running, "the launcher quits: the sheet goes");
	ck(go(S_STOPPED, &over, &mine) == SELECT_GONE && ended, "the game is stopped from outside: the sheet goes");
	on_home();
	does = S_CLOSE;
	go(S_CLOSE, NULL, NULL);
	pressed = true;
	ck(select_open(&a, NULL, NULL) == SELECT_BACK, "on the home, a POWER that ended the last game ends nothing");
	pressed = false;

	/* A real release on the first menu, never a held key, a chord, or
	 * MENU on a child. A direct opening has no parent menu to dismiss. */
	{
		const menu_style root = { .quick_menu = true };

		press(IN_COUNT);
		a.in.held[IN_MENU] = true;
		ck(!sheet_menu_press(&a, &root), "holding MENU cannot open a second layer");
		press(IN_MENU);
		ck(sheet_menu_press(&a, &root) && !sheet_menu_press(&a, &over) && !sheet_menu_press(&a, NULL),
		   "only a first menu accepts MENU as a sheet request");
		a.in.pressed[IN_BACK] = true;
		ck(!sheet_menu_press(&a, &root), "Back wins over a simultaneous MENU");
		ck(go(S_BOTH, &root, &mine) == SELECT_RESUME && over_menu, "MENU closes both");
		ck(!sheet_over_menu(), "no menu claim after the sheet leaves");
		ck(go(S_CLOSE, &root, &mine) == SELECT_BACK, "the next sheet has a fresh exit");
		ck(go(S_BOTH, NULL, NULL) == SELECT_BACK && !over_menu, "MENU on a direct sheet returns to its page");
	}

	/* The menu under it */
	ck(go(S_MENU, NULL, NULL) == SELECT_BACK && !g_menu_closing, "MENU on a page of it leaves the menu under it open");
	ck(go(S_AGAIN, NULL, NULL) == SELECT_BACK && opens == 1 && inside_stay && !mp4s, "SELECT on a page of it opens no second one");

	/* A recording */
	long ms = 0;

	ck(!record_now(&ms) && ms == -1, "none runs on the home: no time to show");
	screen_runs = true;
	ck(record_now(&ms) && ms == 4000, "the whole screen's runs: its own time");
	screen_runs = false;
	screen_can = true;
	ck(record_can_here() && go(S_REC, NULL, NULL) == SELECT_BACK && said && held == 1 && !sent[0],
	   "on a screen: the whole screen's, at once, the menu stays");
	screen_runs = true;
	ck(go(S_REC, NULL, NULL) == SELECT_BACK && !said && !held, "one runs: no second, and it is not ended");
	screen_runs = screen_can = false;
	ck(!record_can_here() && go(S_REC, NULL, NULL) == SELECT_BACK && !said && !held, "none can be made: nothing");
	own_can = true;
	ck(!record_can_here(), "a game's encoder is no use on the home");
	game();
	ck(record_can_here() && go(S_REC, &over, &mine) == SELECT_RESUME && said && !held && !strcmp(sent, "SETREC\tbegin=1"),
	   "over a game: Diatom's to begin, and the game goes on");
	ck(go(S_CLOSE, &over, &mine) == SELECT_BACK, "said once: the next sheet leaves the menu open");
	own_runs = true;
	ck(record_now(&ms) && ms == 9000, "the game's own runs: the time Diatom says");
	ck(go(S_REC, &over, &mine) == SELECT_BACK && !said && !sent[0], "the game's own runs: no second");
	own_runs = own_can = false;
	screen_can = true;
	ck(record_can_here() && go(S_REC, &over, &mine) == SELECT_RESUME && !strcmp(sent, "SETREC\tbegin=1") && !held,
	   "a game recorded with the whole screen: asked of Diatom too, not begun over the pause");
	deaf = true;
	ck(go(S_REC, &over, &mine) == SELECT_BACK && !said && failed == 1, "Diatom gone: nothing waits, and that is said");
	deaf = false;
	old = true;
	ck(go(S_REC, &over, &mine) == SELECT_BACK && !said && !sent[0] && failed == 1,
	   "a Diatom from before begin=1: not asked, and that is said");
	old = false;
	g_port_menu = true;
	held = 0;
	sent[0] = '\0';
	ck(!record_port_asked(), "nothing was asked of portkeys yet");
	ck(record_can_here() && record_begin() && !held && !sent[0] && record_port_asked(),
	   "over a port: portkeys begins it as the port goes on, not the launcher nor Diatom");
	ck(record_waits() && !record_waits(), "the menu ends for it once");
	screen_can = false;
	ck(!record_can_here() && !record_begin(), "a card without the recorder: not over a port either");

	printf("sheetdoor: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
