/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ATOMIC_H
#define ZYPEROS_ATOMIC_H

#include <stdbool.h>
#include <stdio.h>

/* Replacing a file without a window where it is empty.
 *
 * `fopen(path, "w")` truncates first and writes second. Between those two the
 * file is zero bytes ON DISK, and a device whose normal shutdown is a button
 * press - and which is about to power itself off on a timer - lands in that
 * window far more often than a machine somebody shuts down properly. Cut power
 * there and the old contents are not recovered, they are gone.
 *
 * So: write a temporary beside the target, then rename over it. The file is
 * either wholly the old contents or wholly the new ones.
 *
 * FAT's rename is not guaranteed atomic the way a journalled filesystem's is,
 * and this ships on FAT. It is still strictly better than truncate-then-write:
 * the window shrinks from "the whole time we are writing" to "the instant the
 * directory entry changes".
 *
 *     FILE *f = atomic_open(path, 0644);
 *     if (!f) return false;
 *     fprintf(f, ...);
 *     return atomic_commit(f, path);
 *
 * `mode` is applied at creation rather than chmod'ed afterwards, so a file
 * that should be private is never briefly readable. Worth knowing what that
 * buys on the target and what it does not: /mnt/SDCARD is exfat mounted
 * fmask=0022, and exfat carries no Unix permissions, so every file on the card
 * reads back 0755 whatever mode was asked for. Measured 2026-09-06 - a fresh
 * file chmod 600 came back -rwxr-xr-x. The mode is honored on ext4 and on a
 * development host, which is why it is still passed.
 */
FILE *atomic_open(const char *path, int mode);

/* The path a file has on the card: `path` with its last name spelled as the
 * card spells it, when a file of that name in another case is there (into
 * `out`; true), else `path` itself (false). The card is exFAT, which finds
 * "Sonic The Hedgehog.srm" by "Sonic the Hedgehog.srm", but a file replaced
 * by a rename takes the spelling it was last looked up by (measured on
 * Linux's exfat, 2026-12-12), so a save or a state written under one
 * handheld's spelling of its game renamed the file Sync shares with another
 * handheld that spells the game otherwise (src/synccase.h). So atomic_commit
 * renames onto the name the card has; where the kernel still gives the file
 * the caller's spelling, Sync puts the shared one back before Syncthing
 * sees it. */
bool atomic_card_path(const char *path, char *out, size_t n);

/* Close and rename into place, keeping the name the file has on the card
 * (atomic_card_path). False if anything failed, and on failure the
 * original file is left exactly as it was. */
bool atomic_commit(FILE *f, const char *path);

/* Close and discard - for the case where the caller decides mid-write that
 * there is nothing worth keeping. */
void atomic_abort(FILE *f, const char *path);

#endif
