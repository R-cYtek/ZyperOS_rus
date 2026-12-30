/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LYRRUN_H
#define ZYPEROS_LYRRUN_H

#include <stdbool.h>

#include "library.h"

/* Get Lyrics: a run that asks LRCLIB for the words of each song that has
 * none (src/lyrfetch.h has its rules) and writes what it gets beside the
 * song as its .lrc file, which the Lyrics page reads (src/lyrics.h).
 *
 * As Album Art's run (src/mp4art.h): polled from a screen's loop and never
 * waited on, one request at a time on the launcher's async slot (net.h).
 *
 * THE BUDGET. LRCLIB allows a client that names itself about 90 requests a
 * minute from one address, with a small number at once, and refills it
 * steadily (its documentation, read 2026-12-30; the figures may change). A
 * request every 400 ms was 150 a minute: the first songs came, then it said
 * no. So a run has a budget under that, LR_PER_MIN with LR_BURST at once,
 * which outlives the run (closing the panel and opening it again gives
 * nothing back), and every "too many" makes it smaller for the run.
 *
 * WHAT AN ANSWER MEANS. A 404 is a song LRCLIB does not have, not a failure.
 * A 429 (too many) and a 503 (the server is full) are LRCLIB asking for
 * time: the same song is asked about again when its Retry-After is over, a
 * second for most, and longer each time it says so again; LR_TRIES of them
 * for one song end the run, which says the service is busy. A 503 was a
 * failure before and three of them "no network", so a second of a full
 * server ended a run on a network that was well. Any other refusal is that
 * one song's failure, and LR_REFUSED of them in a row end the run the same
 * way.
 *
 * Only no answer at all speaks of the network, and a slow line is not a lost
 * one: where a name takes 15 s to find and one request in three gets nothing
 * in 30, three in a row come by chance in most runs over fifty songs, and
 * three ended the run. So the song is asked about again after 5, 15 and 30 s,
 * as Achievements and Cheats do it (src/radl.c, src/cheatsdl.c); one with no
 * answer after that has failed and the next has its turn, since a song that
 * LRCLIB is too slow over must not hold those behind it. A second song with
 * none in a row, LR_SILENT requests, and the network has gone. One answer,
 * of any kind, and all of it starts again.
 *
 * A song that failed is remembered by nobody, so the next run asks about it
 * again. Each failure is a line in the log with its HTTP status or curl's
 * own.
 *
 * A song that already has its .lrc file when its turn comes is passed over
 * with no request: the file is looked for then and not before, so a run
 * over thousands of songs starts at once.
 *
 * A run holds its songs by their paths, and makes one song's job (its names,
 * its length, where its words go: 2 KB) when that song's turn comes. A run
 * over ten thousand songs was ten thousand jobs before, 21 MB, made and then
 * copied on the thread that draws. */

#define LR_GAP_MS      400      /* from one request's start to the next's, at the least */
#define LR_PER_MIN     80       /* the budget: requests a minute */
#define LR_BURST       5        /* ...of which this many may go one after another */
#define LR_EACH_MAX_MS 3000     /* a request's share after "too many" again and again */
#define LR_BUSY_MS     60000    /* a 429 that does not say how long */
#define LR_TRIES       6        /* a busy server asked this often about one song */
#define LR_WAIT_MAX_MS 120000   /* asked to wait longer than this, the run ends and says why */
#define LR_REFUSED     10       /* songs refused in a row that end a run */
#define LR_ODD         3        /* pages in a row that are not LRCLIB's: a hotspot's own, no network */
#define LR_ASK_S       30       /* a request's time, the name's look-up in it (20 was too short for a slow line) */
#define LR_ASKS        4        /* a song with no answer is asked about this often */
#define LR_SILENT      (2 * LR_ASKS)   /* requests with no answer in a row: the network has gone */
#define LR_SAY_MS      2000     /* a wait this long is said on the screen */

typedef struct {
	char song[LIB_PATH];              /* its path from the card, the caller's name for it */
	char title[160], artist[160], album[160];
	int  seconds;                     /* its length; 0 not known */
	char lrc[LIB_PATH * 2];           /* where its words go, whole */
} lyrrun_job;

/* A miss belongs to the names and duration sent to LRCLIB. Zero means an
 * old record that did not say what was sent. */
unsigned long long lyrrun_key(const lyrrun_job *j);

typedef struct {
	int  done, n;                     /* songs finished, of how many */
	int  found, missing, failed, had; /* written; LRCLIB has none; no answer; had its file already */
	char now[330];                    /* "Song - Artist", the one being asked about */
	/* A song the last step settled with no words (LRCLIB has none, or it is
	 * an instrumental), for the caller to remember: "" none. Seen once. */
	char none[LIB_PATH];
	unsigned long long none_key;       /* the request that got that answer */
	bool landed;                      /* ...or one whose words were written on the last step */
	unsigned wait_ms;                 /* LRCLIB or the network is given time: what is left of it, 0 none */
	char problem[96];                 /* why it stopped early, or "" */
} lyrrun_status;

/* A run's songs, in the order they are asked about: each its path from the
 * card. Begin one with { 0 }. */
typedef struct { char **song; int n, cap; } lyrrun_list;
bool lyrrun_list_add(lyrrun_list *l, const char *song);
void lyrrun_list_free(lyrrun_list *l);

/* The job of `song`, asked for when its turn comes. False: it is no song to
 * ask about any more (gone from the library since the run was listed), and
 * the run passes it over. */
typedef bool (*lyrrun_job_fn)(const char *song, lyrrun_job *out);

/* What a run says when it stops early */
typedef struct {
	const char *no_network;   /* nothing answers any more */
	const char *busy;         /* LRCLIB has no time for it */
	const char *card;         /* the words cannot be written */
} lyrrun_words;

/* Start a run over `l`, which is the run's from here: `l` is left empty,
 * whether the run began or not. `reply` is where a reply is kept while it
 * is read; `base` LRCLIB's address (LF_BASE; a check's own). */
bool lyrrun_begin(lyrrun_list *l, lyrrun_job_fn job, const char *reply, const char *base,
                  const lyrrun_words *words);
/* One step; 0 when the run is over */
int  lyrrun_step(unsigned now);
void lyrrun_status_get(lyrrun_status *st);
void lyrrun_cancel(void);

#endif
