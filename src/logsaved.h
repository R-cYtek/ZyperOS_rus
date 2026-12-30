/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LOGSAVED_H
#define ZYPEROS_LOGSAVED_H

/* A log pack made before (src/logpack.h), opened into the folder a new one is
 * made in: the one Report a Bug saved on the card (src/reportcard.h) goes in
 * the next pack with its files as they are, in the folder it has them in. Not
 * as the .tar.gz it is: the Board takes no archive inside an archive
 * (portal/src/scrub.js).
 *
 * Read here and not by tar, as the card is anybody's to write on: only what
 * logpack makes comes out of it, folders and plain files that end in .log or
 * .txt, all in one new folder, and never more than there is room for. A link,
 * another kind of file, a name that leaves the folder or a pack that is cut
 * short or damaged makes it none of ours.
 *
 * No SDL and no platform header: tools/logpack-check.c holds it on the host. */
#include <stdbool.h>
#include <stddef.h>

/* `pack` into `dir`, with at most `room` bytes of files and `entries` files
 * and folders. True with all of it there; `folder` is its folder's name in
 * `dir`. False with less, for its caller to remove `folder` where it is not
 * "" (what was there by that name before is never it). */
bool logsaved_open(const char *pack, const char *dir, long long room, int entries, char *folder, size_t n);

#endif
