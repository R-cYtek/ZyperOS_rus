/* SPDX-License-Identifier: MIT */
/* Shapes: a box with round corners, a filled shape, a line, a part of a
 * ring, and what lifts a part off the ground.
 *
 * Each is triangles given to SDL's renderer (SDL_RenderGeometry), which is
 * one draw on a handheld's GPU. An edge is made smooth by a rim a pixel
 * wide that goes from the color to nothing, half a pixel either side of
 * where the edge is. A box's straight edges have no rim: they are on whole
 * pixels, and a rim would blur them. */
#include "internal.h"

#include <zyper/tokens.h>

#include <SDL.h>

#include <math.h>

#define PI 3.14159265358979f

/* The most a corner or a ring is cut into */
#define CORNER_MAX 24
#define RING_MAX   96

struct mesh {
	SDL_Vertex v[512];
	int        i[2048];
	int        nv, ni;
};

static SDL_Color tint(zy_app *app, zy_color c, float solid)
{
	const float a = (float)c.a * app->pose.alpha * solid;
	const SDL_Color out = { c.r, c.g, c.b, (Uint8)(a <= 0 ? 0 : a >= 255 ? 255 : a + 0.5f) };

	return out;
}

static int vert(struct mesh *m, float x, float y, SDL_Color c)
{
	SDL_Vertex *v;

	if (m->nv == (int)(sizeof m->v / sizeof m->v[0])) return m->nv - 1;
	v = &m->v[m->nv];
	v->position.x = x;
	v->position.y = y;
	v->color = c;
	v->tex_coord.x = v->tex_coord.y = 0;
	return m->nv++;
}

static void tri(struct mesh *m, int a, int b, int c)
{
	if (m->ni + 3 > (int)(sizeof m->i / sizeof m->i[0])) return;
	m->i[m->ni++] = a;
	m->i[m->ni++] = b;
	m->i[m->ni++] = c;
}

static void quad(struct mesh *m, int a, int b, int c, int d)
{
	tri(m, a, b, c);
	tri(m, a, c, d);
}

/* The mesh onto the screen by `mode`: over what is there, or as light added
 * to it; the app's own way of drawing over (its blend mode) is put back */
static void show_by(zy_app *app, const struct mesh *m, SDL_BlendMode mode)
{
	SDL_BlendMode was;

	if (!m->ni) return;
	SDL_GetRenderDrawBlendMode(app->renderer, &was);
	SDL_SetRenderDrawBlendMode(app->renderer, mode);
	SDL_RenderGeometry(app->renderer, NULL, m->v, m->nv, m->i, m->ni);
	SDL_SetRenderDrawBlendMode(app->renderer, was);
}

static void show(zy_app *app, const struct mesh *m)
{
	show_by(app, m, SDL_BLENDMODE_BLEND);
}

static int cuts(float r, int most)
{
	int n = (int)(sqrtf(r > 0 ? r : 0) * 2.0f) + 2;

	return n > most ? most : n;
}

/* A box with round corners as a mesh, already through the pose: its place
 * on the screen into *bx, *by, *bw and *bh. False for nothing to draw. */
