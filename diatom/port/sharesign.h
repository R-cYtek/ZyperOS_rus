/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/sharesign.h, which is where it is changed. Copy it
 * back here whole, below this note, when it changes there: make check fails
 * while the two differ (tools/check-copies.py). */
#ifndef ZYPEROS_SHARESIGN_H
#define ZYPEROS_SHARESIGN_H

/* Whether somebody watches this screen live, for whoever draws it (DESIGN.md
 * 11.61): the launcher, Diatom over a game and portkeys over a port. While
 * somebody does there is always a sign of it on the panel, the pill's second
 * kind (src/recpill.h).
 *
 * The two programs that send the screen each keep a small file: zystream for
 * browsers, zycast for a TV. A file outlives a program that crashed, and its
 * number is given to another program in time, so a number is only believed
 * where the program that has it now is called what the sender is.
 *
 * Under either license above, as src/recpill.h: Diatom carries a copy. Plain
 * C, no allocation, all of it here. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

/* The check has its own */
#ifndef SHARESIGN_STREAM
#define SHARESIGN_STREAM "/tmp/zyperos-share.state"
#endif
#ifndef SHARESIGN_TV
#define SHARESIGN_TV     "/tmp/zyperos-sharetv.state"
#endif

/* THE ONE ANSWER to whether this image can share to a TV at all: zycast is in
 * `folder`, the one with ZyperOS's programs, and can be started
 * (src/device/build.h, DEV_SHARE_TV, has it in the images). Where it says no there is
 * nothing of a TV: no word of one, no search on the network, and no look at
 * the file above. The launcher asks it in screenshare_tv_here
 * (src/shareview_screen.c), which all of its TV part goes by;
 * tools/screenshare-tv-check.py holds that. */
static inline bool sharesign_tv_in(const char *folder)
{
	char path[1100];

	return snprintf(path, sizeof path, "%s/zycast", folder) < (int)sizeof path && access(path, X_OK) == 0;
}

/* The same for a program that is in that folder itself, Diatom and portkeys:
 * asked once, as no program comes onto the card while they run */
static inline bool sharesign_tv_beside(void)
{
	static int has = -1;

	if (has < 0) {
		char at[1024];
		const ssize_t n = readlink("/proc/self/exe", at, sizeof at - 1);
		char *end;

		at[n > 0 ? n : 0] = '\0';
		end = strrchr(at, '/');
		if (end) *end = '\0';
		has = end && sharesign_tv_in(at);
	}
	return has > 0;
}

/* Which of the two whoever includes this goes by. It has to say so: one that
 * forgot would show no sign of a TV that watches. */
#ifndef SHARESIGN_TV_HERE
#error "define SHARESIGN_TV_HERE before sharesign.h: whether this image can share to a TV"
#endif

#define SHARESIGN_MOST    4            /* browsers at once */
#define SHARESIGN_LOOK_MS 250
#define SHARESIGN_SOON_MS 250

/* What one of the files says */
typedef struct {
	int  pid;                      /* 0 for none that can be a sender's */
	int  viewers;                  /* 0 to SHARESIGN_MOST */
	bool watching;                 /* the TV has the picture */
	int  change;                   /* serial of the last join (+) or departure (-) */
	char events[17];
} sharesign_said;

/* A whole number and nothing else, `n` characters of it; -1 for anything else */
static inline int sharesign_number(const char *s, size_t n)
{
	int v = 0;

	if (n < 1 || n > 9) return -1;
	for (size_t i = 0; i < n; i++) {
		if (s[i] < '0' || s[i] > '9') return -1;
		v = v * 10 + (s[i] - '0');
	}
	return v;
}

/* A file's text: a word, a space and the rest on each line. Lines it does not
 * know, and numbers that are none, are as if they were not there. */
