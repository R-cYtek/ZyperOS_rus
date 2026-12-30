/* SPDX-License-Identifier: GPL-3.0-only */
/* The store's pictures as textures (src/store_art.h) */
#include "store_art.h"

#include "appicon.h"
#include "design.h"
#include "look.h"
#include "store_run.h"
#include "theme.h"
#include "ui.h"

#include <string.h>

enum { ART_NONE, ART_ASKED, ART_THERE, ART_MISSING };

typedef struct {
	char id[ZYPACK_ID_MAX + 1];
	bool grey, installed, plain;
	int n, w, h;               /* a picture's: which, and its size; 0 for an icon */
	int state;
	SDL_Texture *tex;
	unsigned used;
} art;

/* Icons for the rows in sight in each direction and the page's, and the
 * pictures of the app under the cursor and of one page */
#define ICONS 40
#define SHOTS 12
static art g_icon[ICONS], g_shot[SHOTS];
static unsigned g_clock, g_look, g_art_gen, g_looks_gen;
static int g_theme = -1;
/* The apps whose pictures zystore has looked for while the store is open:
 * each is asked once */
static char g_looked[128][ZYPACK_ID_MAX + 1];
static int g_nlooked;

static void drop(art *e)
{
	if (e->tex) SDL_DestroyTexture(e->tex);
	memset(e, 0, sizeof *e);
}

static void drop_all(void)
{
	for (int i = 0; i < ICONS; i++) drop(&g_icon[i]);
	for (int i = 0; i < SHOTS; i++) drop(&g_shot[i]);
}

void store_art_begin(void)
{
	drop_all();
	g_nlooked = 0;
	g_look = look_gen();
	g_theme = theme_index();
	g_art_gen = stq_gen_art();
	g_looks_gen = stq_gen_looks();
}

void store_art_list_new(void)
{
	g_nlooked = 0;
}

void store_art_end(void)
{
	stw_drop_pictures();
	stq_drop_art();
	drop_all();
	g_nlooked = 0;
}

static art *find(art *v, int max, const char *id, bool grey, bool installed, int n, int w, int h)
{
	art *old = &v[0];

	for (int i = 0; i < max; i++) {
		art *e = &v[i];

		if (e->state != ART_NONE && !strcmp(e->id, id) && e->grey == grey && e->installed == installed &&
		    e->n == n && e->w == w && e->h == h) {
			e->used = ++g_clock;
			return e;
		}
		if (e->used < old->used) old = e;
	}
	/* The one longest out of sight gives its place */
	drop(old);
	snprintf(old->id, sizeof old->id, "%s", id);
	old->grey = grey;
	old->installed = installed;
	old->n = n;
	old->w = w;
	old->h = h;
	old->used = ++g_clock;
	return old;
}

static void ask(art *e)
{
	stw_req q = { .kind = e->n ? STW_SHOT : STW_ICON, .installed = e->installed, .grey = e->grey,
	              .square = look_square(), .plate = ui_rgb(theme()->raised), .n = e->n, .w = e->w, .h = e->h,
	              .radius = DS_RADIUS_CARD, .gen = g_look, .art = g_art_gen };

	snprintf(q.id, sizeof q.id, "%s", e->id);
	e->state = ART_ASKED;
	stw_ask(&q);
}

bool store_art_tick(app *a)
{
	bool came = false;

	(void)a;
	/* Corners, the accent or the theme changed: the plates are the look's */
	if (g_look != look_gen() || g_theme != theme_index()) {
		drop_all();
		g_look = look_gen();
		g_theme = theme_index();
		came = true;
	}
	if (g_looks_gen != stq_gen_looks()) {
		const char *id;

		g_looks_gen = stq_gen_looks();
		for (int k = 0; (id = stq_art_looked(k)) && g_nlooked < (int)(sizeof g_looked / sizeof g_looked[0]); k++)
			snprintf(g_looked[g_nlooked++], sizeof g_looked[0], "%s", id);
	}
	/* A picture came, or the look ended: what was missing of its apps is
	 * asked again */
	if (g_art_gen != stq_gen_art()) {
		g_art_gen = stq_gen_art();
		for (int i = 0; i < ICONS; i++)
			if ((g_icon[i].state == ART_MISSING || g_icon[i].plain) && stq_art_for(g_icon[i].id)) drop(&g_icon[i]);
		for (int i = 0; i < SHOTS; i++)
			if (g_shot[i].state == ART_MISSING && stq_art_for(g_shot[i].id)) drop(&g_shot[i]);
		came = true;
	}
	return came;
}

