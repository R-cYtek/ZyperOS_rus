/* SPDX-License-Identifier: GPL-3.0-only */
/* The Player 2 page. See p2panel.h; the code's tile, the line over it and
 * the column beside it are Wi-Fi File Transfer's (src/hotpanel.c, DESIGN.md
 * 11.16), on a panel over the paused game as the in-game menu's pages are
 * (11.3), its top the choice of who plays player 2 (11.43). */
#include <stdio.h>
#include <string.h>

#include "config.h"   /* CFG_NO_COLOR: the neutral light */
#include "design.h"
#include "ds/glyph.h"
#include "ds/panel.h"
#include "hotpanel.h"
#include "keyhints.h"
#include "keyhints_draw.h"
#include "p2panel.h"
#include "platform.h"
#include "tourdevice.h"   /* the handheld, and the friend's phone or computer */
#include "ui.h"

/* The panel's air and its gaps, on the grid. The code is 9 units a module:
 * the Wi-Fi's code (version 3, 29 modules, four of light each side) is 333
 * units, 4.1 cm on the Pixel 2, which a phone reads from arm's length, and
 * the panel with it and a line of two over it fits between the status
 * corner's row and the screen's foot. */
#define P2P_PAD      (4 * DS_GRID)
#define P2P_GAP      (2 * DS_GRID)
#define P2P_MODULE   9
#define P2P_COL_GAP  (6 * DS_GRID)       /* between the code and the column */
#define P2P_W_CODE   944                 /* with the code: the screen less 40 a side */
#define P2P_W        DS_PANEL_W          /* one column */
#define P2P_TOP      96                  /* a grid step under the status corner's row */
#define P2P_FOOT     24                  /* off the screen's foot */
#define P2P_HOW_LINES 2                  /* the line under the top, always room for two */
#define P2P_ADDR_LINES 2
#define P2P_COL_LINES 4                  /* the column's sentence, and the small one */
/* The code's square with no code: a version 3 code's, the Wi-Fi's and the
 * network's (29 modules and four of light each side), so the panel is the
 * same size whatever the cursor is on */
#define P2P_SIDE     ((29 + 2 * 4) * P2P_MODULE)
/* The choices at the top: slabs a row's height in **menu** type, their
 * corners a row's, a step of air between them, each with this much air
 * each side of its word (less, then **meta** type, where a language's words
 * are long), and the tick of the one in force after its word */
#define P2P_CH_H      (8 * DS_GRID)
#define P2P_CH_GAP    (2 * DS_GRID)
#define P2P_CH_AIR    (3 * DS_GRID + DS_GRID / 2)
#define P2P_CH_AIR_MIN (2 * DS_GRID)
#define P2P_CH_TICK   34
#define P2P_CH_TICK_GAP DS_GRID

/* Where everything goes, worked out once for the rect and the drawing */
typedef struct {
	SDL_Rect panel;
	bool     code;                      /* a code to draw (else the picture) */
	ui_font_role role;                  /* the line's and the players' */
	int      side, code_y, col_x, room;   /* room: the column's width */
	int      head_y, rule_y, how_y, net_y, pass_y, addr_y, who_y, who_step, rule2_y, legend_cy;
	char     how[P2P_HOW_LINES][LB_LINE];
	int      nhow;
	char     addr[P2P_ADDR_LINES][LB_LINE];
	int      naddr;
	/* With no code, the column's sentence and the small one under it */
	char     big[P2P_COL_LINES][LB_LINE], small[P2P_COL_LINES][LB_LINE];
	int      nbig, nsmall, big_y, small_y;
	/* The choices: each slab's x (from the panel's left) and width, in
	 * the type and with the air that fit */
	int      ch_x[P2PANEL_CHOICES], ch_w[P2PANEL_CHOICES];
	ui_font_role ch_role;
	int      ch_tick;
} p2p_geom;

/* The choices' slabs, side by side across the panel's inner width, so the
 * row's ends are the rule's, the line's and the body's: each word with
 * P2P_CH_AIR each side at least and the tick after the one in force, in
 * **menu**; where that is too wide, the air less down to P2P_CH_AIR_MIN,
 * then the words in **meta** with the tick to match. The row's room left
 * over goes to the slabs: all one width where every word fits that width,
 * else to each the same more */
