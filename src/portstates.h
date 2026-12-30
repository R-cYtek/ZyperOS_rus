/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PORTSTATES_H
#define ZYPEROS_PORTSTATES_H

/* Save states of a port: what the launcher, its in-game menu (a process of
 * its own over a port, src/portmenu.h) and portkeys share. A port is no
 * Diatom game: tools/portstate.c starts it, and answers these on a socket,
 * one line in, one line out:
 *
 *   can          yes | no CODE
 *   save PATH    saved MS BYTES | no CODE      the port then waits, its
 *   load PATH    loaded MS | no CODE           display, pad and sound let go
 *   goon         back | lost CODE              it takes them back; after a
 *                load, lost CODE and a second line: back (the game before
 *                the load goes on) or lost CODE (no port is left)
 *   why          none | started CODE           why a resume did not load
 *
 * A port that waits takes the display back only at goon, so whoever has it
 * lets go of it first. goon to one that does not wait is back at once.
 *
 * Which ports have states: the ones on portstates.txt beside launch.sh, on a
 * handheld with the helper and a kernel that can (src/procstates.h). The
 * launcher says so in PORT_STATES_FILE as it hands a port over, five lines:
 * where its states go, less ".<slot>.state", the state to resume ("" for a
 * start from the beginning), "taken" when this start took the Auto state
 * (src/portkeep.h), "back" when the handheld was turned off over the port and
 * this start goes back into it by itself, and the "playing" record it is in
 * (src/playrec.h, "" for none). Without the file nothing here is done, and
 * the port has the menu it always had.
 *
 * Back after a power-off: whoever saved the port as POWER or an empty battery
 * ended it writes "off" under the record (ps_off), and only then does the next
 * start go back into it (src/place.c), its menu up at its first frame
 * (portkeys). A state that does not load then starts nothing: the helper says
 * why in PORT_BACK_FILE and ends, and the launcher says it over the shelf
 * (port_after_run). The record loses its "off" before the port is handed
 * over, so one power-off is tried once, whatever becomes of the try.
 *
 * What becomes of the states is src/portkeep.h's, all of it. */

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include "portkeep.h"

#define PORT_STATES_FILE   "/tmp/zyperos-port-states"
#define PORT_STATES_GAME   "/tmp/zyperos-port-states-game"   /* portkeep.h's keep_game */
/* Two lines: why the state a start went back into did not load, its code, and
 * the state */
#define PORT_BACK_FILE     "/tmp/zyperos-port-back"
#define PORT_STATES_HELPER "/usr/lib/zyperos/portstate"
#define PORT_STATES_SOCK   "/run/zyperos/portstate.sock"

/* A port answers `can` within 4 s or not at all; letting go and taking back
 * may write or read 160 MB of textures; and a save writes the port's whole
 * memory to the card. Past these the helper itself is taken for hung. */
#define PS_CAN_MS   6000
#define PS_SAVE_MS  180000
#define PS_GOON_MS  45000

/* The socket, or the one a check names */
static inline const char *ps_sock(void)
{
	const char *p = getenv("ZYPEROS_PORTSTATE_SOCK");

	return p && p[0] ? p : PORT_STATES_SOCK;
}

/* The helper, or the stand-in a check names */
static inline const char *ps_helper(void)
{
	const char *p = getenv("ZYPEROS_PORTSTATE_HELPER");

	return p && p[0] ? p : PORT_STATES_HELPER;
}

/* ---- why not ---- */

/* The words the helper gives, and hung: no answer from the helper itself */
#define PS_CODES(X) \
	X(notlisted) X(starting) X(noanswer) X(gl) X(threads) X(video) X(held) X(memory) X(full) \
	X(system) X(foreign) X(damaged) X(newer) X(failed) X(hung)
typedef enum {
#define X(w) PS_##w,
	PS_CODES(X)
#undef X
	PS_CODE_COUNT
} ps_code;

/* "no CODE" or "lost CODE": the code; PS_failed for a word not known */
static inline ps_code ps_code_of(const char *line)
{
	static const char *const word[] = {
#define X(w) #w,
		PS_CODES(X)
#undef X
	};
	const char *p = strchr(line, ' ');
	size_t len;
	int i;

	if (!p) return PS_failed;
	len = strcspn(++p, " ");
	for (i = 0; i < PS_CODE_COUNT; i++)
		if (strlen(word[i]) == len && !strncmp(word[i], p, len)) return (ps_code)i;
	return PS_failed;
}

/* ---- the asking ---- */

typedef struct { int fd; char in[512]; size_t n; } ps_call;

