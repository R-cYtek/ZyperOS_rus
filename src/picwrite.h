/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PICWRITE_H
#define ZYPEROS_PICWRITE_H

/* A state's picture written on the card by the launcher and by portkeys
 * (Diatom writes its own, diatom/src/save.c): whole in <png>.tmp, on the card,
 * then renamed, and the .bmp of before gone after it (src/picname.h). So a cut
 * leaves the old picture or the new one, never half of one. */

#include <fcntl.h>
#include <stdint.h>

#include "picname.h"
#include "picpng.h"

static inline bool pic_write(const char *png, const void *file, size_t n)
{
	char tmp[PIC_PATH];
	const char *lt, *leaf = strrchr(png, '/');
	int dir, fd;
	bool ok;

	leaf = leaf ? leaf + 1 : png;
	if (snprintf(tmp, sizeof tmp, "%s.tmp", png) >= (int)sizeof tmp || (dir = safemove_folder(tmp, &lt)) < 0) return false;
	/* What a cut left there, which may be the picture's own data (leftover.h) */
	ok = leftover_drop_at(dir, lt, dir, leaf) == 0;
	if (ok && (fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644)) >= 0) {
		ok = write(fd, file, n) == (ssize_t)n && fsync(fd) == 0;
		if (close(fd) != 0) ok = false;
		ok = ok && leftover_apart_at(dir, leaf) >= 0 && safe_rename(tmp, png) != SAFEMOVE_NOT;
		if (!ok) unlink(tmp);
	} else ok = false;
	safemove_close(dir);
	if (ok && !pic_drop_old(png)) fprintf(stderr, "picture: the one from before %s stays: %s\n", png, strerror(errno));
	return ok;
}

#endif
