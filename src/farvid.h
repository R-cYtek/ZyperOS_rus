/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_FARVID_H
#define ZYPEROS_FARVID_H

/* A video of a server's, brought in parts for MP4's player (src/farwin.h has
 * the window they go through, src/mp4d/far.h the other side): 32 MB of it in
 * memory at most, and nothing on the card. One request reads on from where the
 * player is and waits while the window is full; a seek, or a file whose index
 * is at its end, begins another at the new place. No answer, and it is asked
 * again while a reader can still make progress.
 *
 * Nothing here knows the server: `where` says it. */
#include "net.h"

#include <stdbool.h>
#include <stddef.h>

/* The request for the file: url, headers, interface, address, its words in
 * the caller's own memory. Asked on the video's thread before each request,
 * so it may wait, and asks farvid_wanted several times a second as it does.
 * False: none now (no network), and it is asked again. */
typedef bool (*farvid_where)(void *ctx, net_req *q);
/* The server said no (401, 403, 404...): true, it is asked again. It may wait
 * as farvid_where may. */
typedef bool (*farvid_no)(void *ctx, int http);
typedef struct {
	farvid_where where;
	farvid_no    no;            /* NULL: a no is a no */
	bool       (*cut)(void *ctx);    /* the request under way ends (another network), and `where` is asked again; NULL for never */
	bool       (*stop)(void *ctx);   /* the video ends; NULL for never */
	void       (*done)(void *ctx);   /* the thread is done with ctx */
	void        *ctx;
} farvid_from;

/* The path MP4 plays it by, under the card's root. False: no memory for it.
 * One at a time: another ends the one before. */
bool farvid_open(const farvid_from *from, char *path, size_t n);
/* A PLAY or a STOP has gone to the player before: what it reads ends there,
 * and this only a moment later. */
void farvid_close(void);

/* For farvid_where and farvid_no as they wait: the player hears that the
 * launcher is there, and false says the video is not wanted any more */
bool farvid_wanted(void);
/* What a launcher that died left behind: once, at the start */
void farvid_init(void);

typedef enum {
	FARVID_NONE,
	FARVID_COMES,
	FARVID_AWAY,                /* no network, or no answer: asked again */
	FARVID_NO,                  /* the server does not give it */
	FARVID_TIMEOUT              /* the requested range stopped advancing */
} farvid_state;
/* A manual pause suspends the deadline. A buffering pause needs data. */
void farvid_playback(bool paused, bool buffering);
farvid_state farvid_now(void);
/* The player is to be held, and `held` whether it is: what is here ends soon,
 * or not enough has come yet to go on. Never once the server said no: what is
 * here plays, and the player says that the rest is not. `s` is the video's length, for how many
 * bytes a second of it is; 0 where it is not known. */
bool farvid_short(double s, bool held);
/* A reader is at a place that has not come: after a jump to one, or as the
 * file is opened. Never once the server said no. */
bool farvid_waits(void);
/* How much of the file came over the network, for the log and the checks */
long long farvid_came(void);

#endif