static void choices_geom(const p2panel *p, int w, p2p_geom *g)
{
	static const ui_font_role roles[2] = { UI_F_MENU, UI_F_META };
	const int inner = w - 2 * P2P_PAD;
	int r, i, words, tick, air = P2P_CH_AIR, x;

	g->ch_role = UI_F_MENU;
	g->ch_tick = P2P_CH_TICK;
	if (p->nchoice <= 0) return;
	for (r = 0; r < 2; r++) {
		TTF_Font *f = ui_font(roles[r]);

		tick = r ? P2P_CH_TICK * ui_font_line(UI_F_META) / ui_font_line(UI_F_MENU) : P2P_CH_TICK;
		for (i = 0, words = 0; i < p->nchoice; i++)
			words += ui_text_width(f, p->choice[i] ? p->choice[i] : "") +
			         (i == p->chosen ? tick + P2P_CH_TICK_GAP : 0);
		words += (p->nchoice - 1) * P2P_CH_GAP;
		air = (inner - words) / (2 * p->nchoice);
		if (air > P2P_CH_AIR) air = P2P_CH_AIR;
		g->ch_role = roles[r];
		g->ch_tick = tick;
		if (air >= P2P_CH_AIR_MIN) break;
	}
	if (air < 0) air = 0;
	{
		TTF_Font *f = ui_font(g->ch_role);
		const int room = inner - (p->nchoice - 1) * P2P_CH_GAP, even = room / p->nchoice;
		int total = 0, widest = 0, more;

		for (i = 0; i < p->nchoice; i++) {
			g->ch_w[i] = ui_text_width(f, p->choice[i] ? p->choice[i] : "") + 2 * air +
			             (i == p->chosen ? g->ch_tick + P2P_CH_TICK_GAP : 0);
			total += g->ch_w[i];
			if (g->ch_w[i] > widest) widest = g->ch_w[i];
		}
		more = room > total ? (room - total) / p->nchoice : 0;
		for (i = 0; i < p->nchoice; i++)
			g->ch_w[i] = widest <= even ? even : g->ch_w[i] + more;
		/* What the division leaves goes to the last, so the row ends where
		 * the rule does */
		for (i = 0, total = 0; i < p->nchoice; i++) total += g->ch_w[i];
		if (total < room) g->ch_w[p->nchoice - 1] += room - total;
		x = P2P_PAD;
		for (i = 0; i < p->nchoice; i++) {
			g->ch_x[i] = x;
			x += g->ch_w[i] + P2P_CH_GAP;
		}
	}
}

