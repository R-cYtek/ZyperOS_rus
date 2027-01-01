/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_FARPLAY_H
#define ZYPEROS_FARPLAY_H

/* A server's video as MP4's player plays it (src/video_player.h): what of it
 * is here (src/farvid.h) against where it plays. It is held before what is
 * here ends, since the sound and the picture would each stop where its own is
 * out, and goes on by itself once enough has come. A's own hold is told once,
 * as soon as the player has answered what it was asked before, and nothing
 * lets go of it but A.
 *
 * It knows no server and no screen: it looks at each of the player's polls
 * (mp4c_polled_by), so under Details and under the lock too. */
#include <stdbool.h>

/* A PLAY of it goes: its length in seconds as the server says, 0 where it does
 * not. And no such video any more. */
void farplay_begin(double len);
void farplay_end(void);
bool farplay_on(void);

/* It plays, or goes on by itself as soon as it can: what A's word and the play
 * mark go by, where mp4c_to_play says only what the daemon does now */
bool farplay_moves(void);
/* To stand still, and to go on: nothing where it does already */
void farplay_hold(void);
void farplay_go(void);

/* For how long it has wanted to play and was not here to, in ms; 0 while it is */
unsigned farplay_waits(void);
/* A shot's, which waits since that long */
void farplay_shot(unsigned waits);

#endif
