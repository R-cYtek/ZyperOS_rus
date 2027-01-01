/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CLIP_SCREEN_H
#define ZYPEROS_CLIP_SCREEN_H

/* A clip of a rewind opened from Album (DESIGN.md 11.68): Diatom shows it
 * in the game's own core and has its keys (diatom/src/main.c, clip_show), and
 * X there pauses it for the menu here: Play from Here, Loop, Save This Frame,
 * Trim, Name and Export as Video. MENU while the game is played on from it
 * has another: Continue and Back to Clip. */
#include "album_state.h"

#include <stdbool.h>

/* Whether A plays what is at place `i` of those in sight: a clip, a recording,
 * a deleted one too, or a video of the Immich server's */
bool clip_plays(const album_state *st, int i);

/* The one at place `at`, and those L1 and R1 go on to from it, until B: a clip
 * in its game's core, the others on MP4's player (src/video_player.h). The
 * place to stand on after. What was saved from them (a part, a frame, a video)
 * is in the list. */
int clip_open(album_state *st, int at);

/* A file saved while a clip is shown, by its path on the card: from
 * on_hotkey (src/main.c), and nothing while a game is played */
void clip_saved(const char *path);

/* How a trim goes that runs beside the screen (cliptrim.h), said as it ends:
 * at every poll. And what was trimmed, into Album's pictures: its page's. */
void clip_trimmed(void);
void clip_trimmed_in(album_state *st);

/* --album viewer-clip-menu, viewer-clip-menu-end, viewer-clip-played: its menu
 * over picture `at`, on its last row, or the one while its game is played on
 * from it, for a shot */
void clip_menu_shot(album_state *st, int at, bool played, int loop, bool end);
/* The video at `at` on MP4's player, as vplay_side_shot has it */
void clip_video_shot(album_state *st, int at, const char *what);
/* Why the clip at `at` is not played, the `k`-th of the messages, for a shot */
void clip_said_shot(album_state *st, int at, int k);

#endif
