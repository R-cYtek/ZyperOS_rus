/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_GRIDCOVERS_H
#define ZYPEROS_GRIDCOVERS_H

/* The covers of a games shelf's Grid (MENU > View > Grid, DESIGN.md 11.47),
 * made at the size of a cell and kept, so a row, a page, the other end or a
 * turn back slides in whole.
 *
 * The cover row wants each picture as the file has it, 512 on its longer
 * side: 730 KB of texture for a cell of 160 x 228. The Grid kept those for
 * its window and a page either side and asked for no more until every cell
 * in sight had its own, so a held Down, up to 30 rows a second, ran past
 * them, and the smallest size, twelve across, had one row in hand each way.
 * A cell's own picture is a fifth of that or less, so the same memory holds
 * the shelf, or a long way of it each side.
 *
 * Which ones: the rows by how soon a press can bring them in (gg_walk),
 * as many as GRIDCOVERS_BYTES holds; the rest go, the longest unused first.
 * Kept by the game and not by its place on a shelf, so a shelf sorted,
 * filtered or opened again, and Favorites beside it, find what is in hand.
 * One whose picture may have changed, or that was made for another size of
 * cell, stays on the screen until its new one comes.
 *
 * Only where the art workers run (src/texload.h) and for entries drawn from
 * a cover file or a game's card: a folder, an app, Recents' Last Screen and
 * MP4's shelf keep the shelf's own textures, as do the other views. */
#include <stddef.h>

#include "app.h"
#include "texload.h"

/* What they may hold, everywhere. The Grid's full pictures took up to 46 MB
 * at the size of seven across; the smallest handhelds have 1 GB for all. */
#define GRIDCOVERS_BYTES (32u << 20)
/* Whose results they are, of texload's */
#define GRIDCOVERS_SYS (-220)

/* Whether shelf `s`'s Grid is drawn from them */
bool gridcovers_on(const app *a, int s);
/* For gg_draw: entry i's picture, asking for none (gridcovers_tend asks) but
 * an entry's that is not kept here (cf_tex_fn, gg_info's peek and art_of) */
SDL_Texture *gridcovers_tex(void *ctx, int i, int *w, int *h, float *cb);
SDL_Texture *gridcovers_peek(void *ctx, int i, int *w, int *h, float *cb);
gg_art *gridcovers_art(void *ctx, int i);
/* After each frame of the Grid: what is missing asked for, soonest first, and
 * what is past the room let go. `still`: nothing glides and no direction is
 * held, when the focused game and its neighbors get the shelf's own pictures
 * too, for the launch and the other views. `near`: no further than a page
 * for now, while something else reads the card. */
void gridcovers_tend(app *a, sysview *v, bool still, bool near);
/* On the home at rest, the focused system's shelf: its Grid's covers as A
 * would open it, the window and a page either side, so they are there with
 * it. Called again as they come; nothing to do once they are in. */
void gridcovers_ahead(app *a);
/* A finished picture: true if it was one of these */
bool gridcovers_put(app *a, texload_got *g);
/* Game i of shelf `s`'s picture may have changed: made again as it is wanted.
 * All of them are when the card's media has (snapshelf_media_gen). */
void gridcovers_changed_one(app *a, int s, int i);
/* Before a game: all let go but those in sight on shelf `v`'s Grid, none
 * when it is not in one */
void gridcovers_rest(app *a, const sysview *v);
/* All of them, before the renderer goes */
void gridcovers_free(void);
/* What they hold now, in bytes, and the most they have */
size_t gridcovers_bytes(size_t *most);

#endif