static void geom(const p2panel *p, p2p_geom *g)
{
	const int meta = ui_font_line(UI_F_META), menu = ui_font_line(UI_F_MENU);
	int y, line, inner, col_h, body_h;

	memset(g, 0, sizeof *g);
	g->code = p->qr && p->qr[0];
	/* Always the code's size, the code or not (p2panel.h) */
	g->panel.w = P2P_W_CODE;
	inner = g->panel.w - 2 * P2P_PAD;
	g->role = UI_F_META;
	line = ui_font_line(g->role);
	g->nhow = p->how && *p->how
	        ? ui_balance_lines(ui_font(g->role), p->how, inner, P2P_HOW_LINES, g->how)
	        : 0;
	if (g->nhow > 1) ui_fit_drawn(p->how);    /* drawn in lines, said whole to the host's check */
	g->who_step = line * 3 / 2;
	choices_geom(p, g->panel.w, g);

	/* Offsets from the panel's top first: the choices' row (or the
	 * heading) as far in from the top as the body is from the sides */
	g->head_y = P2P_PAD;
	g->rule_y = g->head_y + (p->nchoice > 0 ? P2P_CH_H : ui_font_line(UI_F_LABEL)) + P2P_GAP;
	y = g->rule_y + DS_RULE + P2P_GAP;
	/* Room for the line's two, whatever it says, so nothing under it moves
	 * as the cursor goes from a choice to the next; a line of one in the
	 * middle of that room, as far from the rule as from the body */
	g->how_y = y + (P2P_HOW_LINES - (g->nhow ? g->nhow : P2P_HOW_LINES)) * line / 2;
	y += P2P_HOW_LINES * line + P2P_GAP;
	g->side = g->code ? hotpanel_code_side(p->qr, P2P_MODULE) : P2P_SIDE;
	g->code_y = y;
	g->col_x = P2P_PAD + g->side + P2P_COL_GAP;
	g->room = g->panel.w - P2P_PAD - g->col_x;
	if (g->code) {
		/* Beside the code the network and its password (or the game's
		 * PIN, at title size), as the hot panel's entries (what it is in
		 * **meta**, the value at menu size), the address under them in
		 * **meta**, and the players at the column's foot */
		g->net_y = y;
		g->pass_y = g->net_y + meta + menu + P2P_GAP;
		g->addr_y = g->pass_y + meta + (p->pass_big ? ui_font_line(UI_F_TITLE) : menu) + P2P_GAP;
		/* The address on two lines when one is too narrow for it: the
		 * network's can be 192.168.100.200, wider than the hotspot's
		 * 10.42.1.1, and a friend types it, so it never slides */
		g->naddr = p->addr && *p->addr
		         ? ui_balance_lines(ui_font(UI_F_META), p->addr, g->room, P2P_ADDR_LINES, g->addr)
		         : 0;
		if (g->naddr > 1) ui_fit_drawn(p->addr);
		col_h = g->addr_y + g->naddr * meta - y + P2P_GAP + p->nwho * g->who_step;
	} else {
		/* Beside the picture the sentence in **menu**, the small one under
		 * it in **meta**, and the players at the foot */
		g->nbig = p->col_big && *p->col_big
		        ? ui_balance_lines(ui_font(UI_F_MENU), p->col_big, g->room, P2P_COL_LINES, g->big)
		        : 0;
		if (g->nbig > 1) ui_fit_drawn(p->col_big);
		g->nsmall = p->col_small && *p->col_small
		          ? ui_balance_lines(ui_font(UI_F_META), p->col_small, g->room, P2P_COL_LINES, g->small)
		          : 0;
		if (g->nsmall > 1) ui_fit_drawn(p->col_small);
		g->big_y = y;
		g->small_y = y + g->nbig * menu + (g->nbig ? P2P_GAP : 0);
		col_h = g->small_y + g->nsmall * meta - y + (p->nwho ? P2P_GAP + p->nwho * g->who_step : 0);
		/* With no players under them, the two sentences in the middle of
		 * the picture's height, so the column and the tile share one middle */
		if (!p->nwho && col_h < g->side) {
			g->big_y += (g->side - col_h) / 2;
			g->small_y += (g->side - col_h) / 2;
		}
	}
	body_h = g->side > col_h ? g->side : col_h;
	g->who_y = y + body_h - p->nwho * g->who_step;
	g->rule2_y = y + body_h + P2P_GAP;
	g->legend_cy = g->rule2_y + DS_RULE + P2P_GAP + meta / 2 + DS_GRID / 2;
	g->panel.h = g->legend_cy + meta / 2 + P2P_PAD - DS_GRID;

	g->panel.x = (ZYPEROS_SCREEN_W - g->panel.w) / 2;
	g->panel.y = (ZYPEROS_SCREEN_H - g->panel.h) / 2;
	if (g->panel.y < P2P_TOP) g->panel.y = P2P_TOP;
	if (g->panel.y + g->panel.h > ZYPEROS_SCREEN_H - P2P_FOOT)
		g->panel.y = ZYPEROS_SCREEN_H - P2P_FOOT - g->panel.h;
	g->col_x += g->panel.x;
	g->head_y += g->panel.y;
	g->rule_y += g->panel.y;
	g->how_y += g->panel.y;
	g->code_y += g->panel.y;
	g->net_y += g->panel.y;
	g->pass_y += g->panel.y;
	g->addr_y += g->panel.y;
	g->big_y += g->panel.y;
	g->small_y += g->panel.y;
	g->who_y += g->panel.y;
	g->rule2_y += g->panel.y;
	g->legend_cy += g->panel.y;
}

SDL_Rect p2panel_rect(const p2panel *p)
{
	p2p_geom g;

	geom(p, &g);
	return g.panel;
}

/* One of the column's entries, as the hot panel's: what it is in **meta**
 * **text-dim**, and the value under it in **text** at menu size, or title
 * for the PIN; one wider than the column (a network's name of 32 letters)
 * slides, as the hot panel's does */
