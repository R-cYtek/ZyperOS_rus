/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CARDWORK_H
#define ZYPEROS_CARDWORK_H

/* A card's slow work, off the launcher's loop.
 *
 * A card can stop taking bytes for seconds: one that is full of small files, or
 * whose fast part is used up, takes half a megabyte a second and pauses in
 * between. A write, a sync or a delete then waits in the kernel, and a delete
 * waits for every byte of the file that is still on its way to the card. File
 * Transfer's server is a slice of the loop that draws the screen and reads the
 * buttons (src/httpd.h), so a loop that made those calls itself stood as long:
 * after a minute its watchdog turns the screen off, and after two it starts the
 * handheld again (src/wdog.h).
 *
 * So a transfer's writes, its last sync and the delete of a stopped file's part
 * are jobs on the card's line: one after another in the order they were added,
 * on a thread of the line's own, one line for each card. A job that writes puts
 * its bytes on the card itself (cardwork_write), not in the kernel's memory for
 * later, so a line with no job left has nothing on its way.
 *
 * Everything here but the jobs is the loop's, on its one thread. A job gets what
 * it works on by its context and touches nothing of the loop's. */

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

/* A job, kept in what it works on (as its first member), so that adding one asks
 * for no memory. Whoever added it leaves it alone until `over` */
typedef struct cardwork {
	struct cardwork *next;
	void           (*job)(struct cardwork *w);
	void           (*over)(struct cardwork *w);
} cardwork;

/* The line of the card that has the device `dev` (a stat's st_dev) */
int cardwork_line(dev_t dev);

/* `job` after every job already on `line`; once it has run, `over` (or NULL) on
 * the loop's thread, from cardwork_poll. Where the system has no thread left for
 * the line, the job is run here and now */
void cardwork_add(int line, cardwork *w, void (*job)(cardwork *w), void (*over)(cardwork *w));

/* The `over` of each job that has run since the last call: how many. Once a pass
 * of the loop */
int cardwork_poll(void);

/* Whether every line rests: no job whose `over` has not been called */
bool cardwork_idle(void);

/* The same, asked by what writes to a card on the loop itself and is to find
 * nothing on its way there. While it is asked, pass after pass, no file's new
 * bytes go to any line (cardwork_open), so that the lines come to their end */
bool cardwork_rest(void);
bool cardwork_open(void);

/* A job's: `n` bytes of `b` at `at` in `fd`, on the card when it returns (its
 * bytes: what the file system keeps of them is the last fsync's). 0, or -1 with
 * errno */
int cardwork_write(int fd, const void *b, size_t n, off_t at);

#endif
