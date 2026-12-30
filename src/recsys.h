/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RECSYS_H
#define ZYPEROS_RECSYS_H

/* Which systems' games can be recorded on this handheld (DESIGN.md 11.61).
 *
 * A recording costs the handheld a second program that works as hard as the
 * game does, so it is on for a system only where a game of it, or of one that
 * draws as much, was measured to lose nothing by it: each list says which
 * were. The list is the handheld's own, `rec_systems` in its
 * src/device/<id>_profile.c; a handheld with none has no recording, and there
 * the screenshot's hold is its press.
 *
 * What nobody has measured on a handheld (`rec_measured` in its profile) is in
 * the test versions, whose logs say how it goes, and by itself in no release:
 * a version with no suffix has there neither the list nor the whole screen's
 * recording.
 *
 * What "measured to lose nothing" is, the same for every handheld:
 *
 *   REC_GAMES   five recordings on it of a minute or more, inside the game: two
 *               of the SNES, one of a game with its 3D chip and two of the
 *               Game Boy Advance. No picture and no piece of sound dropped, and
 *               the game at 99.5% of its speed or more; Diatom's "recording
 *               saved" line says all of it.
 *   REC_SCREEN  a 2D game and a 3D one, each for a minute without a recording,
 *               with one, and without one again. With it the game keeps 99.5%
 *               of the speed it had in the slower of the other two, no sound is
 *               dropped, and the file is whole. In the 2D game the panel loses
 *               2% of its pictures at most, against the same slower one. In the
 *               3D game the recorder gives way by design (src/zycap/pace.h):
 *               the pictures lost there are written down, and are no limit.
 *
 * Both limits come from the scripts that measured the games' recorder first, not
 * from a number of the whole screen's: 99.5% is what a game's recording was held
 * to, 2% what the panel of an R36S could lose beside one. A handheld that misses
 * one keeps its bit unset. They are not moved to let one in.
 *
 * Pure but for the flag below, so tools/recsys-check.c holds it. */
#include <stdbool.h>

/* A file that turns every system on, on any handheld, a GPU core's too, so
 * one can be measured before it is on a list:
 *     touch /tmp/zyperos_record_all
 * read as a game starts; a restart of the handheld takes it away. */
#define RECSYS_ALL_FLAG "/tmp/zyperos_record_all"

typedef enum {
	RECSYS_NONE,    /* this handheld has no recording */
	RECSYS_OFF,     /* it has, and not for this system */
	RECSYS_ON,
	RECSYS_ALL      /* on by the flag: a GPU core's games too */
} recsys;

recsys recsys_of(const char *tag);

/* Whether this handheld's own list has a system at all: recording is a thing
 * it does. The flag above does not count for it. */
bool recsys_any(void);

/* Whether the whole screen's recording (src/sysrec.h) may be offered here */
bool recsys_screen(void);

/* The version this is, for the check; the launcher's own is its build's */
void recsys_version(const char *version);

#endif
