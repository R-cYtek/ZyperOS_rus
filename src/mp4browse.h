/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MP4BROWSE_H
#define ZYPEROS_MP4BROWSE_H
#include "mpage.h"
#include "ds/pixel.h"
#include "mp4songs.h"

/* These are views of the music index and the scanned video library.
 * Playback and the queue stay with the existing players. */
typedef enum { MBR_ALBUMS, MBR_ARTISTS, MBR_CLIPS, MBR_ALL, MBR_SHOWS, MBR_FILMS, MBR_COUNT } mb_kind;
mp4_exit mp4_browser(app *a, mb_kind initial);
/* A library choice changes the current tab without nesting another browser. */
mp4_exit mp4_library_tab(app *a, mb_kind current, mb_kind *target);
mp4_exit mp4_video_library(app *a, mb_kind *target);
void mb_text_line(SDL_Renderer *r, TTF_Font *font, const char *s, int x, int cy, int width, SDL_Color ink,
                  unsigned phase, uint32_t *wait);
void mb_backdrop(SDL_Renderer *r, SDL_Texture *pic, int bottom, float opacity);
void mb_glyph(SDL_Renderer *r, ds_pixel p, int cx, int cy, int size);
void mb_image_in(SDL_Renderer *r, SDL_Texture *tex, SDL_Rect box, int radius, bool crop);
void mp4_film_shot(app *a, int row);
void mp4_episode_body(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait, int album, int track);
const ms_lib *music_model(void);
mp4_exit music_artist_open(app *a, int artist, bool play);
int video_show_next(int al);
mp4_exit video_item_open(app *a, int al, int ep);
bool video_item_more(app *a, mpage *p, int al, int ep, const int *films, int nfilms, mp4_exit *how);
void video_mark_toggle(int track);
/* The slideshow's music (src/album_show.c). A source is a word, kept as it
 * is: "fav", "all", "off", "now" (what played before), "kept:N" and
 * "list:NAME" (playlists), "album:DIR". */
#define SHOW_MUSIC LIB_PATH
bool music_show_any(void);
/* Its songs beside MP4's queue; false when it has none */
bool music_show_play(const char *src);
void music_show_name(const char *src, char *out, size_t n);
/* The menus it is chosen in, over a page: true when one was taken */
bool music_show_pick(app *a, void (*under)(app *, void *), void *ctx, bool now, char src[SHOW_MUSIC]);
#endif