static bool round_mesh(zy_app *app, struct mesh *mp, float x, float y, float w, float h, float r, float soft, zy_color c,
                       float *bx, float *by, float *bw, float *bh)
{
	const struct zy_pose *p = &app->pose;
	const SDL_Color full = tint(app, c, 1), none = tint(app, c, 0);
	/* Each corner's middle's way out of the box: right and down are + */
	static const float SIDE[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
	float in, out;
	int corner, n, s, i, first[3];
#define m (*mp)

	if (!app->renderer || w <= 0 || h <= 0 || c.a == 0) return false;
	x = x * p->k + p->ox;
	y = y * p->k + p->oy;
	w *= p->k;
	h *= p->k;
	r *= p->k;
	soft *= p->k;
	if (r > w / 2) r = w / 2;
	if (r > h / 2) r = h / 2;
	if (r < 0) r = 0;
	m.nv = m.ni = 0;
	*bx = x;
	*by = y;
	*bw = w;
	*bh = h;

	/* The middle, and the two sides between the corners: one half of each
	 * here, and the other halves after the corners. SDL's software renderer,
	 * which draws the pictures of an app with no window, takes two triangles
	 * in a row that make a rectangle for one and cuts it to whole pixels,
	 * and a line of the ground showed between it and what is beside it. A
	 * box whose corners are half its height is its middle alone, so it is a
	 * corner's triangles that always stand between the halves */
	{
		const float part[3][4] = { { x + r, y, x + w - r, y + h }, { x, y + r, x + r, y + h - r },
		                           { x + w - r, y + r, x + w, y + h - r } };

		for (i = 0; i < 3; i++) {
			const float *b = part[i];

			first[i] = -1;
			if (b[2] <= b[0] || b[3] <= b[1]) continue;
			first[i] = vert(&m, b[0], b[1], full);
			vert(&m, b[2], b[1], full);
			vert(&m, b[2], b[3], full);
			vert(&m, b[0], b[3], full);
			tri(&m, first[i], first[i] + 1, first[i] + 2);
		}
	}

	/* A corner is solid to `in` of its middle and gone at `out`. A plain
	 * shape's rim is the pixel the edge is in; a glow's starts at the edge */
	in = soft > 0 ? r : r - 0.5f;
	out = soft > 0 ? r + soft : r + 0.5f;
	if (in < 0) in = 0;
	n = cuts(out, CORNER_MAX);
	for (corner = 0; corner < 4 && r + soft > 0; corner++) {
		const float sx = SIDE[corner][0], sy = SIDE[corner][1];
		const float cx = sx < 0 ? x + r : x + w - r, cy = sy < 0 ? y + r : y + h - r;
		const int mid = vert(&m, cx, cy, full);
		int in_was = -1, out_was = -1;

		for (s = 0; s <= n; s++) {
			const float a = (float)s / (float)n * PI / 2;
			float ux = cosf(a), uy = sinf(a), ex = ux * out, ey = uy * out, solid = 0;
			int vi, vo;

			if (soft <= 0) {
				/* The rim stays inside the box: where it would pass a
				 * straight edge it stops on it, as solid as it is there */
				float d;

				if (ex > r) ex = r;
				if (ey > r) ey = r;
				d = sqrtf(ex * ex + ey * ey);
				solid = out > in ? (out - d) / (out - in) : 0;
				solid = solid < 0 ? 0 : solid > 1 ? 1 : solid;
			}
			vi = vert(&m, cx + sx * ux * in, cy + sy * uy * in, full);
			vo = vert(&m, cx + sx * ex, cy + sy * ey, soft > 0 ? none : tint(app, c, solid));
			if (s) {
				tri(&m, mid, in_was, vi);
				quad(&m, in_was, out_was, vo, vi);
			}
			in_was = vi;
			out_was = vo;
		}
	}
	for (i = 0; i < 3; i++)
		if (first[i] >= 0) tri(&m, first[i], first[i] + 2, first[i] + 3);
	if (soft > 0) {
		/* A glow's straight edges fade as its corners do */
		const float x0 = x + r, x1 = x + w - r, y0 = y + r, y1 = y + h - r;

		if (x1 > x0) {
			quad(&m, vert(&m, x0, y, full), vert(&m, x1, y, full), vert(&m, x1, y - soft, none), vert(&m, x0, y - soft, none));
			quad(&m, vert(&m, x0, y + h, full), vert(&m, x1, y + h, full), vert(&m, x1, y + h + soft, none),
			     vert(&m, x0, y + h + soft, none));
		}
		if (y1 > y0) {
			quad(&m, vert(&m, x, y0, full), vert(&m, x, y1, full), vert(&m, x - soft, y1, none), vert(&m, x - soft, y0, none));
			quad(&m, vert(&m, x + w, y0, full), vert(&m, x + w, y1, full), vert(&m, x + w + soft, y1, none),
			     vert(&m, x + w + soft, y0, none));
		}
	}
	return true;
#undef m
}

void zy__round(zy_app *app, float x, float y, float w, float h, float r, float soft, zy_color c)
{
	struct mesh m;
	float bx, by, bw, bh;

	if (round_mesh(app, &m, x, y, w, h, r, soft, c, &bx, &by, &bw, &bh)) show(app, &m);
}

void zy__round_tex(zy_app *app, struct SDL_Texture *tex, float x, float y, float w, float h, float r, zy_color c)
{
	struct mesh m;
	float bx, by, bw, bh;
	int i;

	if (!tex || !round_mesh(app, &m, x, y, w, h, r, 0, c, &bx, &by, &bw, &bh)) return;
	/* The picture over the whole box: each corner of the mesh takes the
	 * picture's point under it, so the round corners cut it and move none
	 * of it */
	for (i = 0; i < m.nv; i++) {
		const float u = (m.v[i].position.x - bx) / bw, v = (m.v[i].position.y - by) / bh;

		m.v[i].tex_coord.x = u < 0 ? 0 : u > 1 ? 1 : u;
		m.v[i].tex_coord.y = v < 0 ? 0 : v > 1 ? 1 : v;
	}
	if (m.ni) SDL_RenderGeometry(app->renderer, tex, m.v, m.nv, m.i, m.ni);
}

void zy__poly(zy_app *app, const float *xy, int n, zy_color c)
{
	const struct zy_pose *p = &app->pose;
	const SDL_Color full = tint(app, c, 1), none = tint(app, c, 0);
	float px[ZY__CORNERS], py[ZY__CORNERS], mx = 0, my = 0, area = 0, turn;
	struct mesh m;
	int i, mid, in0 = 0, out0 = 0, in_was = 0, out_was = 0;

	if (!app->renderer || n < 3 || n > ZY__CORNERS || c.a == 0) return;
	for (i = 0; i < n; i++) {
		px[i] = xy[2 * i] * p->k + p->ox;
		py[i] = xy[2 * i + 1] * p->k + p->oy;
		mx += px[i] / (float)n;
		my += py[i] / (float)n;
	}
	for (i = 0; i < n; i++) {
		const int j = (i + 1) % n;

		area += px[i] * py[j] - px[j] * py[i];
	}
	if (area == 0) return;
	/* Which side of an edge is outside, by the way the corners go round */
	turn = area > 0 ? 1.0f : -1.0f;
	m.nv = m.ni = 0;
	mid = vert(&m, mx, my, full);
	for (i = 0; i < n; i++) {
		const int a = (i + n - 1) % n, b = (i + 1) % n;
		/* The two edges at this corner, and the way out of each */
		float e0x = px[i] - px[a], e0y = py[i] - py[a], e1x = px[b] - px[i], e1y = py[b] - py[i];
		float l0 = sqrtf(e0x * e0x + e0y * e0y), l1 = sqrtf(e1x * e1x + e1y * e1y);
		float n0x, n0y, n1x, n1y, ox, oy, len, reach;
		int vi, vo;

		if (l0 == 0 || l1 == 0) return;
		n0x = turn * e0y / l0;
		n0y = -turn * e0x / l0;
		n1x = turn * e1y / l1;
		n1y = -turn * e1x / l1;
		/* Half a pixel out of both edges at once: along the corner's own
		 * way out, longer the sharper the corner is, to two pixels */
		ox = n0x + n1x;
		oy = n0y + n1y;
		len = sqrtf(ox * ox + oy * oy);
		if (len < 0.001f) return;
		ox /= len;
		oy /= len;
		reach = 0.5f / (ox * n0x + oy * n0y > 0.25f ? ox * n0x + oy * n0y : 0.25f);
		vi = vert(&m, px[i] - ox * reach, py[i] - oy * reach, full);
		vo = vert(&m, px[i] + ox * reach, py[i] + oy * reach, none);
		if (i) {
			tri(&m, mid, in_was, vi);
			quad(&m, in_was, out_was, vo, vi);
		} else {
			in0 = vi;
			out0 = vo;
		}
		in_was = vi;
		out_was = vo;
	}
	tri(&m, mid, in_was, in0);
	quad(&m, in_was, out_was, out0, in0);
	show(app, &m);
}

/* A point of the ring's circle: 0 degrees is up, and it goes clockwise */
static void at(float cx, float cy, float r, float deg, float *x, float *y)
{
	const float a = deg * PI / 180.0f;

	*x = cx + r * sinf(a);
	*y = cy - r * cosf(a);
}

/* Half a disc at an end of the ring's stroke: round (cx, cy), `r` across
 * its half, on the side the angle `deg` points to. Its straight side is the
 * stroke's own end: it starts at the stroke's corners `a` (the color, then
 * nothing) and ends at its corners `b`, the same points, so no gap can
 * open between the two. */
static void cap(zy_app *app, struct mesh *m, float cx, float cy, float r, float deg, const int a[2],
                const int b[2], zy_color c)
{
	const SDL_Color full = tint(app, c, 1), none = tint(app, c, 0);
	const float in = r > 0.5f ? r - 0.5f : 0, out = r + 0.5f;
	const int n = 8;
	int s, in_was = a[0], out_was = a[1];

	for (s = 1; s <= n; s++) {
		int vi = b[0], vo = b[1];

		if (s < n) {
			float x, y;

			at(cx, cy, in, deg - 90 + 180.0f * (float)s / (float)n, &x, &y);
			vi = vert(m, x, y, full);
			at(cx, cy, out, deg - 90 + 180.0f * (float)s / (float)n, &x, &y);
			vo = vert(m, x, y, none);
		}
		if (s > 1) tri(m, a[0], in_was, vi);
		quad(m, in_was, out_was, vo, vi);
		in_was = vi;
		out_was = vo;
	}
}

void zy__arc(zy_app *app, float cx, float cy, float r, float width, float from, float to, zy_color c)
{
	const struct zy_pose *p = &app->pose;
	const SDL_Color full = tint(app, c, 1), none = tint(app, c, 0);
	struct mesh m;
	float inner, span, edge[4];
	int was[4] = { 0, 0, 0, 0 }, first[4] = { 0, 0, 0, 0 }, n, s, k;
	bool whole;

	if (!app->renderer || r <= 0 || width <= 0 || c.a == 0) return;
	if (to < from) {
		const float t = from;

		from = to;
		to = t;
	}
	span = to - from;
	if (span <= 0) return;
	whole = span >= 360.0f;
	if (whole) span = 360.0f;
	cx = cx * p->k + p->ox;
	cy = cy * p->k + p->oy;
	r *= p->k;
	width *= p->k;
	if (width > r) width = r;
	inner = r - width;
	/* Across the stroke: nothing, the color, the color, nothing */
	edge[0] = r + 0.5f;
	edge[1] = r - 0.5f;
	edge[2] = inner + 0.5f;
	edge[3] = inner > 0.5f ? inner - 0.5f : 0;
	if (edge[1] < edge[2]) edge[1] = edge[2] = (r + inner) / 2;
	n = (int)((float)(cuts(r, RING_MAX / 4) * 4) * span / 360.0f) + 1;
	if (n > RING_MAX) n = RING_MAX;
	m.nv = m.ni = 0;
	for (s = 0; s <= n; s++) {
		const float deg = from + span * (float)s / (float)n;
		int now[4];

		for (k = 0; k < 4; k++) {
			float x, y;

			at(cx, cy, edge[k], deg, &x, &y);
			now[k] = vert(&m, x, y, k == 1 || k == 2 ? full : none);
		}
		if (s)
			for (k = 0; k < 3; k++) quad(&m, was[k], now[k], now[k + 1], was[k + 1]);
		for (k = 0; k < 4; k++) {
			was[k] = now[k];
			if (!s) first[k] = now[k];
		}
	}
	if (!whole) {
		/* Round the stroke's inner corner at its start to its outer one,
		 * and its outer corner at its end to its inner one */
		const int start_in[2] = { first[2], first[3] }, start_out[2] = { first[1], first[0] };
		const int end_in[2] = { was[2], was[3] }, end_out[2] = { was[1], was[0] };
		float x, y;

		at(cx, cy, (r + inner) / 2, from, &x, &y);
		cap(app, &m, x, y, width / 2, from - 90, start_in, start_out, c);
		at(cx, cy, (r + inner) / 2, to, &x, &y);
		cap(app, &m, x, y, width / 2, to + 90, end_out, end_in, c);
	}
	show(app, &m);
}

/* ---- What lifts a part off the ground ----
 *
 * The system's two ways, by the theme: light under a part in the dark
 * theme, a soft shadow of ink under one in the light theme, each in the
 * measures of its kind (<zyper/tokens.h>'s ZY_GLOW_* and ZY_SHADOW_*). */

/* A point of a box with round corners, grown by `d` every way: the `k`th of
 * `n` + 1 points of its `corner`, going round */
static void ring_point(float x, float y, float w, float h, float r, float d, int corner, int k, int n, float *px, float *py)
{
	static const float SIDE[4][2] = { { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
	/* Each corner starts where the one before it ended: from up to right,
	 * right to down, down to left, left to up */
	static const float FROM[4] = { -PI / 2, 0, PI / 2, PI };
	const float sx = SIDE[corner][0], sy = SIDE[corner][1];
	const float cx = sx < 0 ? x + r : x + w - r, cy = sy < 0 ? y + r : y + h - r;
	const float a = FROM[corner] + (float)k / (float)n * PI / 2;
	float reach = r + d;

	if (reach < 0) {
		/* Further in than its corner's middle: a square corner there */
		*px = cx + sx * reach;
		*py = cy + sy * reach;
		return;
	}
	*px = cx + cosf(a) * reach;
	*py = cy + sinf(a) * reach;
}

/* The shadow of a box, soft over `blur` each side of its edge: half as
 * solid at the edge, whole a blur inside it and gone a blur outside */
static void shadow(zy_app *app, float x, float y, float w, float h, float r, float blur, zy_color c)
{
	enum { RINGS = 9, CUTS = 6, ROUND = 4 * (CUTS + 1) };
	const struct zy_pose *p = &app->pose;
	const float least = (w < h ? w : h) / 2;
	const float in = blur < least ? blur : least;
	struct mesh m;
	int ring, i, mid, was[ROUND] = { 0 }, now[ROUND];

	if (!app->renderer || w <= 0 || h <= 0 || c.a == 0 || blur <= 0) return;
	if (r > least) r = least;
	if (r < 0) r = 0;
	m.nv = m.ni = 0;
	for (ring = 0; ring < RINGS; ring++) {
		/* From `in` inside the edge to a blur outside it */
		const float d = -in + (in + blur) * (float)ring / (float)(RINGS - 1);
		/* How solid, by the way through the blur: a smooth step down */
		const float t = (d + blur) / (2 * blur), solid = 1 - t * t * (3 - 2 * t);
		const SDL_Color ink = tint(app, c, solid);

		for (i = 0; i < ROUND; i++) {
			float px, py;

			ring_point(x, y, w, h, r, d, i / (CUTS + 1), i % (CUTS + 1), CUTS, &px, &py);
			now[i] = vert(&m, px * p->k + p->ox, py * p->k + p->oy, ink);
		}
		if (!ring) {
			mid = vert(&m, (x + w / 2) * p->k + p->ox, (y + h / 2) * p->k + p->oy, ink);
			for (i = 0; i < ROUND; i++) tri(&m, mid, now[i], now[(i + 1) % ROUND]);
		} else {
			for (i = 0; i < ROUND; i++) quad(&m, was[i], was[(i + 1) % ROUND], now[(i + 1) % ROUND], now[i]);
		}
		for (i = 0; i < ROUND; i++) was[i] = now[i];
	}
	show(app, &m);
}

/* Light under a box: brightest at its middle and gone at `spread` of its
 * width and height, added to what is there */
static void glow(zy_app *app, float x, float y, float w, float h, float spread, zy_color c)
{
	enum { RINGS = 8, ROUND = 32 };
	const struct zy_pose *p = &app->pose;
	const float cx = (x + w / 2) * p->k + p->ox, cy = (y + h / 2) * p->k + p->oy;
	const float rx = w * spread / 2 * p->k, ry = h * spread / 2 * p->k;
	struct mesh m;
	int ring, i, mid, was[ROUND] = { 0 }, now[ROUND];

	if (!app->renderer || w <= 0 || h <= 0 || c.a == 0 || spread <= 0) return;
	m.nv = m.ni = 0;
	mid = vert(&m, cx, cy, tint(app, c, 1));
	for (ring = 1; ring <= RINGS; ring++) {
		/* It falls off fast near the middle and slowly at its rim, so it
		 * has no edge to see */
		const float d = (float)ring / (float)RINGS, solid = (1 - d) * (1 - d) * (1 - d);
		const SDL_Color light = tint(app, c, solid);

		for (i = 0; i < ROUND; i++) {
			const float a = (float)i / (float)ROUND * 2 * PI;

			now[i] = vert(&m, cx + cosf(a) * rx * d, cy + sinf(a) * ry * d, light);
		}
		for (i = 0; i < ROUND; i++) {
			if (ring == 1) tri(&m, mid, now[i], now[(i + 1) % ROUND]);
			else quad(&m, was[i], was[(i + 1) % ROUND], now[(i + 1) % ROUND], now[i]);
		}
		for (i = 0; i < ROUND; i++) was[i] = now[i];
	}
	show_by(app, &m, SDL_BLENDMODE_ADD);
}

void zy_lift(zy_app *app, int x, int y, int w, int h, int radius, int kind)
{
	static const struct { int glow_a, spread, drop, blur, shadow_a; } KIND[] = {
		[ZY_LIFT_FOCUS] = { ZY_GLOW_FOCUS_A, ZY_GLOW_FOCUS_SPREAD, ZY_SHADOW_FOCUS_Y, ZY_SHADOW_FOCUS_BLUR, ZY_SHADOW_FOCUS_A },
		[ZY_LIFT_FOCUS_SMALL] = { ZY_GLOW_FOCUS_SMALL_A, ZY_GLOW_FOCUS_SMALL_SPREAD, ZY_SHADOW_FOCUS_SMALL_Y,
		                          ZY_SHADOW_FOCUS_SMALL_BLUR, ZY_SHADOW_FOCUS_SMALL_A },
		[ZY_LIFT_PANEL] = { ZY_GLOW_PANEL_A, ZY_GLOW_PANEL_SPREAD, ZY_SHADOW_PANEL_Y, ZY_SHADOW_PANEL_BLUR, ZY_SHADOW_PANEL_A },
	};
	float x0, y0, x1, y1;
	zy_color c;

	if (!zy__can_draw(app, "zy_lift") || w <= 0 || h <= 0) return;
	if (kind < 0 || kind >= (int)(sizeof KIND / sizeof KIND[0])) {
		zy__fail("zy_lift: no lift of kind %d", kind);
		return;
	}
	x0 = (float)zy_px(app, x);
	y0 = (float)zy_px(app, y);
	x1 = (float)zy_px(app, x + w);
	y1 = (float)zy_px(app, y + h);
	if (app->look.theme.dark) {
		/* A neutral light, as the shadow is a neutral dark */
		c = app->look.theme.text_dim;
		c.a = (unsigned char)KIND[kind].glow_a;
		glow(app, x0, y0, x1 - x0, y1 - y0, (float)KIND[kind].spread / 100, c);
	} else {
		c = app->look.theme.ink;
		c.a = (unsigned char)KIND[kind].shadow_a;
		shadow(app, x0, y0 + zy__pxf(app, (float)KIND[kind].drop), x1 - x0, y1 - y0,
		       zy__pxf(app, (float)(radius > 0 ? radius : 0)), zy__pxf(app, (float)KIND[kind].blur), c);
	}
}

/* ---- The mark of a list that goes on ---- */

void zy__more(zy_app *app, int cx, int top, bool up)
{
	const float x = zy__pxf(app, (float)cx), w = zy__pxf(app, ZY_MORE_W) / 2;
	const float y0 = zy__pxf(app, (float)top), y1 = zy__pxf(app, (float)(top + ZY_MORE_H));
	const float at[] = { x - w, up ? y1 : y0, x + w, up ? y1 : y0, x, up ? y0 : y1 };

	zy__poly(app, at, 3, app->look.theme.text_dim);
}

/* ---- What an app calls ---- */

void zy_fill_round(zy_app *app, int x, int y, int w, int h, int radius, zy_color color)
{
	float x0, y0, x1, y1;

	if (!zy__can_draw(app, "zy_fill_round") || w <= 0 || h <= 0) return;
	/* Each edge on a whole pixel, so two boxes that meet in units meet on
	 * the screen */
	x0 = (float)zy_px(app, x);
	y0 = (float)zy_px(app, y);
	x1 = (float)zy_px(app, x + w);
	y1 = (float)zy_px(app, y + h);
	zy__round(app, x0, y0, x1 - x0, y1 - y0, zy__pxf(app, (float)(radius > 0 ? radius : 0)), 0, color);
}

void zy_ring(zy_app *app, int cx, int cy, int r, int width, float from, float to, zy_color color)
{
	if (!zy__can_draw(app, "zy_ring")) return;
	zy__arc(app, zy__pxf(app, (float)cx), zy__pxf(app, (float)cy), zy__pxf(app, (float)r),
	        zy__pxf(app, (float)width), from, to, color);
}

void zy_fill_poly(zy_app *app, const float *xy, int n, zy_color color)
{
	float px[2 * ZY__CORNERS];
	int i;

	if (!zy__can_draw(app, "zy_fill_poly") || !xy) return;
	if (n < 3 || n > ZY__CORNERS) {
		zy__fail("zy_fill_poly: a shape of %d corners: 3 to %d", n, ZY__CORNERS);
		return;
	}
	for (i = 0; i < 2 * n; i++) px[i] = zy__pxf(app, xy[i]);
	zy__poly(app, px, n, color);
}

void zy_line(zy_app *app, float x0, float y0, float x1, float y1, float width, zy_color color)
{
	float ax, ay, bx, by, r, dx, dy, len, xy[2 * ZY__CORNERS];
	int n, i, k = 0;

	if (!zy__can_draw(app, "zy_line") || width <= 0) return;
	ax = zy__pxf(app, x0);
	ay = zy__pxf(app, y0);
	bx = zy__pxf(app, x1);
	by = zy__pxf(app, y1);
	r = zy__pxf(app, width) / 2;
	dx = bx - ax;
	dy = by - ay;
	len = sqrtf(dx * dx + dy * dy);
	if (len < 0.01f) {
		/* No length: its two round ends are one dot */
		zy__round(app, ax - r, ay - r, 2 * r, 2 * r, r, 0, color);
		return;
	}
	dx /= len;
	dy /= len;
	/* The stroke with its round ends as one shape with no dent: half a
	 * circle round the far end, then half a circle round the near one */
	n = cuts(r, CORNER_MAX / 2);
	for (i = 0; i <= n; i++) {
		const float a = -PI / 2 + PI * (float)i / (float)n, c = cosf(a) * r, s = sinf(a) * r;

		xy[k++] = bx + c * dx - s * dy;
		xy[k++] = by + c * dy + s * dx;
	}
	for (i = 0; i <= n; i++) {
		const float a = PI / 2 + PI * (float)i / (float)n, c = cosf(a) * r, s = sinf(a) * r;

		xy[k++] = ax + c * dx - s * dy;
		xy[k++] = ay + c * dy + s * dx;
	}
	zy__poly(app, xy, k / 2, color);
}
