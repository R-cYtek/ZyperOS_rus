/* SPDX-License-Identifier: GPL-3.0-only */
/* VHS Effect over a video (DESIGN.md 11.93): the picture, the player's words,
 * its keys and its Details as a video tape shows them. The words, the keys and
 * the time bar are diatom/src/tapelook.h's (deck_draw), whose code this is
 * built from, as a clip's in Diatom are; Details is this file's. */
#ifndef ZYPEROS_VIDTAPE_H
#define ZYPEROS_VIDTAPE_H

#include "ds/bottom_menu.h"
#include "../diatom/src/tapelook.h"

/* Whether it is on, kept for each of the three: on for a clip of a rewind until
 * turned off, off for a film and for a recording of a game until turned on; and
 * turned */
typedef enum { VT_OF_FILM, VT_OF_CLIP, VT_OF_RECORDING, VT_OF } vt_of;
bool vidtape_on(vt_of what);
void vidtape_turn(vt_of what);

/* `s` in the interface's own face, for what a recorder's letters have not; as
 * deck_view has it. Good for the next few. NULL where it was not drawn. */
const tape_word *vidtape_word(const char *s);

/* One frame of it over the whole screen, in place of the picture and of all
 * that is drawn over it: `v` without its time, its face and what is laid over
 * it, which are this file's, and where the picture stands on the screen and
 * what part of it. True while it moves by itself. */
bool vidtape_draw(SDL_Renderer *r, deck_view *v, const SDL_Rect *pic, const SDL_Rect *src);
/* Details on the next frames, over the picture; NULL as it closes */
void vidtape_menu(const ds_bottom_menu *m);
/* The player opens: nothing of the last one is on it. With `still`, a shot's:
 * all of it in its place */
void vidtape_reset(bool still);

#endif