static void entry(SDL_Renderer *r, int x, int y, int room, const char *what, const char *value,
                  ui_font_role role)
{
	TTF_Font *fs = ui_font(UI_F_META), *fv = ui_font(role);
	int vy = ui_line_y(role, y + ui_font_line(UI_F_META));

	ui_text(r, fs, what ? what : "", x, ui_line_y(UI_F_META, y), -1, UI_TEXT_DIM);
	if (!value) value = "";
	if (ui_text_tabular_width(fv, value) <= room)
		ui_text_tabular(r, fv, value, x, vy, -1, UI_TEXT);
	else
		ui_text_marquee(r, fv, value, x, vy, room, SDL_GetTicks(), UI_TEXT);
}

/* ---- the pictures in the code's place ------------------------------------
 *
 * The handheld this runs on as the tutorial and the Controls tab draw it
 * (src/tourdevice.h, its own model), and beside it who plays player 2 in
 * the same art: a friend's phone, or on the cable a computer (td_peer).
 * Over each, on one row over them, its tag, "1P" and "2P" in
 * **accent-ink** when that player is played and **text-dim** when not; for
 * Same Buttons both tags over the one handheld and a curve from one to the
 * other. Between the handheld and the friend's device, the way they meet,
 * as it is: the Wi-Fi mark for a phone (on the network the handheld has
 * joined, or on the handheld's own Wi-Fi), the USB cable's cord from the
 * handheld's foot to the computer with the USB mark over it. With nothing
 * to start it over, the phone's screen is dark and the mark and its tag in
 * **text-dim**. The devices stand on one line, the tags and the devices
 * together in the middle of the tile, as large as the tile lets them, the friend's as tall as the
 * handheld (at their real sizes a phone is twice a Pixel 2's height). */

/* The tile's air round the drawing, the tags' row and the gap under it, the
 * room the mark between the two devices takes, how far each is turned
 * toward the other and how far both are tilted back */
#define PIC_AIR    (3 * DS_GRID)
#define PIC_LINK   (8 * DS_GRID)
#define PIC_MARK   (5 * DS_GRID)
#define PIC_TURN   18.0f
#define PIC_TILT   8.0f

static td_keep g_hand;

void p2panel_free(void)
{
	td_keep_free(&g_hand);
}

/* A player's tag, its middle at (cx, cy) */
static void pic_tag(SDL_Renderer *r, const char *tag, float cx, float cy, bool lit)
{
	TTF_Font *f = ui_font(UI_F_META);

	ui_text(r, f, tag, (int)(cx + 0.5f), ui_cap_y(f, (int)(cy + 0.5f)), 0,
	        ui_col(lit ? theme()->accent_ink : theme()->text_dim, 255));
}

/* Dots along a quadratic curve from p0 over c to p1, `d` across, every
 * `step` of t */
static void pic_curve(SDL_Renderer *r, float x0, float y0, float cx, float cy, float x1, float y1,
                      float d, int steps, SDL_Color col)
{
	int i;

	for (i = 0; i <= steps; i++) {
		float t = (float)i / (float)steps, m = 1.0f - t;
		float x = m * m * x0 + 2 * m * t * cx + t * t * x1;
		float y = m * m * y0 + 2 * m * t * cy + t * t * y1;
		SDL_Rect q = { (int)(x - d / 2 + 0.5f), (int)(y - d / 2 + 0.5f), (int)(d + 0.5f), (int)(d + 0.5f) };

		ui_round_rect(r, &q, (int)(d / 2 + 0.5f), col);
	}
}

