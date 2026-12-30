/* SPDX-License-Identifier: GPL-3.0-only */
/* Why a port closed, from what its run left in ZyperOS's log: beside
 * pm_failure (src/pminstall.h), which reads PortMaster's own.
 *
 * A port's exit code names no cause: most scripts go on after their game
 * failed and end with 0, so 0 is no sign that it ran. A script that refuses to
 * start gives one of its own, often with no word in the log, and then that is
 * all there is to say (PORTWHY_ERROR). Its words say more, as nearly every
 * PortMaster script sends what it prints to the log. Only what is sure has a
 * name here: the loader's own line, the shell's own line, the kernel's own
 * line. A missing file, an error of the graphics driver's or a word of the
 * game's is in the logs of ports that ran well too, so none of those is a
 * cause (PORTWHY_NONE).
 * portwhy_say has the last word: it is asked, not `cause`.
 *
 * Nothing here opens a file or draws: a line at a time is given to it, so a
 * long run's part of the log needs no memory, and `make check-portwhy` holds
 * it to lines of real runs. */
#ifndef ZYPEROS_PORTWHY_H
#define ZYPEROS_PORTWHY_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
	PORTWHY_NONE,
	PORTWHY_LIBRARY,          /* name: a library the system does not have */
	PORTWHY_BAD_LIBRARY,      /* name: one that is there, damaged or not made for
	                           * the program that loads it */
	PORTWHY_OLD_PORT,         /* name: a library the port brings, too old */
	PORTWHY_OLD_SYSTEM,       /* name: the system's, too old for the port */
	PORTWHY_RUNTIME,          /* name: a PortMaster runtime that is not mounted:
	                           * not on the card, when its file is not there */
	PORTWHY_BAD_RUNTIME,      /* name, or "": one the system cannot open. Whether
	                           * it is damaged is not known */
	PORTWHY_PROGRAM,          /* a program of the port's this system cannot run */
	PORTWHY_RETROARCH,        /* the port is a script around RetroArch */
	PORTWHY_PORTMASTER,       /* PortMaster's control.txt is not there */
	PORTWHY_MEMORY,           /* the kernel ended it: no memory left */
	PORTWHY_FILES,            /* the kernel could not read the card or a runtime */
	PORTWHY_ROOM,             /* a write of the port's found no room. On which
	                           * filesystem is not known */
	PORTWHY_CRASH,            /* a program of the port's ended by a signal */
	PORTWHY_ERROR,            /* the port gave up by itself: an error is all its
	                           * exit code says. Never `cause`, portwhy_say's own */
} portwhy_cause;

/* The state helper saw a frame, or portkeys saw a complete run with
 * no graphics open (tools/pkdrew.h). Startup chatter proves neither. */
#define PORTWHY_FRAME "portkeys: the port's first frame"
#define PORTWHY_EMPTY "portkeys: no graphics opened during the run"

#define PORTWHY_KILLED 4

typedef struct {
	const char *script;       /* expected path from the run record, or NULL for a log alone */
	bool started;             /* this attempt has a matching start */
	portwhy_cause cause;
	char name[64];            /* as its comment above says, else "": letters,
	                           * digits and "._+-" alone, fit for the screen */
	bool ended;               /* launch.sh ended the port itself: the player's
	                           * Quit, the power key, another Display; or the
	                           * player was told why as it ended */
	/* The reader's own: what the kernel ended for memory, and what the shell
	 * saw killed */
	long oom[PORTWHY_KILLED], killed[PORTWHY_KILLED];
	unsigned noom, nkilled;
	bool over, ended_137;
	bool no_graphics, drew;   /* a complete negative watch; independent evidence of a frame */
	int status;               /* launch.sh's "port: ended, N", 0 before it */
} portwhy;

/* How long a port may have run and still have failed to start, its script's
 * own preparations included */
#define PORTWHY_EARLY_S 20

/* What to say of a port that ran `seconds` and is over: `w->cause`, or
 * PORTWHY_NONE when that is not sure to be why. In doubt nothing is said:
 *   - nothing of a port launch.sh ended itself;
 *   - nothing of one that ran longer than PORTWHY_EARLY_S: a helper of its
 *     that lacks a library, or a crash as a game closes, is no reason when the
 *     game was played. The kernel ending it for memory is, at any time;
 *   - and portwhy_line forgets a cause that a sign of the game running came
 *     after.
 *     A PORTWHY_ROOM is at any time too: unpacking a port's files, the write
 *     that fails first, may take minutes;
 *   - and an exit code alone is an error from 1 to 127 (from 128 it is a
 *     signal: how a port is quit, too), of a port that never drew, at any
 *     time, as one may unpack for minutes and then give up. Only a full
 *     watch with no graphics open can say so. One that drew may be quit
 *     with any code, in a second too.
 * The caller alone can see the card: for a PORTWHY_RUNTIME it looks for the
 * runtime's file, and with the file there it says what it says for
 * PORTWHY_BAD_RUNTIME; and a PORTWHY_ROOM it says of a full card alone. */
portwhy_cause portwhy_say(const portwhy *w, long seconds);

/* One line of the port's part of the log, `n` bytes, with no line end. The
 * first cause stays, as what follows comes of it; a crash gives way to any
 * other. Start from a portwhy of zeros; launch.sh's line that starts a port
 * ("port: /…") starts it over. */
void portwhy_line(portwhy *w, const char *line, size_t n);
/* The same of a text of whole lines */
void portwhy_text(portwhy *w, const char *text);

#endif
