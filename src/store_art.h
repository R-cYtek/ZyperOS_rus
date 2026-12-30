/* SPDX-License-Identifier: GPL-3.0-only */
/* The store's pictures on the screen (DESIGN.md 11.103, 11.104): an app's icon
 * and the pictures of it, as textures kept while the store is open. The
 * files are zystore's to fetch and check (`zystore art ID` into
 * Apps/.store/art/<id>/) and a thread's to read and decode
 * (src/store_run.h); a frame draws what is there and a plain plate in
 * raised where nothing is yet, and never waits for either. */
#ifndef ZYPEROS_STORE_ART_H
#define ZYPEROS_STORE_ART_H

#include "app.h"
#include "store_model.h"
#include "store_run.h"

#include <SDL.h>
#include <stdbool.h>

/* The store opened; and closed, every texture freed */
void store_art_begin(void);
void store_art_end(void);
/* The kept list is another: its apps' pictures may be too */
void store_art_list_new(void);
/* Once a pass: the look changed, a picture came or a look for pictures
 * ended, and what is drawn next is asked for again. True then: draw. */
bool store_art_tick(app *a);
/* A picture the thread made (stw_take's STW_ICON or STW_SHOT) becomes a
 * texture, on the frame; true when one was made. Its surface is freed. */
bool store_art_put(app *a, stw_req *q);

/* An app's icon in `q`, a square: the maker's picture on its plate, the
 * shelf's own (src/appicon.h), grey for a stopped app; the plain plate
 * until it is there */
void store_icon_draw(app *a, const stm_app *ap, SDL_Rect q);
/* Picture `n` of an app (1 to APPCAT_SHOTS) made `w` x `h` with
 * radius-card's corners; NULL until it is there, and for an app with none */
SDL_Texture *store_shot(app *a, const stm_app *ap, int n, int w, int h);
/* The plate where a picture will be, or where an app has none */
void store_plate(SDL_Renderer *r, SDL_Rect q, int radius);

/* zystore asked for the pictures of these apps, the first first: the app
 * in front of the player and the ones around it, STQ_ART_APPS at the most.
 * Each is asked once while the store is open; what was asked before and has
 * not started is dropped. */
void store_art_want(const stm_app *const *apps, int n);

#endif
