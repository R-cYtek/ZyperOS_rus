/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYREC_TRIM_H
#define ZYREC_TRIM_H

/* A part of a recording as a recording of its own, and no picture of it encoded
 * again: its packets as they are, from the key picture at or before the part's
 * start, and an edit list that has a player begin at the very picture (mp4.h,
 * a stream that begins before zero). The file is written as a recording is,
 * with its list beside it (cut.h), so cut_finish gives it its index and a cover
 * from inside the part, and one that a power-off cuts short is made whole as
 * any other. */
#include "cut.h"

typedef enum {
	TRIM_OK,
	TRIM_NONE,                      /* not a recording this can take a part of */
	TRIM_CARD                       /* the card: no room, or it did not read or write */
} trim_is;

/* From `from` to `to`, thousandths of a second, of the recording `in`, into the
 * file `part`, open and empty as `fd`; its list is there with TRIM_OK, for
 * cut_finish, and gone with the others. `keep`: what stays free on the card. */
trim_is trim_into(const char *in, int64_t from, int64_t to, const char *part, int fd, uint64_t keep);

#endif