static inline sharesign_said sharesign_parse(const char *text)
{
	sharesign_said f = { 0 };

	while (*text) {
		const size_t n = strcspn(text, "\n");

		if (n > 4 && !memcmp(text, "pid ", 4)) {
			const int pid = sharesign_number(text + 4, n - 4);

			/* 0 is a whole group of programs and 1 is init */
			f.pid = pid > 1 ? pid : 0;
		} else if (n > 8 && !memcmp(text, "viewers ", 8)) {
			const int v = sharesign_number(text + 8, n - 8);

			f.viewers = v < 0 ? 0 : v > SHARESIGN_MOST ? SHARESIGN_MOST : v;
		} else if (n > 7 && !memcmp(text, "change ", 7)) {
			const int minus = text[7] == '-';
			const int v = sharesign_number(text + 7 + minus, n - 7 - minus);

			if (v > 0) f.change = minus ? -v : v;
		} else if (n > 7 && n - 7 < sizeof f.events && !memcmp(text, "events ", 7)) {
			memcpy(f.events, text + 7, n - 7);
			f.events[n - 7] = 0;
		} else if (n > 6 && !memcmp(text, "state ", 6)) {
			f.watching = n == 14 && !memcmp(text + 6, "watching", 8);
		}
		text += n + (text[n] == '\n');
	}
	return f;
}

/* The start of a file, with a 0 after it: "" for none. What it says of a
 * sender is in its first lines. */
static inline void sharesign_read(const char *path, char *out, size_t size)
{
	const int fd = open(path, O_RDONLY | O_CLOEXEC);
	size_t n = 0;

	while (fd >= 0 && n < size - 1) {
		const ssize_t got = read(fd, out + n, size - 1 - n);

		if (got < 0 && errno == EINTR) continue;
		if (got <= 0) break;
		n += (size_t)got;
	}
	if (fd >= 0) close(fd);
	out[n] = '\0';
	/* A line cut in two is another number */
	if (n == size - 1) {
		char *end = strrchr(out, '\n');

		if (end) end[1] = '\0';
		else out[0] = '\0';
	}
}

/* `pid` runs, and is called `name` */
static inline bool sharesign_lives(int pid, const char *name)
{
	if (pid <= 1 || (kill(pid, 0) < 0 && errno != EPERM)) return false;
#ifdef __linux__
	{
		char path[48], comm[64];

		snprintf(path, sizeof path, "/proc/%d/comm", pid);
		sharesign_read(path, comm, sizeof comm);
		return !strncmp(comm, name, strlen(name));
	}
#else
	(void)name;
	return true;
#endif
}

/* One of the two files, its pid 0 where its sender does not run */
static inline sharesign_said sharesign_file(const char *path, const char *name)
{
	char text[1024];
	sharesign_said f;

	sharesign_read(path, text, sizeof text);
	f = sharesign_parse(text);
	if (!sharesign_lives(f.pid, name)) memset(&f, 0, sizeof f);
	return f;
}

/* The TV's file, which is not opened where there can be none */
static inline sharesign_said sharesign_tv(void)
{
	return SHARESIGN_TV_HERE ? sharesign_file(SHARESIGN_TV, "zycast") : (sharesign_said){ 0 };
}

/* How many browsers watch now, 0 to SHARESIGN_MOST, and whether a TV does */
static inline int sharesign_now(bool *tv)
{
	*tv = sharesign_tv().watching;
	return sharesign_file(SHARESIGN_STREAM, "zystream").viewers;
}

/* sharesign_now for whoever asks at every frame: use the same interval
 * as screenshare_tick for a join, replacement or departure. All zeros to begin with;
 * `now_ms` is any clock
 * that goes on, and one that began again starts a new interval. */
typedef struct {
	bool    looked, tv;
	int     n;
	int64_t at;
	int     pid, change, direction;
	int64_t moved;
	char    events[17];
} sharesign;