bool store_art_put(app *a, stw_req *q)
{
	art *v = q->kind == STW_SHOT ? g_shot : g_icon, *e = NULL;
	int max = q->kind == STW_SHOT ? SHOTS : ICONS;
	bool made = false;

	for (int i = 0; i < max && !e; i++)
		if (v[i].state == ART_ASKED && !strcmp(v[i].id, q->id) && v[i].grey == q->grey &&
		    v[i].installed == q->installed && v[i].n == q->n && v[i].w == q->w && v[i].h == q->h) e = &v[i];
	if (e && q->art != g_art_gen && (!q->surf || q->plain)) {
		/* not there when it was read, and files came since */
		e->state = ART_NONE;
		made = true;
	} else if (e && q->gen == g_look && q->surf) {
		e->tex = SDL_CreateTextureFromSurface(a->r, q->surf);
		if (e->tex) SDL_SetTextureBlendMode(e->tex, SDL_BLENDMODE_BLEND);
		e->state = e->tex ? ART_THERE : ART_MISSING;
		e->plain = q->plain;
		made = e->tex != NULL;
	} else if (e) {
		/* made for a look that is gone: asked again when next drawn */
		e->state = q->gen == g_look ? ART_MISSING : ART_NONE;
	}
	if (q->surf) SDL_FreeSurface(q->surf);
	q->surf = NULL;
	return made;
}

void store_plate(SDL_Renderer *r, SDL_Rect q, int radius)
{
	ui_round_rect(r, &q, look_square() ? 0 : radius, ui_col(theme()->raised, 255));
}

void store_icon_draw(app *a, const stm_app *ap, SDL_Rect q)
{
	bool installed = ap->inst && ap->inst->has_icon;
	art *e = find(g_icon, ICONS, ap->id, ap->kind == STM_STOPPED, installed, 0, 0, 0);

	if (e->state == ART_NONE) ask(e);
	if (e->state == ART_THERE) SDL_RenderCopy(a->r, e->tex, NULL, &q);
	else store_plate(a->r, q, (int)(q.w * APPICON_CORNER + 0.5f));
}

SDL_Texture *store_shot(app *a, const stm_app *ap, int n, int w, int h)
{
	art *e;

	(void)a;
	if (!ap->rec || n < 1 || n > ap->rec->nshots || w <= 0 || h <= 0) return NULL;
	e = find(g_shot, SHOTS, ap->id, false, false, n, w, h);
	if (e->state == ART_NONE) ask(e);
	return e->state == ART_THERE ? e->tex : NULL;
}

void store_art_want(const stm_app *const *apps, int n)
{
	const char *ids[STQ_ART_APPS];
	bool front = false;
	int m = 0;

	for (int i = 0; i < n && m < STQ_ART_APPS; i++) {
		const stm_app *ap = apps[i];
		bool looked = false;

		/* Only the list's apps have pictures there to fetch, and an app
		 * with no icon line and no picture has nothing */
		if (!ap || !ap->rec || (!ap->rec->icon.sha256[0] && !ap->rec->nshots)) continue;
		for (int k = 0; k < g_nlooked && !looked; k++) looked = !strcmp(g_looked[k], ap->id);
		if (looked) continue;
		front = front || i == 0;
		ids[m++] = ap->id;
	}
	stq_ask_art(ids, m, front);
}
