/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/picname.h, which is where it is changed: a state's picture is named and
 * written by the same rule in the launcher and in Diatom. Copy it back here whole;
 * tools/check-copies.py compares. */
#ifndef ZYPEROS_PICNAME_H
#define ZYPEROS_PICNAME_H

/* The picture beside a save state, and a game's card frame: <stem>.png, and
 * <stem>.bmp in older versions, which a card keeps until that slot is saved again.
 * Every path the launcher and Diatom name is the .png; what reads one asks
 * pic_find for the file that is there, and what has written one calls
 * pic_drop_old, so a slot keeps one picture.
 *
 * Both can be there all the same: a handheld on Sync that still writes .bmp
 * saved the slot after this one did. The picture is then the one written
 * nearest its state's own time, since each is written with its state and Sync
 * keeps a file's time; the .png when that says nothing (a card frame, which
 * has no state, or a copy that lost its times). */

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "leftover.h"
#include "safemove.h"

#define PIC_PATH 2400

/* `png` with `end` for its ".png"; false when it does not end so, or the
 * name does not fit */
static inline bool pic_end(const char *png, const char *end, char *out, size_t n)
{
	const size_t l = strlen(png);

	return l > 4 && !strcmp(png + l - 4, ".png") &&
	       snprintf(out, n, "%.*s%s", (int)(l - 4), png, end) < (int)n;
}

/* The picture that is there for `png`: itself, or the .bmp of before. False,
 * and `out` is `png`, with neither. An empty file is no picture. */
static inline bool pic_find(const char *png, char *out, size_t n)
{
	char bmp[PIC_PATH], state[PIC_PATH];
	struct stat p, b, s;
	const bool has = stat(png, &p) == 0 && p.st_size > 0;
	bool old;

	snprintf(out, n, "%s", png);
	old = pic_end(png, ".bmp", bmp, sizeof bmp) && stat(bmp, &b) == 0 && b.st_size > 0;
	if (!old) return has;
	if (has) {
		long long dp, db;

		if (!pic_end(png, ".state", state, sizeof state) || stat(state, &s) != 0) return true;
		dp = (long long)p.st_mtime - (long long)s.st_mtime;
		db = (long long)b.st_mtime - (long long)s.st_mtime;
		if ((dp < 0 ? -dp : dp) <= (db < 0 ? -db : db)) return true;
	}
	return pic_end(png, ".bmp", out, n);   /* no name cut short is a picture's */
}

/* `png` is written, whole: the .bmp of before goes, or aside where a kept file
 * may be on its data (leftover.h). False when it stays */
static inline bool pic_drop_old(const char *png)
{
	char bmp[PIC_PATH];
	const char *leaf;
	int dir, r;

	if (!pic_end(png, ".bmp", bmp, sizeof bmp)) return true;
	if ((dir = safemove_folder(bmp, &leaf)) < 0) return false;
	r = leftover_apart_at(dir, leaf);
	/* Not asked for first: with none there, the unlink says so */
	if (r == 0 && unlinkat(dir, leaf, 0) != 0 && errno != ENOENT) r = -1;
	safemove_close(dir);
	return r >= 0;
}

#endif
