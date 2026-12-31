/* SPDX-License-Identifier: GPL-3.0-only */
/* See headset.h. */
#include "headset.h"

#include <fcntl.h>
#include <math.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define SECOND 1000000000ll
/* A piece is there a moment after its time, as the daemon wakes: what is
 * taken is this much older */
#define LAG    0.020
#define NEAR   0.005                  /* off by less: the frames as they are */
#define FAR    0.060                  /* by more: not a clock's drift, to its place at once */
#define FASTER 0.002                  /* 3.5 cents: not heard */

typedef struct {
	uint32_t magic, seq, rate, unused;
	uint64_t written, piece;
	int64_t  piece_ns;
} head;

void headset_close(headset *h)
{
	if (h->map) munmap((void *)(uintptr_t)h->map, HEADSET_BYTES);
	memset(h, 0, sizeof *h);
}

/* The daemon's file; a daemon that began again has a new one */
static bool there(headset *h, const char *path, int64_t now)
{
	struct stat is;
	void *m;
	int fd;

	if (now < h->look_ns) return h->map != NULL;
	h->look_ns = now + SECOND;
	/* Inspect the same open file that supplies the samples. A missing
	 * or incomplete replacement cannot authorize another old sample. */
	fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
	if (fd < 0) goto unavailable;
	if (fstat(fd, &is) != 0 || !S_ISREG(is.st_mode) || is.st_size < (off_t)HEADSET_BYTES) {
		close(fd);
		goto unavailable;
	}
	if (h->map && is.st_dev == h->dev && is.st_ino == h->ino) {
		close(fd);
		return true;
	}
	m = mmap(NULL, HEADSET_BYTES, PROT_READ, MAP_SHARED, fd, 0);
	close(fd);
	if (m == MAP_FAILED) goto unavailable;
	headset_close(h);
	h->map = m;
	h->dev = is.st_dev;
	h->ino = is.st_ino;
	h->look_ns = now + SECOND;
	return true;

unavailable:
	headset_close(h);
	h->look_ns = now + SECOND;
	return false;
}

static bool said(const headset *h, head *is)
{
	const head *m = (const head *)(const void *)h->map;

	if (__atomic_load_n(&m->magic, __ATOMIC_ACQUIRE) != HEADSET_MAGIC) return false;
	for (int i = 0; i < 100; i++) {
		const uint32_t seq = __atomic_load_n(&m->seq, __ATOMIC_ACQUIRE);

		*is = *m;
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (!(seq & 1) && __atomic_load_n(&m->seq, __ATOMIC_RELAXED) == seq)
			return is->rate >= 8000 && is->rate <= 192000;
	}
	return false;
}

/* The sound at `pos`, between four frames of it; one of them as it is where
 * `pos` is on it */
static double frame(const int16_t *ring, uint64_t end, double pos, int side)
{
	const int64_t i = (int64_t)pos;
	const double f = pos - (double)i;
	double s[4];

	if (f == 0) return ring[2 * ((uint64_t)i % HEADSET_FRAMES) + (unsigned)side];
	for (int k = 0; k < 4; k++) {
		int64_t at = i + k - 1;

		if (at < 0) at = 0;
		if (at >= (int64_t)end) at = (int64_t)end - 1;
		s[k] = ring[2 * ((uint64_t)at % HEADSET_FRAMES) + (unsigned)side];
	}
	return s[1] + 0.5 * f * (s[2] - s[0] + f * (2 * s[0] - 5 * s[1] + 4 * s[2] - s[3] + f * (3 * (s[1] - s[2]) + s[3] - s[0])));
}

/* Off: from `from` on it is looked for again */
static void rest(headset *h, uint64_t from)
{
	h->on = false;
	h->done = from;
	h->off = 0;
	h->steer = 0;
}

void headset_add(headset *h, const char *path, int16_t *to, unsigned n, int64_t end_ns, int64_t now)
{
	const int16_t *ring;
	double step, place;
	unsigned i = 0;
	bool near;
	head is;

	if (!n || !there(h, path, now) || !said(h, &is)) return;
	ring = (const int16_t *)(const void *)(h->map + HEADSET_HEAD);
	step = is.rate / 48000.0;
	/* Where the first of these frames is in the daemon's count */
	place = (double)is.piece + ((double)(end_ns - is.piece_ns) / 1e9 - LAG) * is.rate - n * step;
	if (h->on) {
		const double off = place - h->pos;

		h->off += (off - h->off) / 32;
		if (fabs(off) > FAR * is.rate) rest(h, off > 0 ? 0 : (uint64_t)ceil(h->pos));
		else if (!h->steer && fabs(h->off) > NEAR * is.rate) h->steer = h->off > 0 ? 1 : -1;
	}
	if (!h->on) {
		if (place >= (double)is.written) return;
		/* It begins in the middle of these: silence up to there */
		if (place < (double)h->done) i = (unsigned)fmin(n, ceil(((double)h->done - place) / step));
		if (i == n) return;
		h->pos = i ? (double)h->done : rint(place);
		h->on = true;
	}
	/* Older than the ring, with room for a piece that is written meanwhile */
	if (h->pos + HEADSET_FRAMES * 3 / 4 < (double)is.written) return rest(h, 0);
	near = h->off * h->steer < NEAR / 10 * is.rate;
	for (; i < n; i++, h->pos += step * (1 + FASTER * h->steer)) {
		/* In its place again: as they are from the next whole frame on,
		 * so nothing is moved by a part of one */
		if (h->steer && near && fabs(h->pos - rint(h->pos)) <= FASTER) {
			h->steer = 0;
			h->pos = rint(h->pos);
		}
		if (h->pos >= (double)is.written) {
			/* It stopped, or a piece is late */
			rest(h, is.written);
			return;
		}
		for (int side = 0; side < 2; side++) {
			const double v = to[2 * i + (unsigned)side] + rint(frame(ring, is.written, h->pos, side));

			to[2 * i + (unsigned)side] = (int16_t)(v > INT16_MAX ? INT16_MAX : v < INT16_MIN ? INT16_MIN : v);
		}
	}
}
