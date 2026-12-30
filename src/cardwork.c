/* SPDX-License-Identifier: GPL-3.0-only */
#include "cardwork.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>

/* A handheld's two cards, and one for a device beyond them */
#define LINES 3

static struct {
	dev_t     dev;
	bool      taken;
	bool      thread;
	cardwork *first, *last;         /* to run; g_m's, as `more` is */
	pthread_cond_t more;
} g_line[LINES] = {
	{ .more = PTHREAD_COND_INITIALIZER }, { .more = PTHREAD_COND_INITIALIZER }, { .more = PTHREAD_COND_INITIALIZER },
};

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static cardwork *g_ran, *g_ran_last;    /* run, their `over` to call; g_m's */
static int       g_left;                /* jobs whose `over` has not been called */
static int       g_asked;               /* cardwork_rest was asked: 2 in this pass, 1 in the last */

int cardwork_line(dev_t dev)
{
	int i;

	for (i = 0; i < LINES - 1; i++) {
		if (!g_line[i].taken) break;
		if (g_line[i].dev == dev) return i;
	}
	g_line[i].taken = true;
	g_line[i].dev = dev;
	return i;
}

static void *work(void *arg)
{
	int line = (int)(long)arg;

	for (;;) {
		cardwork *w;

		pthread_mutex_lock(&g_m);
		while (!(w = g_line[line].first)) pthread_cond_wait(&g_line[line].more, &g_m);
		if (!(g_line[line].first = w->next)) g_line[line].last = NULL;
		pthread_mutex_unlock(&g_m);
		w->job(w);
		pthread_mutex_lock(&g_m);
		w->next = NULL;
		if (g_ran_last) g_ran_last->next = w;
		else g_ran = w;
		g_ran_last = w;
		pthread_mutex_unlock(&g_m);
	}
	return NULL;
}

void cardwork_add(int line, cardwork *w, void (*job)(cardwork *w), void (*over)(cardwork *w))
{
	pthread_t t;

	*w = (cardwork){ .job = job, .over = over };
	if (!g_line[line].thread) {
		if (pthread_create(&t, NULL, work, (void *)(long)line) != 0) {
			/* Nothing waits on a line that has never had its thread */
			job(w);
			if (over) over(w);
			return;
		}
		pthread_detach(t);
		g_line[line].thread = true;
	}
	g_left++;
	pthread_mutex_lock(&g_m);
	if (g_line[line].last) g_line[line].last->next = w;
	else g_line[line].first = w;
	g_line[line].last = w;
	pthread_cond_signal(&g_line[line].more);
	pthread_mutex_unlock(&g_m);
}

int cardwork_poll(void)
{
	cardwork *w, *next;
	int n = 0;

	if (g_asked > 0) g_asked--;
	pthread_mutex_lock(&g_m);
	w = g_ran;
	g_ran = g_ran_last = NULL;
	pthread_mutex_unlock(&g_m);
	for (; w; w = next, n++) {
		next = w->next;                     /* `over` may free it */
		g_left--;
		if (w->over) w->over(w);
	}
	return n;
}

bool cardwork_idle(void) { return g_left == 0; }

bool cardwork_rest(void)
{
	if (g_left) g_asked = 2;
	return !g_left;
}

bool cardwork_open(void) { return g_asked == 0; }

int cardwork_write(int fd, const void *b, size_t n, off_t at)
{
	const char *p = b;
	size_t left = n;

	while (left > 0) {
		ssize_t w = pwrite(fd, p, left, at + (off_t)(n - left));

		if (w < 0 && errno == EINTR) continue;
		if (w <= 0) {
			if (!w) errno = EIO;
			return -1;
		}
		p += w;
		left -= (size_t)w;
	}
#ifdef __linux__
	/* On the card now, the bytes alone. A file system without the call has
	 * them out by the fsync at the file's end */
	if (n && sync_file_range(fd, at, (off_t)n, SYNC_FILE_RANGE_WAIT_BEFORE | SYNC_FILE_RANGE_WRITE |
	                         SYNC_FILE_RANGE_WAIT_AFTER) != 0 &&
	    errno != ENOSYS && errno != EINVAL && errno != ESPIPE) return -1;
#endif
	return 0;
}
