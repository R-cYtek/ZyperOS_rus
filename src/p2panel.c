/* SPDX-License-Identifier: GPL-3.0-only */
/* The Player 2 page. See p2panel.h; the code's tile and the column beside it
 * are every page's with a code (src/codepage.h, DESIGN.md 11.16), on a panel
 * over the paused game as the in-game menu's pages are (11.3), its top the
 * choice of who plays player 2 (11.43). */
#include <stdio.h>
#include <string.h>

#include "config.h"   /* CFG_NO_COLOR: the neutral light */
#include "design.h"
#include "ds/glyph.h"
#include "ds/panel.h"
#include "codepage.h"
#include "keyhints.h"
#include "keyhints_draw.h"
#include "p2panel.h"
#include "platform.h"
#include "tourdevice.h"   /* the handheld, and the friend's phone or computer */
#include "ui.h"

/* The panel's air and its gaps, on the grid. The code is 10 units a module:
 * the Wi-Fi's code (version 3, 29 modules, four of light each side) is 370
 * units, 4.6 cm on the Pixel 2, which a phone reads from arm's length, and
 * the panel with it and the line over it fits between the status corner's row
 * and the screen's foot. A longer code has fewer units a module on the same
 * tile. */
#define P2P_PAD      (4 * DS_GRID)
#define P2P_GAP      (2 * DS_GRID)
#define P2P_MODULE   10
#define P2P_COL_GAP  (6 * DS_GRID)       /* between the code and the column */
#define P2P_W_CODE   944                 /* with the code: the screen less 40 a side */
#define P2P_W        DS_PANEL_W          /* one column */
#define P2P_TOP      96                  /* a grid step under the status corner's row */
#define P2P_FOOT     24                  /* off the screen's foot */
#define P2P_HOW_LINES 2                  /* the line under the top: one, or two smaller... */
#define P2P_HOW_H    (5 * DS_GRID)       /* ...always in this much */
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
	int      head_y, rule_y, how_cy, who_y, who_step, rule2_y, legend_cy;
	char     how[P2P_HOW_LINES][LB_LINE];
	int      nhow;
	TTF_Font *how_font;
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
	/* The line in **meta**, or where it is wider than the panel in
	 * **support**, on two lines past that */
	g->how_font = ui_font(UI_F_META);
	if (p->how && ui_text_width(g->how_font, p->how) > inner && ui_face_at(DS_TYPE_SUPPORT, false))
		g->how_font = ui_face_at(DS_TYPE_SUPPORT, false);
	g->nhow = p->how && *p->how ? ui_balance_lines(g->how_font, p->how, inner, P2P_HOW_LINES, g->how) : 0;
	if (g->nhow > 1) ui_fit_drawn(p->how);    /* drawn in lines, said whole to the host's check */
	g->who_step = line;
	choices_geom(p, g->panel.w, g);

	/* Offsets from the panel's top first: the choices' row (or the
	 * heading) as far in from the top as the body is from the sides */
	g->head_y = P2P_PAD;
	g->rule_y = g->head_y + (p->nchoice > 0 ? P2P_CH_H : ui_font_line(UI_F_LABEL)) + P2P_GAP;
	y = g->rule_y + DS_RULE + P2P_GAP;
	/* The same room whatever it says, so nothing under it moves as the
	 * cursor goes from a choice to the next, the line in its middle */
	g->how_cy = y + P2P_HOW_H / 2;
	y += P2P_HOW_H + P2P_GAP;
	g->side = P2P_SIDE;
	g->code_y = y;
	g->col_x = P2P_PAD + g->side + P2P_COL_GAP;
	g->room = g->panel.w - P2P_PAD - g->col_x;
	if (g->code) {
		/* the column ends with the tile (codepage_column) */
		col_h = g->side;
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
	/* the last line on the tile's foot with its letters, as beside a code */
	g->who_y = y + body_h + DS_GRID - p->nwho * g->who_step;
	/* ...and as far from the rule under it as the tile is */
	g->rule2_y = y + body_h + P2P_GAP + DS_GRID;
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
	g->how_cy += g->panel.y;
	g->code_y += g->panel.y;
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

/* The code and what stands beside it: the network and its password or the
 * game's PIN, the address to type instead, and a line a player */
static codepage code_page(const p2panel *p)
{
	codepage c = { .qr = p->qr };
	int i;

	c.part[c.n++] = (codepage_part){ CODEPAGE_NAME, p->ssid_what ? p->ssid_what : T(S_HOTPANEL_NETWORK), p->ssid ? p->ssid : "", NULL };
	c.part[c.n++] = (codepage_part){ p->pass_big ? CODEPAGE_CELLS : CODEPAGE_NAME, p->pass_what ? p->pass_what : T(S_PANEL_PASSWORD),
	                                 p->pass ? p->pass : "", NULL };
	if (p->addr && *p->addr) {
		if (p->local && *p->local)
			c.part[c.n++] = (codepage_part){ CODEPAGE_LINK, p->addr, p->local, NULL };
		else c.part[c.n++] = (codepage_part){ CODEPAGE_WORDS, NULL, p->addr, NULL };
	}
	for (i = 0; i < p->nwho && c.n < CODEPAGE_PARTS; i++)
		c.part[c.n++] = (codepage_part){ CODEPAGE_ROW, p->who[i] ? p->who[i] : "", p->state[i] ? p->state[i] : "", NULL };
	return c;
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

/* The same along a cubic curve from p0 to p1, c0 and c1 pulling it */
static void pic_cubic(SDL_Renderer *r, float x0, float y0, float ax, float ay, float bx, float by,
                      float x1, float y1, float d, int steps, SDL_Color col)
{
	int i;

	for (i = 0; i <= steps; i++) {
		float t = (float)i / (float)steps, m = 1.0f - t;
		float x = m * m * m * x0 + 3 * m * m * t * ax + 3 * m * t * t * bx + t * t * t * x1;
		float y = m * m * m * y0 + 3 * m * m * t * ay + 3 * m * t * t * by + t * t * t * y1;
		SDL_Rect q = { (int)(x - d / 2 + 0.5f), (int)(y - d / 2 + 0.5f), (int)(d + 0.5f), (int)(d + 0.5f) };

		ui_round_rect(r, &q, (int)(d / 2 + 0.5f), col);
	}
}

static void pic_draw(SDL_Renderer *r, int tx, int ty, int side, p2pic pic, bool dim)
{
	const ds_theme *t = theme();
	const td_model *m = plat_profile()->model;
	const bool peer = pic == P2PIC_PHONE || pic == P2PIC_CABLE || pic == P2PIC_USB;
	/* The USB pad: a game pad beside the handheld, its cord to the
	 * handheld's foot */
	const bool usb = pic == P2PIC_USB;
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
		o.kind = pic == P2PIC_CABLE ? TD_PEER_LAPTOP : usb ? TD_PEER_PAD : TD_PEER_PHONE;
		o.scale = 1.0f;
		o.deg = PIC_TURN;
		o.pitch = o.kind == TD_PEER_LAPTOP ? 2.0f * PIC_TILT : PIC_TILT;
		o.on = !dim;
		td_peer_bounds(&o, &pb);
		/* As tall as the handheld, standing beside it (at their real
		 * sizes a phone is twice a Pixel 2's height), a laptop, wider, at
		 * three quarters of it, a pad at half of it */
		if (pb.h > 0.0f && hb.h > 0.0f) {
			o.scale = hb.h / pb.h * (o.kind == TD_PEER_LAPTOP ? 0.75f : usb ? 0.5f : 1.0f);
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
	if (usb) {
		/* The pad's cord, as a pad's is: out of its top, over and down
		 * between the two, under to the handheld's foot, where its plug
		 * is: in the port with a pad plugged in, a step short of it with
		 * none */
		const float fx = hx + s * hb.w / 2.0f, plug_w = 2 * DS_GRID, plug_h = 1.5f * DS_GRID;
		const float out = dim ? 1.5f * DS_GRID : 0.0f, py = base + out + plug_h;
		const float tx1 = px + s * pb.w / 2.0f, ty1 = base - s * pb.h + DS_GRID / 2.0f;
		const float mx = hx + s * hb.w + gap / 2.0f, up = 4 * DS_GRID, low = 4 * DS_GRID;
		SDL_Rect plug = { (int)(fx - plug_w / 2 + 0.5f), (int)(base + out + 0.5f),
		                  (int)(plug_w + 0.5f), (int)(plug_h + 0.5f) };

		pic_cubic(r, tx1, ty1, tx1, ty1 - up, mx, ty1 - up, mx, ty1 + DS_GRID, 4.0f, 160, way);
		pic_cubic(r, mx, ty1 + DS_GRID, mx, py + low, fx, py + low, fx, py, 4.0f, 320, way);
		ui_round_rect(r, &plug, DS_GRID / 2, way);
		return;
	}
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
		ui_text(r, g.how_font, g.how[i], x0, ui_cap_y(g.how_font, g.how_cy + (2 * i - (g.nhow - 1)) * DS_LINE_CHROME / 2), -1, UI_TEXT_DIM);
	if (g.nhow > 1) ui_fit_drawn(p->how);
	if (g.code) {
		codepage c = code_page(p);

		codepage_close_up(&c, g.room, g.side);
		codepage_tile(r, &c, x0, g.code_y, g.side);
		codepage_column(r, &c, g.col_x, g.code_y, g.room, g.side, SDL_GetTicks());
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
	/* A line per player beside a picture, where the code's column has them:
	 * the name in **text-soft**, the state at the right in **text-dim** */
	for (i = 0; !g.code && i < p->nwho && i < P2PANEL_STATUS; i++) {
		int y = ui_cap_y(f, g.who_y + i * g.who_step + line / 2);

		ui_text(r, f, p->who[i] ? p->who[i] : "", g.col_x, y, -1, UI_TEXT_SOFT);
		ui_text(r, f, p->state[i] ? p->state[i] : "", x0 + w, y, 1, UI_TEXT_DIM);
	}
	ds_panel_rule(r, x0, g.rule2_y, w, rule);
	/* The button hints (DESIGN.md 11.4, keyhints.h), centered at the foot */
	ds_panel_legend(r, p->legend, x0, x0 + w, g.legend_cy);
}
