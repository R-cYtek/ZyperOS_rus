/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CLIPTRIM_H
#define ZYPEROS_CLIPTRIM_H

/* A part of a game's recording saved as a clip of its own, beside whatever is on
 * the screen: the card's zyrec copies it (src/zyrec/trim.h), as long as the
 * card takes, and the first one stays as it is. One at a time. One that the
 * power cuts short is made whole as any recording (src/albummend.h).
 *
 * Plain C, no SDL. */
#include <stdbool.h>
#include <stddef.h>

/* From `from` to `to` seconds of the recording `in`, into the new file `out`.
 * False where one is under way, or it could not be begun. */
bool clip_trim_go(const char *zyrec, const char *in, double from, double to, const char *out);
bool clip_trim_busy(void);
/* Each poll: 1 as it is saved, -1 as it is not, once; and its file */
int  clip_trim_look(char *out, size_t n);

#endif
