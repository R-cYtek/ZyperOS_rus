/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
#ifndef ZYPEROS_SPEAKERHOLD_H
#define ZYPEROS_SPEAKERHOLD_H

/* The speaker's tuning kept out of a recording and of Share Screen.
 *
 * Both take the sound from the codec's own ring (src/zycap/tap.c), which is
 * after the tuning, and what they take is played on a TV, a phone or a
 * computer: a correction for a speaker a few millimeters across is wrong
 * there. So while the capture reads the ring the tuning is off (the shared
 * output, src/mixbus.c), and the handheld's speaker plays the sound as it
 * came for that long.
 *
 * The capture says so with a lock on the tuning's own file: the kernel lets
 * go of it when the capture ends, however it ends, so one that crashed never
 * leaves the speaker without its tuning. Asking whether the lock is there
 * takes none. A handheld with no tuning has no file, and both do nothing.
 *
 * What drives the keys over a port (tools/portkeys.c) says the same with the
 * same lock while the headphone jack has no answer: headphones may be in it. */

#include <fcntl.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* glibc names this lock only for _GNU_SOURCE. Without the name both sides
 * below would compile to nothing, and nobody would hear of it */
#if defined(__linux__) && !defined(F_OFD_SETLK)
#error "speakerhold.h needs _GNU_SOURCE before the first include (-D_GNU_SOURCE)"
#endif

#define TUNE_SHARE_PATH "/run/zyperos/eqtune"

static inline const char *tune_share_path(void)
{
	const char *e = getenv("ZYPEROS_EQTUNE_FILE");

	return e && *e ? e : TUNE_SHARE_PATH;
}

/* The capture's: the tuning off until the file it gives is closed, or -1
 * where there is no tuning */
static inline int speakerhold_take(void)
{
#ifdef F_OFD_SETLK
	struct flock l;
	const int fd = open(tune_share_path(), O_RDONLY | O_CLOEXEC);

	if (fd < 0) return -1;
	memset(&l, 0, sizeof l);
	l.l_type = F_RDLCK;
	l.l_whence = SEEK_SET;
	if (fcntl(fd, F_OFD_SETLK, &l) == 0) return fd;
	close(fd);
#endif
	return -1;
}

/* The same for one that asks again and again: held while `on`, `*fd` its file,
 * -1 before the first */
static inline void speakerhold_while(int *fd, bool on)
{
	if (on && *fd < 0) *fd = speakerhold_take();
	if (!on && *fd >= 0) {
		close(*fd);
		*fd = -1;
	}
}

/* The output's: whether a capture has the lock, `fd` a file of its own on
 * the tuning's */
static inline bool speakerhold_held(int fd)
{
#ifdef F_OFD_GETLK
	struct flock l;

	if (fd < 0) return false;
	memset(&l, 0, sizeof l);
	l.l_type = F_WRLCK;
	l.l_whence = SEEK_SET;
	return fcntl(fd, F_OFD_GETLK, &l) == 0 && l.l_type != F_UNLCK;
#else
	(void)fd;
	return false;
#endif
}

#endif