static void pic_draw(SDL_Renderer *r, int tx, int ty, int side, p2pic pic, bool dim)
{
	const ds_theme *t = theme();
	const td_model *m = plat_profile()->model;
	const bool peer = pic == P2PIC_PHONE || pic == P2PIC_CABLE;
	const SDL_Color way = ui_col(dim ? t->text_dim : t->text_soft, 255), lit = ui_col(t->accent_ink, 255);
	const int line = ui_font_line(UI_F_META);
	/* The room the tags' row and the devices under it take, a step apart */
	const float zx = (float)(tx + PIC_AIR), zw = (float)(side - 2 * PIC_AIR);
	const float zh = (float)(side - 2 * PIC_AIR - line - 2 * DS_GRID);
	SDL_Rect tile = { tx, ty, side, side };
	SDL_FRect hb = { 0, 0, 0, 0 }, pb = { 0, 0, 0, 0 };
	td_pose hp;
	td_peer o;
	float s, gap, total, h, base, hx, tag_y, px = 0.0f;

	ui_round_rect(r, &tile, DS_RADIUS_ROW, ui_col(t->raised, 255));
	/* Each measured at one unit a millimetre about (0, 0), then sized and
	 * placed: its reach grows with its size about its middle */
	memset(&hp, 0, sizeof hp);
	hp.model = m;
	hp.scale = 1.0f;
	hp.deg = peer ? -PIC_TURN : (m ? m->front.deg : 0.0f);
	hp.pitch = PIC_TILT;
	hp.op = 1.0f;
	if (m) td_bounds(&hp, &hb);
	if (hb.w <= 0.0f || hb.h <= 0.0f) hb = (SDL_FRect){ 0, 0, 0, 0 };
	memset(&o, 0, sizeof o);
	if (peer) {
		o.kind = pic == P2PIC_CABLE ? TD_PEER_LAPTOP : TD_PEER_PHONE;
		o.scale = 1.0f;
		o.deg = PIC_TURN;
		o.pitch = o.kind == TD_PEER_LAPTOP ? 2.0f * PIC_TILT : PIC_TILT;
		o.on = !dim;
		td_peer_bounds(&o, &pb);
		/* As tall as the handheld, standing beside it (at their real
		 * sizes a phone is twice a Pixel 2's height), a laptop, wider, at
		 * three quarters of it */
		if (pb.h > 0.0f && hb.h > 0.0f) {
			o.scale = hb.h / pb.h * (o.kind == TD_PEER_LAPTOP ? 0.75f : 1.0f);
			td_peer_bounds(&o, &pb);
		}
	}
	gap = peer ? (float)PIC_LINK : 0.0f;
	total = hb.w + pb.w;
	h = hb.h > pb.h ? hb.h : pb.h;
	if (total <= 0.0f || h <= 0.0f) return;
	/* With one handheld its two tags stand over its two sides, half of
	 * each past them: the room for those halves comes off its width */
	if (!peer) {
		TTF_Font *f = ui_font(UI_F_META);
		const int w1 = ui_text_width(f, "1P"), w2 = ui_text_width(f, "2P");

		s = (zw - (float)(w1 > w2 ? w1 : w2)) / total;
	} else {
		s = (zw - gap) / total;
	}
	if (zh / h < s) s = zh / h;
	/* The tags, a row over the devices, and the line the devices stand on:
	 * the whole in the middle of the tile */
	tag_y = (float)ty + ((float)side - (line + 2 * DS_GRID + s * h)) / 2.0f + line / 2.0f;
	base = tag_y + line / 2.0f + 2 * DS_GRID + s * h;
	hx = zx + (zw - (s * total + gap)) / 2.0f;
	hp.scale = s;
	hp.cx = hx - s * hb.x;
	hp.cy = base - s * (hb.y + hb.h);
	if (m) {
		g_hand.box = tile;
		td_make(r, &g_hand, &hp);
		td_draw(r, &g_hand, &hp);
	}
	if (peer) {
		px = hx + s * hb.w + gap;
		o.scale *= s;
		o.cx = px - s * pb.x;
		o.cy = base - s * (pb.y + pb.h);
		td_peer_draw(r, &o);
	}
	if (!peer) {
		/* Both tags over the one handheld, over its two sides; Same
		 * Buttons' curve from one to the other */
		const float mid = hx + s * hb.w / 2.0f, q = s * hb.w / 2.0f;
		const int tw = ui_text_width(ui_font(UI_F_META), "2P");

		pic_tag(r, "1P", mid - q, tag_y, true);
		pic_tag(r, "2P", mid + q, tag_y, pic == P2PIC_SAME);
		if (pic == P2PIC_SAME)
			pic_curve(r, mid - q + tw / 2 + DS_GRID, tag_y, mid, tag_y - 2 * DS_GRID,
			          mid + q - tw / 2 - DS_GRID, tag_y, 4.0f, 32, lit);
		return;
	}
	pic_tag(r, "1P", hx + s * hb.w / 2.0f, tag_y, true);
	pic_tag(r, "2P", px + s * pb.w / 2.0f, tag_y, !dim);
	{
		/* The way between them, at the middle of the lower one's height */
		const float low = s * (hb.h < pb.h ? hb.h : pb.h), mx = hx + s * hb.w + gap / 2.0f;
		const float my = base - low / 2.0f;

		if (pic == P2PIC_CABLE) {
			/* The cord from the handheld's foot, under the gap, into the
			 * computer's side; the USB mark over it */
			const float x0 = hx + s * hb.w / 2.0f, x1 = px + DS_GRID;

			pic_curve(r, x0, base, mx, base + 3 * DS_GRID, x1, base - DS_GRID, 4.0f, 48, way);
			ui_glyph_draw(r, UI_GLYPH_USB, (int)(mx + 0.5f), (int)(my + 0.5f), PIC_MARK, way);
		} else {
			ui_glyph_draw(r, UI_GLYPH_WIFI, (int)(mx + 0.5f), (int)(my + 0.5f), PIC_MARK, way);
		}
	}
}

