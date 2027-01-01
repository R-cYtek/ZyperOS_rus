/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CLIPCONTROLS_H
#define ZYPEROS_CLIPCONTROLS_H

/* A clip's controls, which are a film's: Diatom plays it, and has no font, no
 * marks and no theme, so each part of a film's controls is drawn here with the
 * code that draws it over a film, off the panel, into the file that
 * diatom/src/clipfoot.h reads. It is drawn for each clip as it starts, so it is
 * in the theme, the language and the size of the screen that are on. */

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>

/* RUN's clipfoot=, added to `keys`, its file written first: `name` is the
 * clip's. Without the file a clip has no controls over it, and plays. */
void clipcontrols_run_key(SDL_Renderer *r, const char *name, char *keys, size_t n);
/* The file, for that and for its check */
bool clipcontrols_write(SDL_Renderer *r, const char *name, const char *path);

#endif
