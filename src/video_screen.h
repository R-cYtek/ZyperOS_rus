/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_VIDEO_SCREEN_H
#define ZYPEROS_VIDEO_SCREEN_H

#include "app.h"
#include "ds/bottom_menu.h"
#include "ds/tabs.h"

/* MP4's video pages (src/video_screen.c, DESIGN.md 11.93) */

/* A video of the queue, by its path: whether it is an episode of a show,
 * where it is among the library's tracks (-1 not there), and the name of its
 * season ("Season 2"). False with no season to name. */
bool video_is_episode(const char *track);
int  video_index(const char *track);
bool video_season_of(const char *track, char *out, size_t n);
/* The season of `track`: its first episode among the library's tracks, how
 * many it has (0 for no episode), and its name; and what a row says of one */
int  video_season_tracks(const char *track, int *first, char *name, size_t n);
void video_row_words(int track, char *name, size_t n, char *end, size_t en);
/* The library's video `track` played from where it was left, its show as the
 * queue */
void video_play(int track);
/* The film that is album `film` played, with the films among the albums `al`,
 * the list it is picked from, on L1 and R1 */
void video_films(const int *al, int n, int film);
/* What a video's Details say of the library's video `track`, copies all: its
 * name, its show and which it is ("Night Ferry · S1 E3") or a film's year,
 * and what is left of it, how long it is, or that it is watched. "" for one
 * there is nothing of. And the same as the bottom menu's heading. */
typedef struct { char title[160], by[208], facts[64]; } video_words;
void video_about(int track, video_words *w);
void video_about_head(ds_bottom_menu *m, const video_words *w);
/* What the next card says of `track`, after `now`: "4 · Two Lamps", with the
 * season before it where that one is new */
void video_next_name(const char *track, const char *now, char *out, size_t n);
/* `track` played to its end with nothing going on by itself: what is left to
 * say, the show's next episode or that it, or the film, is finished */
void video_end_words(const char *track, char *out, size_t n);

/* What `query` finds in the shows, the films and the episodes: how many, and
 * the list of them. With `tabs` it is one of a page's tabs, which L1 and R1
 * turn (src/mpage.h). How it was left. */
typedef struct mpage mpage;
typedef struct { const ds_tabs *tabs; bool (*turn)(mpage *p, int dir); } video_tabs;
int      video_found(const char *query);
mp4_exit video_found_page(app *a, const char *query, const video_tabs *tabs);

/* The page of show `al`: its episodes, a tab for each of its seasons on L1
 * and R1, the cursor on the episode to watch. `now` opens straight onto the
 * player, with the page under it. How it was left. */
mp4_exit video_show_page(app *a, int al, bool now);

/* What a video is called over its picture: "S1 E3 · Harbor Watch" for an
 * episode, a film's title. `track` is relative to the card. False for one
 * the library does not have. */
bool video_title(const char *track, char *out, size_t n);

/* For --shot (--music video-PAGE [N [ROW]]): one frame of the page `page`
 * ("library" on its row `arg`; "list" `arg`, 0 to 3; "show", the `arg`th on the
 * card), the cursor on `row`, a show's counted through every season */
void video_shot(app *a, const char *page, int arg, int row);

/* A video's Repeat, MENU's row and a video's Loop alike, kept */
void video_repeat_set(muq_mode mode);

#endif