/* The choices at the top: raised slabs, the cursor's filled with **accent**
 * (gliding to it in **quick**, from where the fill was drawn last), the one
 * in force with the tick, one that cannot be taken in **text-dim** */
static struct { int cur; float x, w; unsigned at; float from_x, from_w; } g_fill = { -1, 0, 0, 0, 0, 0 };

static void choices_draw(SDL_Renderer *r, const p2panel *p, const p2p_geom *g)
{
	const ds_theme *t = theme();
	TTF_Font *f = ui_font(g->ch_role);
	const int top = g->panel.y + P2P_PAD, line = ui_font_line(g->ch_role);
	float fx, fw;
	int i;

	for (i = 0; i < p->nchoice; i++) {
		SDL_Rect q = { g->panel.x + g->ch_x[i], top, g->ch_w[i], P2P_CH_H };

		ui_round_rect(r, &q, DS_RADIUS_ROW, ui_col(t->raised, 255));
	}
	/* The fill: where the cursor is, gliding there from the last frame's */
	fx = (float)(g->panel.x + g->ch_x[p->cur]);
	fw = (float)g->ch_w[p->cur];
	{
		unsigned now = SDL_GetTicks();

		if (g_fill.cur != p->cur) {
			bool glide = g_fill.cur >= 0;

			g_fill.from_x = glide ? g_fill.x : fx;
			g_fill.from_w = glide ? g_fill.w : fw;
			g_fill.at = now;
			g_fill.cur = p->cur;
		}
		if (now - g_fill.at < DS_MS_QUICK) {
			float k = (float)(now - g_fill.at) / DS_MS_QUICK;

			k = 1.0f - (1.0f - k) * (1.0f - k) * (1.0f - k);   /* out, as the focus moves */
			fx = g_fill.from_x + (fx - g_fill.from_x) * k;
			fw = g_fill.from_w + (fw - g_fill.from_w) * k;
		}
		g_fill.x = fx;
		g_fill.w = fw;
	}
	{
		SDL_Rect q = { (int)(fx + 0.5f), top, (int)(fw + 0.5f), P2P_CH_H };

		ui_round_rect(r, &q, DS_RADIUS_ROW, ui_col(t->accent, 255));
	}
	for (i = 0; i < p->nchoice; i++) {
		const bool on = i == p->cur;
		SDL_Color c = on ? ui_col(t->on_accent, 255)
		            : p->dead[i] ? ui_col(t->text_dim, 255) : ui_col(t->text_soft, 255);
		int tw = ui_text_width(f, p->choice[i] ? p->choice[i] : ""),
		    tick = i == p->chosen ? g->ch_tick + P2P_CH_TICK_GAP : 0,
		    x = g->panel.x + g->ch_x[i] + (g->ch_w[i] - tw - tick) / 2;

		ui_text(r, f, p->choice[i] ? p->choice[i] : "", x,
		        ui_line_y(g->ch_role, top + (P2P_CH_H - line) / 2), -1, c);
		if (tick)
			ui_glyph_draw(r, UI_GLYPH_CHECK, x + tw + P2P_CH_TICK_GAP + g->ch_tick / 2,
			              top + P2P_CH_H / 2, g->ch_tick, c);
	}
}