/* A handover reads the current count without replaying the last join. */
static inline int sharesign_motion(const sharesign *s, int64_t now, int duration)
{
	const int64_t age = now - s->moved;

	return age >= 0 && age < duration ? s->direction * ((int)age + 1) : 0;
}

static inline int sharesign_look(sharesign *s, int64_t now_ms, bool *tv)
{
	if (!s->looked || now_ms < s->at || now_ms - s->at >= (s->n || s->tv ? SHARESIGN_LOOK_MS : SHARESIGN_SOON_MS)) {
		const sharesign_said f = sharesign_file(SHARESIGN_STREAM, "zystream");
		const bool same = f.pid && f.pid == s->pid && now_ms >= s->at;
		const bool first = s->looked && !s->pid && f.pid && f.viewers && now_ms >= s->at;

		if (!same) s->direction = 0;
		if ((same || first) && f.change && f.change != s->change) {
			/* A burst is one visible change. The net count determines its
			 * direction. A swap at a nonzero count follows the last event. */
			if (!f.viewers && !s->n) s->direction = 0;
			else s->direction = f.viewers == s->n ? (f.change > 0 ? 1 : -1) : f.viewers > s->n ? 1 : -1;
			s->moved = now_ms;
		}
		s->looked = true;
		s->at = now_ms;
		s->n = f.viewers;
		s->pid = f.pid;
		s->change = f.change;
		memcpy(s->events, f.events, sizeof s->events);
		s->tv = sharesign_tv().watching;
	}
	*tv = s->tv;
	return s->n;
}

/* The screen is shared at all, watched or not: asked before a recording */
static inline bool sharesign_on(void)
{
	return sharesign_file(SHARESIGN_STREAM, "zystream").pid || sharesign_tv().pid;
}

/* The senders are asked to end. Their files are theirs and the launcher's to
 * take away. */
static inline void sharesign_stop(void)
{
	const int stream = sharesign_file(SHARESIGN_STREAM, "zystream").pid;
	const int tv = sharesign_tv().pid;

	if (stream) kill(stream, SIGTERM);
	if (tv) kill(tv, SIGTERM);
}

/* A display that takes no sign: the share has nothing to show for itself on the
 * handheld, its viewers have the capture's card, and it ends. Only where the
 * display said no each time for this long. A sign that is missing for another
 * reason (a game that loads, a dark panel, the display on its way to another
 * program) was not refused, and ends nothing, however long. Five seconds: a
 * display that changes hands says no for less than one, and nobody is shown
 * anything meanwhile. */
#define SHARESIGN_REFUSED_MS 5000
typedef struct {
	bool    no;
	int64_t since, last;
} sharesign_no;

/* At every look of whoever draws the sign: `no` for one that is wanted now and
 * that the display refused. True once, as the share is to end. Looks more than
 * a second apart are not one time: the display was another's between them. */
static inline bool sharesign_refused(sharesign_no *r, bool no, int64_t now_ms)
{
	if (!no || !r->no || now_ms < r->last || now_ms - r->last > 1000) r->since = now_ms;
	r->no = no;
	r->last = now_ms;
	if (!no || now_ms - r->since < SHARESIGN_REFUSED_MS) return false;
	r->no = false;
	return true;
}

/* One at a time (DESIGN.md 11.61): asked by whoever is held for a recording.
 * True while the screen is shared, for a hold that only says so; one more
 * within SHARESIGN_AGAIN_MS ends the share, and records. `said` is the asker's
 * own, 0 to begin with; `now_ms` as sharesign_look's. */
#define SHARESIGN_AGAIN_MS 8000
static inline bool sharesign_first(int64_t *said, int64_t now_ms)
{
	const int64_t before = *said;

	*said = 0;
	if (!sharesign_on()) return false;
	if (before && now_ms >= before && now_ms - before < SHARESIGN_AGAIN_MS) {
		sharesign_stop();
		return false;
	}
	*said = now_ms ? now_ms : 1;
	return true;
}

#endif