/* Asks `line`. False with no helper there. The answer comes by ps_answer. */
static inline bool ps_ask(ps_call *c, const char *line)
{
	struct sockaddr_un a;
	char   out[1200];
	int    n = snprintf(out, sizeof out, "%s\n", line);
	size_t sent = 0;

	memset(c, 0, sizeof *c);
	memset(&a, 0, sizeof a);
	a.sun_family = AF_UNIX;
	c->fd = -1;
	if (n <= 0 || (size_t)n >= sizeof out || strlen(ps_sock()) >= sizeof a.sun_path) return false;
	strcpy(a.sun_path, ps_sock());
	if ((c->fd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) return false;
	fcntl(c->fd, F_SETFD, FD_CLOEXEC);
	if (connect(c->fd, (struct sockaddr *)&a, sizeof a) == 0)
		while (sent < (size_t)n) {
			ssize_t w = send(c->fd, out + sent, (size_t)n - sent, MSG_NOSIGNAL);

			if (w < 0 && errno == EINTR) continue;
			if (w <= 0) break;
			sent += (size_t)w;
		}
	if (sent == (size_t)n) return true;
	close(c->fd);
	c->fd = -1;
	return false;
}

/* The next line of the answer into `out`: 1; 0 when none came in `ms` (0:
 * looked at once, for a loop that draws); -1 when the helper is gone */
static inline int ps_answer(ps_call *c, char *out, size_t n, int ms)
{
	struct timespec t;
	long long end, now;

	clock_gettime(CLOCK_MONOTONIC, &t);
	end = t.tv_sec * 1000LL + t.tv_nsec / 1000000 + ms;
	for (;;) {
		char *nl = memchr(c->in, '\n', c->n);
		struct pollfd p = { c->fd, POLLIN, 0 };
		ssize_t r;

		if (nl) {
			size_t len = (size_t)(nl - c->in);

			snprintf(out, n, "%.*s", (int)len, c->in);
			c->n -= len + 1;
			memmove(c->in, nl + 1, c->n);
			return 1;
		}
		if (c->fd < 0 || c->n == sizeof c->in) return -1;
		clock_gettime(CLOCK_MONOTONIC, &t);
		now = t.tv_sec * 1000LL + t.tv_nsec / 1000000;
		r = poll(&p, 1, now < end ? (int)(end - now) : 0);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) return 0;
		r = read(c->fd, c->in + c->n, sizeof c->in - c->n);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) return -1;
		c->n += (size_t)r;
	}
}

static inline void ps_end(ps_call *c)
{
	if (c->fd >= 0) close(c->fd);
	c->fd = -1;
}

/* Asked and waited for: the first line; "no hung" for none */
static inline void ps_ask_wait(const char *line, char *out, size_t n, int ms)
{
	ps_call c;

	if (!ps_ask(&c, line)) { snprintf(out, n, "no failed"); return; }
	if (ps_answer(&c, out, n, ms) != 1) snprintf(out, n, "no hung");
	ps_end(&c);
}

/* The word that lets a port go on that was saved or loaded; nothing to one
 * that was not. `said` gets what came of it, for the log. `lost` gets the
 * code when a loaded state could not go on and the game before it does, ""
 * for all else: after "lost CODE" a second line says "back" for that game;
 * without it no port is left, and it ends. */
static inline void ps_go_on(char *said, size_t n, char *lost, size_t ln)
{
	char then[256];
	ps_call c;

	lost[0] = '\0';
	if (!ps_ask(&c, "goon")) { snprintf(said, n, "no helper"); return; }
	if (ps_answer(&c, said, n, PS_GOON_MS) != 1) snprintf(said, n, "no answer");
	if (!strncmp(said, "lost ", 5) && ps_answer(&c, then, sizeof then, PS_GOON_MS) == 1 && !strcmp(then, "back"))
		snprintf(lost, ln, "%.*s", (int)strcspn(said + 5, " "), said + 5);
	ps_end(&c);
}

/* ---- the hand-over ---- */

/* PORT_STATES_FILE as the port that runs was handed over; `file` is where a
 * check keeps it. False: this port has no states. */
static inline bool ps_handed(const char *file, char *stem, size_t n, bool *took)
{
	char  line[1200];
	FILE *f = fopen(file, "r");
	bool ok = f && fgets(stem, (int)n, f) && stem[0] == '/' && strchr(stem, '\n');

	if (ok) stem[strcspn(stem, "\n")] = '\0';
	if (took)
		*took = ok && fgets(line, sizeof line, f) && fgets(line, sizeof line, f) && !strncmp(line, "taken", 5);
	if (f) fclose(f);
	return ok;
}

/* The hand-over's line `nr`, from 1, less its end; false with none, or with
 * nothing in it */
static inline bool ps_hand_line(const char *file, int nr, char *out, size_t n)
{
	FILE *f = fopen(file, "r");
	bool ok = f != NULL;

	while (ok && nr-- > 0) ok = fgets(out, (int)n, f) != NULL;
	if (ok) out[strcspn(out, "\n")] = '\0';
	if (f) fclose(f);
	return ok && out[0];
}

/* This start goes back into the port by itself, after a power-off */
static inline bool ps_back(const char *file)
{
	char line[1200];

	return ps_hand_line(file, 4, line, sizeof line) && !strcmp(line, "back");
}

