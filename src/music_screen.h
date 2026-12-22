/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MUSIC_SCREEN_H
#define ZYPEROS_MUSIC_SCREEN_H

#include "app.h"

/* MP4's music pages (src/music_screen.c, DESIGN.md 11.86) */

/* The Library, MP4's first page on a card with music: `now` opens straight
 * onto Now Playing when something plays or is paused. How MP4 was left. */
mp4_exit music_library(app *a, bool now);

/* Album `al`'s page: its cover and its songs, in the order they play */
mp4_exit music_album_page(app *a, int al);

/* For --shot: one frame of the page `page` ("library", "artists", "songs",
 * "artist", "album"), `arg` its artist or album, the cursor on `row` */
void music_shot(app *a, const char *page, int arg, int row);

#endif
