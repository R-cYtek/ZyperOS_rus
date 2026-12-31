/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_HEADSET_H
#define ZYCAP_HEADSET_H

/* A Bluetooth headset's sound, put on top of the codec's.
 *
 * What plays to a headset is not in the codec's ring (ear.h): each program
 * hands it to bluealsa, whose daemon encodes it. So the daemon keeps the last
 * third of a second of what it sent in a file of memory (the patch in
 * plastron/buildroot/board/zyperos/patches/bluez-alsa, whose src/heard.h is
 * this head), and says when each piece was sent.
 *
 * The codec's ring stays the clock, with its silence. This lays the headset's
 * frames over it by the time they have, so a headset that comes or goes in
 * the middle needs nothing said, and neither does the menu's own sound. The
 * two clocks drift: while they are close the frames are taken as they are,
 * and when they are not it reads a little faster or slower until they are.
 * Plain C, no alsa-lib. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define HEADSET_PATH   "/run/bluealsa-heard"
#define HEADSET_MAGIC  0x31445248u
#define HEADSET_FRAMES 16384u
#define HEADSET_HEAD   64u
#define HEADSET_BYTES  (HEADSET_HEAD + HEADSET_FRAMES * 4u)

typedef struct {
	const uint8_t *map;
	dev_t    dev;
	ino_t    ino;
	int64_t  look_ns;                 /* when the file is looked for again */
	bool     on;                      /* in the middle of a sound */
	double   pos;                     /* the next frame to take, in the daemon's count */
	uint64_t done;                    /* off: nothing before this is taken */
	double   off;                     /* how far behind its place, frames, smoothed */
	int      steer;                   /* 1 faster, -1 slower, 0 as it is */
} headset;

/* Puts what the headset was sent on `n` frames of 48000 Hz, 16-bit stereo,
 * the last of which plays at `end_ns` (CLOCK_MONOTONIC). `now` is the time. */
void headset_add(headset *h, const char *path, int16_t *to, unsigned n, int64_t end_ns, int64_t now);
void headset_close(headset *h);

#endif
