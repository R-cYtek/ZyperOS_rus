/* Work that can wait: when it may run.
 *
 * The start is the card's: everything up to the home's first frame reads from
 * it, and whatever else reads or writes it then makes that frame later. So
 * work that nothing on the home waits for (a file moved to its new place, a
 * recording mended, a report written, a daemon started) runs only once the
 * home has drawn its first frame and ten seconds have passed with no game
 * running. A game that starts stops it at once: latework_may is false from
 * the game's first pass, and for ten seconds after its last, when the home
 * has the card again for its own pictures.
 *
 * Two questions (src/panel.h has both for the launcher's files):
 * late_work_may(), for work that stands back for every game and asks again
 * between its steps; late_work_start_over(), true once and for good, for what
 * begins once the start is over and then stays.
 *
 * A device's own late work is a hook (latework_hook_start, below): the
 * card's launch.sh runs device_late, once a boot, when the launcher says so.
 *
 * The rule has no clock and no state of its own: the launcher keeps one
 * latework (src/main.c). tools/latework-check.c walks it. */
#ifndef ZYPEROS_LATEWORK_H
#define ZYPEROS_LATEWORK_H

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <unistd.h>

#define LATEWORK_AFTER_MS 10000u

typedef struct {
	bool     drawn;   /* the home's first frame is up */
	bool     over;    /* the start is over (latework_start_over), for good */
	unsigned since;   /* when it came up, or a game's last pass, in ms */
} latework;

/* The home's first frame, at `now`: the ten seconds begin. Once */
static inline void latework_first_frame(latework *l, unsigned now)
{
	if (l->drawn) return;
	l->drawn = true;
	l->since = now;
}

/* A pass of a game's loop, at `now`: nothing that can wait runs, and the ten
 * seconds begin again when the passes stop. Before the first frame a game
 * changes nothing: there is nothing to hold back yet */
static inline void latework_game(latework *l, unsigned now)
{
	if (l->drawn) l->since = now;
}

/* May work that can wait run at `now`? The clock may wrap */
static inline bool latework_may(const latework *l, unsigned now)
{
	return l->drawn && now - l->since >= LATEWORK_AFTER_MS;
}

/* Is the start over? True once work that can wait may run for the first
 * time, and then for as long as the launcher lives: a game does not take it
 * back. For what begins once and stays (a daemon the player turned on), where
 * latework_may is for work that must stand back for every game. A player who
 * never lets the home rest gets it too: only time counts, not the buttons. A
 * launcher that starts again after a port is a start again */
static inline bool latework_start_over(latework *l, unsigned now)
{
	if (!l->over && latework_may(l, now)) l->over = true;
	return l->over;
}

/* A device's own work that can wait (the card's launch.sh, device_late):
 * a job of the script waits on the FIFO `fifo` and runs device_late when a
 * line comes. The launcher writes that line once, the first time
 * latework_may is true, so the job starts by the launcher's word and not by a
 * clock. 1 a job took the word; 0 none waits (no FIFO, or nobody reads it: a
 * device with nothing to do, or a launcher that started again); -1 it failed.
 * It never waits: with no reader the open comes back at once */
static inline int latework_hook_start(const char *fifo)
{
	int fd = open(fifo, O_WRONLY | O_NONBLOCK | O_CLOEXEC), ok;

	if (fd < 0) return errno == ENXIO || errno == ENOENT ? 0 : -1;
	ok = write(fd, "1\n", 2) == 2;
	close(fd);
	return ok ? 1 : -1;
}

#endif
