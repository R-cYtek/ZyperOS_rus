/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
#ifndef ZYPEROS_EQTUNE_FOLLOW_H
#define ZYPEROS_EQTUNE_FOLLOW_H

/* The speaker's tuning (eqtune.h) in the one program that owns the output
 * (src/mixbus.c): the shared file mapped, its settings followed, and the
 * chain run on the sum of what plays.
 *
 * The launcher makes the file from the handheld's profile (src/spktune.c)
 * and keeps two things in it current: whether the player has the tuning on
 * (the settings' `on`) and whether the sound is on the speaker now (`hold`).
 * A recording or a share holds it off for as long as it listens
 * (src/speakerhold.h). The output opens a tune_follow as its device opens,
 * and calls tune_follow_ready then tune_follow_sum on every block. Nothing is
 * said over a socket, so an output that starts late, or again, has the
 * settings as they are.
 *
 * A handheld with no profile has no file: the open finds none and every
 * block after costs one test.
 *
 * POSIX (open, mmap): eqtune.h itself stays free of both. */

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "eqtune.h"
#include "speakerhold.h"

/* The file mapped, or NULL. `create`: made, and its folder, when it is not
 * there, for the one that writes the settings; a file that is not a
 * tuning's yet starts bypassed. Else it is only looked for: `*writable`
 * says whether the meters can be left in it. */
static inline volatile tune_share *tune_share_map(int create, int *writable)
{
	const char *path = tune_share_path();
	volatile tune_share *s;
	struct stat st;
	int fd, rw = 1;
	void *m;

	if (create) {
		char dir[256];
		const char *slash = strrchr(path, '/');

		if (slash && slash != path && (size_t)(slash - path) < sizeof dir) {
			memcpy(dir, path, (size_t)(slash - path));
			dir[slash - path] = '\0';
			if (mkdir(dir, 0755) != 0 && errno != EEXIST) return NULL;
		}
		fd = open(path, O_RDWR | O_CLOEXEC | O_CREAT, 0666);
	} else {
		fd = open(path, O_RDWR | O_CLOEXEC);
		if (fd < 0) {
			rw = 0;
			fd = open(path, O_RDONLY | O_CLOEXEC);
		}
	}
	if (fd < 0) return NULL;
	if (fstat(fd, &st) != 0 || (st.st_size < (off_t)sizeof(tune_share) &&
	                            (!create || ftruncate(fd, sizeof(tune_share)) != 0))) {
		close(fd);
		return NULL;
	}
	if (create) fchmod(fd, 0666);    /* every program that plays leaves its meters */
	m = mmap(NULL, sizeof(tune_share), rw ? PROT_READ | PROT_WRITE : PROT_READ, MAP_SHARED, fd, 0);
	close(fd);
	if (m == MAP_FAILED) return NULL;
	s = m;
	if (s->magic != TUNE_SHARE_MAGIC) {
		tune_params p;

		if (!create) {
			munmap(m, sizeof(tune_share));
			return NULL;
		}
		memset(m, 0, sizeof(tune_share));
		tune_defaults(&p);
		tune_share_put(s, &p);
		s->in_db = s->out_db = -120.0f;
		TUNE_STORE(&s->magic, TUNE_SHARE_MAGIC);
	}
	if (writable) *writable = rw;
	return s;
}

typedef struct {
	tune_state           t;
	volatile tune_share *share;      /* NULL: no tuning on this handheld */
	int                  writable;   /* the meters go back */
	int                  fd;         /* the file again, to ask for a capture's hold */
	uint32_t             seen, held; /* tune_share_take's */
	float                buf[TUNE_SEG * 2];
} tune_follow;

static inline void tune_follow_close(tune_follow *f)
{
	if (!f->share) return;
	munmap((void *)f->share, sizeof(tune_share));
	if (f->fd >= 0) close(f->fd);
	f->share = NULL;
}

/* A device opening at `rate`: the file looked for, and the chain at its
 * settings with no move. `speaker`: the device can be the speaker at all, not
 * a headset or a DAC. A follow open already is closed first; one never opened
 * is all zeros. */
static inline void tune_follow_open(tune_follow *f, int rate, bool speaker)
{
	tune_params p;

	tune_follow_close(f);
	memset(f, 0, sizeof *f);
	f->seen = 1;
	f->held = 2;
	tune_init(&f->t, rate, 32768.0f);
	if (!speaker || !(f->share = tune_share_map(0, &f->writable))) return;
	f->fd = open(tune_share_path(), O_RDONLY | O_CLOEXEC);
	if (tune_share_take(f->share, &f->seen, &f->held, speakerhold_held(f->fd), &p)) tune_jump(&f->t, &p);
}

/* The settings taken when they changed: whether tune_follow_sum would change
 * a sample. False, the block is the speaker's as it is. */
static inline bool tune_follow_ready(tune_follow *f)
{
	tune_params p;

	if (!f->share) return false;
	if (tune_share_take(f->share, &f->seen, &f->held, speakerhold_held(f->fd), &p)) tune_set(&f->t, &p);
	return tune_active(&f->t);
}

/* `frames` interleaved stereo frames of a sum through the chain, in place.
 * The sum is 16-bit sound's scale and may stand over it; the chain's limiter
 * holds what leaves under its ceiling. */
static inline void tune_follow_sum(tune_follow *f, int32_t *sum, int frames)
{
	int at = 0, i;

	while (at < frames) {
		const int n = frames - at < TUNE_SEG ? frames - at : TUNE_SEG;
		int32_t *s = sum + at * 2;

		for (i = 0; i < n * 2; i++) f->buf[i] = (float)s[i];
		tune_run_f(&f->t, f->buf, n);
		for (i = 0; i < n * 2; i++) s[i] = (int32_t)lrintf(f->buf[i]);
		at += n;
	}
	if (f->writable) tune_share_meter(f->share, &f->t);
}

#endif
