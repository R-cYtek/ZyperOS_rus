/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ZYPEROS_SDLQ_H
#define ZYPEROS_SDLQ_H

/* The next event in SDL's queue, as it stands: false for none. Pump first.
 *
 * A loop of SDL_PollEvent does not empty the queue. It ends at a mark of SDL's
 * own, and a wait that ran out (desk_wait) leaves one there, as does a loop
 * left before its end (MENU let go ends a poll): what came after the mark
 * stayed, so a flush threw nothing away, and a press made in a game was the
 * menu's over it. SDL_PeepEvents passes the mark. */
#include <SDL.h>
#include <stdbool.h>

static inline bool sdlq_next(SDL_Event *e)
{
	return SDL_PeepEvents(e, 1, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT) == 1;
}

#endif
