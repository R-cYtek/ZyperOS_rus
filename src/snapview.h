/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SNAPVIEW_H
#define ZYPEROS_SNAPVIEW_H

#include <stdbool.h>

#include <SDL.h>

/* A video snap's pictures, the launcher's half: the newest one the daemon
 * put in the snap's frames (src/snapframe.h, written by src/mp4d/snap.c), as
 * a YUV texture, the way src/mp4video.c reads MP4's. Apart from that file so
 * the two can be on screen at once and neither ever shows the other's.
 *
 * Each new request gets a nonzero identity. Send it with the path and
 * keep it through hold and release. File opens can finish out of order. */
unsigned snapv_begin(void);

/* Whether a newer picture of the snap asked for is waiting: two atomic
 * reads, no copy, for a loop deciding whether a frame is worth drawing. */
bool snapv_pending(void);

/* A newer picture uploaded: true when the texture changed. */
bool snapv_update(SDL_Renderer *r);

/* The picture to draw, or NULL before the asked-for snap's first one. Its
 * size in `w` and `h`, its pixels' own shape counted; and in `src` the part
 * of the texture it is in, to draw from (a snap smaller than 640x480 is in
 * the corner of a texture of that size: mpf_tex_size). Any may be NULL. */
SDL_Texture *snapv_texture(int *w, int *h, SDL_Rect *src);

/* The texture given back: when the snap stops, and before the renderer goes. */
void snapv_release(void);
/* Moving within Grid: retire the picture but reuse its allocation. */
void snapv_hide(void);

#endif