void p2panel_draw(SDL_Renderer *r, const p2panel *p, bool lift)
{
	const SDL_Color rule = ui_col(theme()->edge, 255);
	TTF_Font *f;
	p2p_geom g;
	int i, x0, w, line;

	geom(p, &g);
	f = ui_font(g.role);
	line = ui_font_line(g.role);
	x0 = g.panel.x + P2P_PAD;
	w = g.panel.w - 2 * P2P_PAD;
	/* DESIGN.md 11.3: **surface** in an **edge** frame, lifted off the game */
	ds_panel_slab(r, &g.panel, CFG_NO_COLOR, lift);   /* the neutral light, as every menu's */
	if (p->nchoice > 0)
		choices_draw(r, p, &g);
	else
		ui_text(r, ui_font(UI_F_LABEL), p->heading ? p->heading : "", g.panel.x + g.panel.w / 2,
		        ui_line_y(UI_F_LABEL, g.head_y), 0, UI_TEXT_SOFT);
	/* The heading's rule in **edge**, as every menu's (1.0.6 rc.2) */
	ds_panel_rule(r, x0, g.rule_y, w, rule);

	/* The line: what the choice is, under the top as the hot panel's line
	 * is under its heading, its whole for the overflow check when it is
	 * drawn in pieces */
	for (i = 0; i < g.nhow; i++)
		ui_text(r, f, g.how[i], x0, ui_line_y(g.role, g.how_y + i * line), -1, UI_TEXT_DIM);
	if (g.nhow > 1) ui_fit_drawn(p->how);
	if (g.code) {
		hotpanel_code(r, x0, g.code_y, P2P_MODULE, p->qr);
		entry(r, g.col_x, g.net_y, g.room, p->ssid_what ? p->ssid_what : T(S_HOTPANEL_NETWORK),
		      p->ssid, UI_F_MENU);
		entry(r, g.col_x, g.pass_y, g.room, p->pass_what ? p->pass_what : T(S_PANEL_PASSWORD),
		      p->pass, p->pass_big ? UI_F_TITLE : UI_F_MENU);
		for (i = 0; i < g.naddr; i++)
			ui_text(r, ui_font(UI_F_META), g.addr[i], g.col_x,
			        ui_line_y(UI_F_META, g.addr_y + i * ui_font_line(UI_F_META)), -1, UI_TEXT_DIM);
		if (g.naddr > 1) ui_fit_drawn(p->addr);
	} else {
		if (p->pic != P2PIC_NONE) pic_draw(r, x0, g.code_y, g.side, p->pic, p->pic_dim);
		for (i = 0; i < g.nbig; i++)
			ui_text(r, ui_font(UI_F_MENU), g.big[i], g.col_x,
			        ui_line_y(UI_F_MENU, g.big_y + i * ui_font_line(UI_F_MENU)), -1, UI_TEXT);
		if (g.nbig > 1) ui_fit_drawn(p->col_big);
		for (i = 0; i < g.nsmall; i++)
			ui_text(r, ui_font(UI_F_META), g.small[i], g.col_x,
			        ui_line_y(UI_F_META, g.small_y + i * ui_font_line(UI_F_META)), -1, UI_TEXT_DIM);
		if (g.nsmall > 1) ui_fit_drawn(p->col_small);
	}
	/* A line per player: the name in **text-soft**, the state at the right
	 * in **text-dim**, as the hot panel's status lines */
	for (i = 0; i < p->nwho && i < P2PANEL_STATUS; i++) {
		int y = ui_line_y(g.role, g.who_y + i * g.who_step);

		ui_text(r, f, p->who[i] ? p->who[i] : "", g.col_x, y, -1, UI_TEXT_SOFT);
		ui_text(r, f, p->state[i] ? p->state[i] : "", x0 + w, y, 1, UI_TEXT_DIM);
	}
	ds_panel_rule(r, x0, g.rule2_y, w, rule);
	/* The button hints (DESIGN.md 11.4, keyhints.h), centered at the foot */
	ds_panel_legend(r, p->legend, x0, x0 + w, g.legend_cy);
}
