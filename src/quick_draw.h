/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_QUICK_DRAW_H
#define ZYPEROS_QUICK_DRAW_H

/* Quick Settings as it is drawn (DESIGN.md 11.99): what the sheet holds in
 * a frame (src/quick.c fills it) and the functions that put it on the
 * screen (src/quick_draw.c).
 *
 * NOTHING IS DRAWN NEW IN A FRAME THAT MOVES. Everything that stands still
 * is a texture made before: the sheet's ground with its top line, a page
 * with its tiles as they are with the cursor elsewhere, a tile as it is
 * under the cursor, a level's steps. A frame of the curtain, of a page's
 * turn or of the cursor's glide is copies of those and a few fills. A
 * texture is made again only when what it shows changed (quick_draw_ready),
 * so a press costs the one tile it switched. A line of the tile under the
 * cursor that is too long for its place is the one text a frame draws: it
 * slides (ui_text_marquee). */

#include "quick.h"
#include "tween.h"

typedef struct {
	app *a;
	quick_where where;
	bool over_menu;         /* B returns one level, MENU leaves both */
	quick_plan plan;
	const quick_tile *tile[QUICK_TILES];   /* by place, as plan.at */
	quick_state st[QUICK_TILES];           /* by place: this frame's */
	const char *name[QUICK_TILES];         /* by place: the tile's name now */
	int cur;                /* the place under the cursor */
	int was;                /* the place it left, while the fill is on its way; -1 none */
	tween fx, fy, fw, fh;   /* the cursor's fill, in units on its page */
	tween turn;             /* the page shown: 0 the first, 0.5 half way to the second */
	float down;             /* the sheet: 0 above the screen, 1 at rest */
	unsigned dip_at;        /* when the press that switched a tile came, for its dip; 0 none */
	unsigned played_ms;     /* the song's clock: it runs while the song plays */
} quick_view;

/* A name's widths for the layout (src/quick_layout.h), as the sheet draws
 * it: on one line, and on two lines at its best break (the longer of the
 * two; the same for one word) */
void quick_measure(const char *name, int *name_w, int *two_w);

/* Keep the screen the sheet comes over as one picture: `under` draws it,
 * straight into the picture. False when it cannot be kept. */
bool quick_draw_open(quick_view *v, void (*under)(app *a));
/* The still goes; the tiles' textures stay for the next time */
void quick_draw_close(void);
/* What quick_draw_ready makes */
typedef enum {
	QUICK_MAKE_ALL,     /* all that is stale, the parts in sight first */
	QUICK_MAKE_SIGHT,   /* the parts in sight alone: the sheet's ground with its top line, the
	                     * page shown, the cursor's tiles, the levels */
	QUICK_MAKE_AHEAD    /* those, ahead of an opening: the top line only if there is none, since
	                     * its clock is made again in the frame that opens */
} quick_make;

/* Make what is stale: at most `most` textures a call, 0 for all of them.
 * True once none of what it looked at is stale. */
bool quick_draw_ready(quick_view *v, int most, quick_make what);

/* What the frame at `now` would show, as one number: the loop draws a frame
 * only when it changed (src/pace.h) */
unsigned quick_draw_picture(quick_view *v, unsigned now);
/* A line of the tile under the cursor is on its way through its place now, so
 * every frame counts; false in the marquee's two rests, and where all fits */
bool quick_draw_slides(const quick_view *v);
/* One frame, at `now` on the motion's clock; the caller presents it */
void quick_draw_frame(quick_view *v, unsigned now);
/* The same frame as a small picture: drawn at the canvas's size and set
 * into `stage`, over what the caller drew there (quick_scene) */
void quick_draw_scene(quick_view *v, SDL_Rect stage, unsigned now);
/* Every texture goes: the renderer is about to */
void quick_draw_forget(void);

#endif
