/* SPDX-License-Identifier: GPL-3.0-only */
/* A choice shown because the focus rests on it (DESIGN.md 11.10): a line
 * fills the border round its small picture in **hold-demo**, and the picture
 * grows out of it in **demo-open**; put away, it goes back in **demo-shut**
 * and stays small until the focus moves. When, and how far: no buttons and
 * no drawing. The tutorial's screensaver step (src/tour.c) and Screensaver
 * Shows' list in MENU (src/saver_choice.c) are this one; src/tourdraw.h draws
 * it for both. The games Grid's video preview (src/shelf_draw.c) is this one
 * with a time of its own (`hold`). Pure, for tools/tour-check.c. */
#ifndef ZYPEROS_RESTDEMO_H
#define ZYPEROS_RESTDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "design.h"

typedef struct {
	unsigned can;     /* the choices with something to show, a bit each */
	uint32_t from;    /* since when the focus has rested on the one it is on */
	int      hold;    /* how long its line takes; 0, **hold-demo** */
	bool     seen;    /* that one was shown and put away */
	int      of;      /* whose has grown, and how far: `a` to `b` since t0 */
	float    a, b;
	uint32_t t0;
	int      ms;
} restdemo;

/* How far it has grown: 0 in its small picture, 1 the whole of it */
static inline float restdemo_at(const restdemo *d, uint32_t now)
{
	const int t = (int)(int32_t)(now - d->t0);
	const float k = t < 0 ? 0.0f : t >= d->ms ? 1.0f : (float)t / (float)d->ms;

	return d->a + (d->b - d->a) * ds_out(k);
}

/* Shown, or on its way there */
static inline bool restdemo_up(const restdemo *d) { return d->b > 0.5f; }

static inline void restdemo_go(restdemo *d, float to, int ms, uint32_t now)
{
	d->a = restdemo_at(d, now);
	d->b = to;
	d->t0 = now;
	d->ms = ms;
}

/* The focus came to rest: its line starts from nothing */
static inline void restdemo_rest(restdemo *d, uint32_t now)
{
	d->from = now;
	d->seen = false;
}

/* Small at once, the focus just come to rest: a screen's start */
static inline void restdemo_init(restdemo *d, uint32_t now)
{
	d->a = d->b = 0.0f;
	d->t0 = now;
	d->ms = 0;
	restdemo_rest(d, now);
}

/* Back into its small picture, from wherever it has grown to */
static inline void restdemo_shut(restdemo *d, uint32_t now)
{
	if (!restdemo_up(d)) return;
	restdemo_go(d, 0.0f, DS_MS_DEMO_SHUT, now);
	d->seen = true;
}

/* The line round choice `on`, the focus's, 0 to 1; 0 while none fills */
static inline float restdemo_line(const restdemo *d, int on, uint32_t now)
{
	const int t = (int)(int32_t)(now - d->from), hold = d->hold ? d->hold : DS_MS_HOLD_DEMO;

	if (d->seen || restdemo_up(d) || on < 0 || !(d->can & 1u << on) || t <= 0) return 0.0f;
	return t >= hold ? 1.0f : (float)t / (float)hold;
}

/* The choice to have ready: the one whose line fills or that is shown, from
 * the moment it is to grow, or what was made ready would be let go in that one
 * frame; -1 for none, and nothing needs to run */
static inline int restdemo_want(const restdemo *d, int on, uint32_t now)
{
	if (restdemo_line(d, on, now) > 0.0f) return on;
	return restdemo_up(d) || restdemo_at(d, now) > 0.0f ? d->of : -1;
}

/* On the clock: a line that is whole shows its choice, until that one has
 * nothing left to show */
static inline void restdemo_tick(restdemo *d, int on, uint32_t now)
{
	if (restdemo_line(d, on, now) >= 1.0f) {
		d->of = on;
		restdemo_go(d, 1.0f, DS_MS_DEMO_OPEN, now);
	} else if (restdemo_up(d) && !(d->can & 1u << d->of)) {
		restdemo_shut(d, now);
	}
}

#endif