/* The port is saved as the handheld turns off: the next start goes back into
 * it. Under a record that is there alone; none is made here. On the card when
 * this returns, as the power goes soon after */
static inline bool ps_off(const char *file)
{
	char rec[1200];
	int  fd;
	bool ok;

	if (!ps_hand_line(file, 5, rec, sizeof rec) || rec[0] != '/') return false;
	if ((fd = open(rec, O_WRONLY | O_APPEND | O_CLOEXEC)) < 0) return false;
	ok = write(fd, "off\n", 4) == 4 && fsync(fd) == 0;
	close(fd);
	return ok;
}

/* PORT_BACK_FILE read, and gone: the code, and the state's stem ("" when it
 * is no Auto state) */
static inline bool ps_back_failed(const char *file, char *code, size_t cn, char *stem, size_t sn)
{
	static const char end[] = ".auto.state";
	size_t k;

	if (!ps_hand_line(file, 1, code, cn)) return false;
	if (!ps_hand_line(file, 2, stem, sn)) stem[0] = '\0';
	unlink(file);
	k = strlen(stem);
	if (stem[0] == '/' && k > sizeof end - 1 && !strcmp(stem + k - (sizeof end - 1), end)) stem[k - (sizeof end - 1)] = '\0';
	else stem[0] = '\0';
	return true;
}

/* `file` is on `list` (portstates.txt), a script's name a line, "#" a note */
static inline bool ps_listed(const char *list, const char *file)
{
	const char *base = strrchr(file, '/');
	char  line[512];
	bool  hit = false;
	FILE *f = fopen(list, "r");

	base = base ? base + 1 : file;
	while (f && !hit && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = '\0';
		hit = line[0] && line[0] != '#' && !strcmp(line, base);
	}
	if (f) fclose(f);
	return hit;
}

/* ---- the picture ----
 *
 * The frame portkeys kept as the port stopped (src/portmenu.h's
 * PORT_MENU_STILL: "ZPST", width, height, XRGB8888 rows), as the .bmp beside
 * a state, 24 bits, turned back to landscape where the panel is taller than
 * it is wide: a landscape pixel (x, y) is the panel's (y, W - 1 - x).
 * Written whole beside and renamed. */
static inline bool ps_picture(const char *still, const char *bmp)
{
	unsigned char hdr[8], b[54] = { 'B', 'M' }, *row = NULL;
	char  tmp[1200];
	FILE *in = fopen(still, "rb"), *out = NULL;
	uint32_t *px = NULL, size, v;
	size_t n, pitch;
	int   pw, ph, w, h, x, y;
	bool  turned, ok = false;

	snprintf(tmp, sizeof tmp, "%s.tmp", bmp);
	if (!keep_clear(tmp, bmp)) goto done;
	if (!in || fread(hdr, 1, 8, in) != 8 || memcmp(hdr, "ZPST", 4)) goto done;
	pw = hdr[4] | hdr[5] << 8;
	ph = hdr[6] | hdr[7] << 8;
	n = (size_t)pw * (size_t)ph;
	if (!n || !(px = malloc(n * 4)) || fread(px, 4, n, in) != n) goto done;
	turned = ph > pw;
	w = turned ? ph : pw;
	h = turned ? pw : ph;
	pitch = ((size_t)w * 3 + 3) & ~(size_t)3;
	if (!(row = calloc(1, pitch)) || !(out = fopen(tmp, "wb"))) goto done;
	size = (uint32_t)(54 + pitch * (size_t)h);
#define PUT32(at, val) (v = (uint32_t)(val), b[at] = (unsigned char)v, b[(at) + 1] = (unsigned char)(v >> 8), \
                        b[(at) + 2] = (unsigned char)(v >> 16), b[(at) + 3] = (unsigned char)(v >> 24))
	PUT32(2, size);
	PUT32(10, 54);
	PUT32(14, 40);
	PUT32(18, w);
	PUT32(22, h);
	PUT32(34, size - 54);
#undef PUT32
	b[26] = 1;
	b[28] = 24;
	ok = fwrite(b, 1, 54, out) == 54;
	for (y = h - 1; ok && y >= 0; y--) {       /* the last row first */
		for (x = 0; x < w; x++) {
			uint32_t p = turned ? px[(size_t)(w - 1 - x) * (size_t)pw + (size_t)y]
			                    : px[(size_t)y * (size_t)pw + (size_t)x];

			row[x * 3] = (unsigned char)p;
			row[x * 3 + 1] = (unsigned char)(p >> 8);
			row[x * 3 + 2] = (unsigned char)(p >> 16);
		}
		ok = fwrite(row, 1, pitch, out) == pitch;
	}
	if (fclose(out) != 0) ok = false;
	ok = ok && keep_apart(bmp) >= 0 && safe_rename(tmp, bmp) != SAFEMOVE_NOT;
	if (!ok) unlink(tmp);
done:
	if (in) fclose(in);
	free(px);
	free(row);
	return ok;
}

#endif
