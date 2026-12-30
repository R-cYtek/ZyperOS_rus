/* SPDX-License-Identifier: GPL-3.0-only */
/* Does the launcher's loop ever wait for a slow card because of an upload?
 *
 *     make check-cardwait
 *
 * File Transfer's server is a slice of the loop that draws the screen and reads
 * the buttons (src/httpd.h: nothing inside a frame is allowed to wait). A card
 * can stop taking bytes for seconds, and with a transfer's bytes before them a
 * sync or a delete waits for all of those: a loop that waits with it draws
 * nothing, and after two minutes the launcher's own watchdog (src/wdog.h)
 * starts the handheld again.
 *
 * A real server, a real client and a real folder, and a gate in the card's
 * calls (the Makefile's -D of each): shut, the card takes nothing until it is
 * opened again; slow, it takes one write in so many turns of the loop. No time
 * is measured. The loop's own thread in a card's call while the gate is shut is
 * the fault, and it is let through so that the check can say where. */
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "../src/hare.h"
#include "../src/monoclock.h"

/* A wait below ends as soon as what it waits for holds; this long only when it never does */
#define WAIT_MS 20000
#define FILE_BYTES (12u << 20)
#define HALF       (6L << 20)       /* sent before the card stops */
#define AFTER      (2L << 20)       /* sent once it has: no more than the server takes in without the card */

static int failures;
#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
			failures++;                                                       \
		}                                                                     \
	} while (0)

/* ---- the card's gate ------------------------------------------------------ */

static char            g_root[PATH_MAX], g_card[PATH_MAX], g_roms[PATH_MAX], g_shared[PATH_MAX], g_web[PATH_MAX];
static pthread_t       g_loop;              /* the launcher's thread */
static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_c = PTHREAD_COND_INITIALIZER;
static bool            g_shut;
static int             g_loop_waits;        /* the loop's own, in this part of the check */
static char            g_where[64];
static long            g_turns, g_slow;     /* the loop's turns, and how many of them a write of a file's bytes takes */
static atomic_bool     g_lose;              /* the next write of a file's bytes fails */

/* `fd` is a file or a folder of the card's; g_is_part: a part-file */
static _Thread_local bool g_is_part;
static bool on_card(int fd)
{
	char p[PATH_MAX];
	size_t len;
#ifdef __APPLE__
	if (fcntl(fd, F_GETPATH, p) != 0) return false;
#else
	char l[64];
	ssize_t n;

	snprintf(l, sizeof l, "/proc/self/fd/%d", fd);
	if ((n = readlink(l, p, sizeof p - 1)) < 0) return false;
	p[n] = '\0';
#endif
	len = strlen(p);
	g_is_part = len > 5 && !strcmp(p + len - 5, ".part");
	return !strncmp(p, g_card, strlen(g_card));
}

/* A card that takes the length and loses the bytes, and says so once */
static bool loses(int fd) { return g_lose && on_card(fd) && g_is_part && atomic_exchange(&g_lose, false); }

static void gate(int fd, const char *what)
{
	int err = errno;
	bool loop = pthread_equal(pthread_self(), g_loop), write = strstr(what, "write") != NULL;

	pthread_mutex_lock(&g_m);
	if ((g_shut || (g_slow && write)) && on_card(fd) && (g_shut || g_is_part)) {
		if (loop) {
			if (!g_loop_waits++) snprintf(g_where, sizeof g_where, "%s", what);
		} else {
			long due = g_turns + g_slow;

			while (g_shut || (g_slow && write && g_turns < due)) pthread_cond_wait(&g_c, &g_m);
		}
	}
	pthread_mutex_unlock(&g_m);
	errno = err;
}

static void slower(long turns)
{
	pthread_mutex_lock(&g_m);
	g_slow = turns;
	pthread_cond_broadcast(&g_c);
	pthread_mutex_unlock(&g_m);
}

static void shut(bool on)
{
	pthread_mutex_lock(&g_m);
	g_shut = on;
	pthread_cond_broadcast(&g_c);
	pthread_mutex_unlock(&g_m);
}

#undef fsync
#undef ftruncate
#undef unlinkat
#undef write
#undef pwrite
#undef fwrite
#undef fclose
int fsync(int fd);
int ftruncate(int fd, off_t n);
int unlinkat(int dir, const char *name, int flags);
ssize_t write(int fd, const void *b, size_t n);
ssize_t pwrite(int fd, const void *b, size_t n, off_t at);
size_t fwrite(const void *b, size_t s, size_t n, FILE *f);
int fclose(FILE *f);
int gate_fsync(int fd);
int gate_fsync(int fd) { gate(fd, "fsync"); return fsync(fd); }
int gate_ftruncate(int fd, off_t n);
int gate_ftruncate(int fd, off_t n) { gate(fd, "ftruncate"); return ftruncate(fd, n); }
int gate_unlinkat(int dir, const char *name, int flags);
int gate_unlinkat(int dir, const char *name, int flags) { gate(dir, "unlinkat"); return unlinkat(dir, name, flags); }
ssize_t gate_write(int fd, const void *b, size_t n);
ssize_t gate_write(int fd, const void *b, size_t n) { gate(fd, "write"); return write(fd, b, n); }
ssize_t gate_pwrite(int fd, const void *b, size_t n, off_t at);
ssize_t gate_pwrite(int fd, const void *b, size_t n, off_t at)
{
	gate(fd, "pwrite");
	if (loses(fd)) {
		void *no = calloc(1, n);

		(void)!pwrite(fd, no, n, at);
		free(no);
		errno = EIO;
		return -1;
	}
	return pwrite(fd, b, n, at);
}
size_t gate_fwrite(const void *b, size_t s, size_t n, FILE *f);
size_t gate_fwrite(const void *b, size_t s, size_t n, FILE *f)
{
	gate(fileno(f), "fwrite");
	if (loses(fileno(f))) {
		void *no = calloc(s, n);

		(void)!fwrite(no, s, n, f);
		free(no);
		errno = EIO;
		return 0;
	}
	return fwrite(b, s, n, f);
}
int gate_fclose(FILE *f);
int gate_fclose(FILE *f)
{
	if ((fcntl(fileno(f), F_GETFL) & O_ACCMODE) != O_RDONLY) gate(fileno(f), "fclose");
	return fclose(f);
}

/* ---- the browser ----------------------------------------------------------- */

static char g_cookie[128];
static char g_bytes[FILE_BYTES];

static int dial(void)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((unsigned short)hare_port()) };
	struct timeval tv = { 3 * WAIT_MS / 1000, 0 };      /* longer than the check waits for another's answer */
	int fd = socket(AF_INET, SOCK_STREAM, 0);
#ifdef SO_NOSIGPIPE
	int on = 1;

	setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
	if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) { close(fd); return -1; }
	return fd;
}

#ifdef MSG_NOSIGNAL
#define QUIET MSG_NOSIGNAL
#else
#define QUIET 0
#endif

typedef struct {
	char         head[1024];
	const char  *body;
	size_t       len;
	_Atomic long upto;          /* so much of the body may go by now */
	int          fd;
	char         said[4096];
	int          status;
	_Atomic long sent;
	atomic_bool  over;
	pthread_t    th;
} ask;

static void *asking(void *u)
{
	ask *q = u;
	size_t got = 0, n = strlen(q->head), at = 0;
	const char *b;
	ssize_t w;

	while (at < n && (w = send(q->fd, q->head + at, n - at, QUIET)) > 0) at += (size_t)w;
	while ((size_t)q->sent < q->len) {
		char c;

		if (q->sent >= q->upto) {
			/* Held back, unless the server has said something or is gone */
			if (recv(q->fd, &c, 1, MSG_PEEK | MSG_DONTWAIT) >= 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) break;
			usleep(1000);
			continue;
		}
		if ((w = send(q->fd, q->body + q->sent, (size_t)(q->upto - q->sent), QUIET)) <= 0) break;
		q->sent += w;
	}
	while (got + 1 < sizeof q->said && (w = recv(q->fd, q->said + got, sizeof q->said - 1 - got, 0)) > 0) {
		long cl = 0;

		got += (size_t)w;
		q->said[got] = '\0';
		if (!(b = strstr(q->said, "\r\n\r\n"))) continue;
		if (strstr(q->said, "Content-Length: ")) cl = atol(strstr(q->said, "Content-Length: ") + 16);
		if (got >= (size_t)(b + 4 - q->said) + (size_t)cl) break;
	}
	sscanf(q->said, "HTTP/1.1 %d", &q->status);
	q->over = true;
	return NULL;
}

/* A request on a thread of its own, as a browser's is beside the loop: the first `upto` bytes of its body
 * for now */
static ask *start_to(const char *method, const char *path, const char *body, size_t len, long upto)
{
	ask *q = calloc(1, sizeof *q);

	snprintf(q->head, sizeof q->head, "%s %s HTTP/1.1\r\nHost: x\r\nCookie: %s\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
	         method, path, g_cookie, len);
	q->body = body;
	q->len = len;
	q->upto = upto;
	q->fd = dial();
	pthread_create(&q->th, NULL, asking, q);
	return q;
}

static ask *start(const char *method, const char *path, const char *body, size_t len)
{
	return start_to(method, path, body, len, (long)len);
}

static int end(ask *q, char *said, size_t n)
{
	int status;

	pthread_join(q->th, NULL);
	close(q->fd);
	status = q->status;
	if (said) snprintf(said, n, "%s", q->said);
	free(q);
	return status;
}

/* The browser gone in the middle of a request */
static void hang_up(ask *q)
{
	shutdown(q->fd, SHUT_RDWR);
	(void)end(q, NULL, 0);
}

/* ---- the loop --------------------------------------------------------------- */

static hare_stats g_st;
static void turn(void)
{
	hare_poll();
	hare_status(&g_st);
	pthread_mutex_lock(&g_m);
	g_turns++;
	if (g_slow) pthread_cond_broadcast(&g_c);
	pthread_mutex_unlock(&g_m);
	usleep(300);
}
static void turns(int n) { while (n-- > 0) turn(); }

/* The loop goes round until `cond` holds: false when it never did */
#define UNTIL(cond) ({ unsigned t0_ = now_ms32(); while (!(cond) && now_ms32() - t0_ < WAIT_MS) turn(); (bool)(cond); })

static int run(ask *q, char *said, size_t n)
{
	CHECK(UNTIL(q->over), "a request had no answer: %.60s", q->head);
	return end(q, said, n);
}

static bool there(const char *rel, struct stat *st)
{
	char p[PATH_MAX * 2];
	struct stat s;

	snprintf(p, sizeof p, "%s/%s", g_roms, rel);
	return stat(p, st ? st : &s) == 0;
}

static bool whole(const char *rel)
{
	static char got[FILE_BYTES + 1];
	char p[PATH_MAX * 2];
	size_t n = 0;
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", g_roms, rel);
	if ((f = fopen(p, "rb"))) { n = fread(got, 1, sizeof got, f); fclose(f); }
	return n == FILE_BYTES && !memcmp(got, g_bytes, FILE_BYTES);
}

/* The lines of the list of part-files (PARTS_LIST) */
static int listed(void)
{
	char p[PATH_MAX * 2];
	int c, n = 0;
	FILE *f;

	snprintf(p, sizeof p, "%s/transfer-parts.txt", g_shared);
	if (!(f = fopen(p, "r"))) return -1;
	while ((c = fgetc(f)) != EOF) n += c == '\n';
	fclose(f);
	return n;
}

/* An upload as the page asks for it, each a sending of its own (run=) */
static const char *put_path(const char *name, long from)
{
	static char p[4][256];
	static int i;

	i++;
	snprintf(p[i % 4], sizeof p[0], "/api/file?p=roms/PSP/%s&size=%u&mod=1700000000&run=%d&from=%ld", name, FILE_BYTES, i,
	         from);
	return p[i % 4];
}

/* What the page asks of that file besides: GET how much is there, DELETE to let go of it */
static ask *about(const char *method, const char *name)
{
	char p[256];

	snprintf(p, sizeof p, "/api/upload%s", strchr(put_path(name, 0), '?'));
	return start(method, p, NULL, 0);
}

/* The page's question about a file, and what it was told */
typedef struct {
	bool answered, busy, stopping;
	long have;
} here;
static here told(const char *said)
{
	const char *h = strstr(said, "\"have\":");

	return (here){ h != NULL, strstr(said, "\"busy\":true") != NULL, strstr(said, "\"stopping\":true") != NULL,
	               h ? atol(h + 7) : -1 };
}

/* The same while the card stands, which it may do for as long as it likes: the answer is not to wait for it */
static here asked(const char *name, const char *when)
{
	ask *r = about("GET", name);
	char said[4096] = "";

	if (UNTIL(r->over)) (void)end(r, said, sizeof said);
	else hang_up(r);
	CHECK(told(said).answered, "%s: how much is here of it had no answer while the card stood", when);
	return told(said);
}

/* ...until all that was sent of it is counted, and its connection seen as it is */
static here asked_until(const char *name, long have, bool busy, const char *when)
{
	here h;
	int i = 0;

	do {
		h = asked(name, when);
		turns(20);
	} while (h.answered && (h.have != have || h.busy != busy) && ++i < 200);
	CHECK(!h.answered || (h.have == have && h.busy == busy), "%s: %ld bytes of it had come, and %ld are said to be here%s",
	      when, have, h.have, h.busy == busy ? "" : busy ? ", with nobody writing it" : ", still being written");
	return h;
}

static bool open_up(void)
{
	char said[4096], *c;
	ask *q;

	if (!hare_start(g_roms, g_card, g_shared, g_web)) return false;
	g_cookie[0] = '\0';
	q = start("POST", "/api/auth", hare_pin(), strlen(hare_pin()));
	if (run(q, said, sizeof said) != 200 || !(c = strstr(said, "Set-Cookie: "))) return false;
	snprintf(g_cookie, sizeof g_cookie, "%.*s", (int)strcspn(c + 12, ";\r\n"), c + 12);
	/* A card with no list yet is walked first */
	return UNTIL(listed() >= 0);
}

/* As the page does after a break: how much is there, and the rest of it, until it is in */
static void go_on(const char *name, long least)
{
	char said[4096], rel[64];

	for (int tries = 0; tries < 5; tries++) {
		long have;

		CHECK(run(about("GET", name), said, sizeof said) == 200, "what is there of %s: %.40s", name, said);
		have = told(said).have;
		CHECK(have >= least && have < (long)FILE_BYTES, "%s: %ld bytes kept", name, have);
		if (have < 0) break;
		if (run(start("PUT", put_path(name, have), g_bytes + have, sizeof g_bytes - (size_t)have), said, sizeof said) == 200) break;
	}
	snprintf(rel, sizeof rel, "PSP/%s", name);
	CHECK(whole(rel), "%s went on, and is not what was sent", name);
}

/* A part of the check begins and ends: the loop never waited in it */
static void begin(void) { g_loop_waits = 0; g_where[0] = '\0'; }
static void never_waited(const char *when)
{
	CHECK(g_loop_waits == 0, "%s: the launcher's loop waited for the card, %d times, first in %s", when, g_loop_waits,
	      g_where);
}

/* A file on its way, `upto` bytes of it on the card, and the card stops taking any: then `after` more come */
static ask *stalled(const char *name, const char *path, long upto, long after)
{
	ask *q = start_to("PUT", path, g_bytes, sizeof g_bytes, upto);
	struct stat st;
	char part[64];

	snprintf(part, sizeof part, "PSP/%s.part", name);
	CHECK(UNTIL(q->sent >= upto && there(part, &st) && st.st_size >= upto - (1 << 20)), "%s did not begin", name);
	/* ...all of them, but for what an older server keeps in a buffer of its own */
	for (int i = 0; i < 2000 && there(part, &st) && st.st_size < upto; i++) turn();
	turns(20);
	shut(true);
	q->upto = upto + after;
	(void)UNTIL(q->sent >= upto + after);
	turns(500);
	return q;
}
static ask *stands(const char *name) { return stalled(name, put_path(name, 0), HALF, AFTER); }

static void rm(const char *dir)
{
	struct dirent *e;
	DIR *d = opendir(dir);

	while (d && (e = readdir(d))) {
		char p[PATH_MAX * 2];
		struct stat st;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
		if (!lstat(p, &st) && S_ISDIR(st.st_mode)) rm(p);
		else unlink(p);
	}
	if (d) closedir(d);
	rmdir(dir);
}

int main(void)
{
	char tmp[] = "/tmp/zyperos-cardwait-XXXXXX", p[PATH_MAX * 2], said[4096];
	struct stat st;
	ask *q, *r;
	here h;
	bool was_let;               /* the loop came through the gate: what follows is not the card's doing */

	printf("cardwait-check: an upload never makes the launcher's loop wait for the card\n");
	if (!mkdtemp(tmp) || !realpath(tmp, g_root)) return 2;
	snprintf(g_card, sizeof g_card, "%.900s/card", g_root);
	snprintf(g_roms, sizeof g_roms, "%.900s/card/Roms", g_root);
	snprintf(g_shared, sizeof g_shared, "%.900s/card/shared", g_root);
	snprintf(g_web, sizeof g_web, "%.900s/web", g_root);
	mkdir(g_card, 0777); mkdir(g_roms, 0777); mkdir(g_shared, 0777); mkdir(g_web, 0777);
	snprintf(p, sizeof p, "%s/PSP", g_roms); mkdir(p, 0777);
	/* No stretch of them comes twice, so none can stand in another's place unseen */
	for (unsigned i = 0, x = 1; i < sizeof g_bytes; i++, x = x * 1664525u + 1013904223u) g_bytes[i] = (char)(x >> 24);
	g_loop = pthread_self();
	if (!open_up()) { printf("  FAIL: the server did not start\n"); return 1; }

	/* A card that takes everything: the file whole, its part and its line gone */
	begin();
	CHECK(run(start("PUT", put_path("plain.iso", 0), g_bytes, sizeof g_bytes), said, sizeof said) == 200, "plain: %.40s", said);
	CHECK(whole("PSP/plain.iso"), "the file is not what was sent");
	CHECK(!there("PSP/plain.iso.part", NULL), "its part stayed");
	CHECK(UNTIL(listed() == 0), "its line stayed on the list");

	/* The card stops in the middle: the page still answers, and Cancel Now and the close come back at once */
	begin();
	q = stands("cancel.iso");
	r = start("GET", "/api/list?p=roms", NULL, 0);
	CHECK(run(r, said, sizeof said) == 200, "the page did not answer while the card stood: %.40s", said);
	never_waited("receiving");
	was_let = g_loop_waits > 0;
	begin();
	hare_drop_paused();
	never_waited("Cancel Now");
	begin();
	hare_stop();
	never_waited("closing after Cancel Now");
	(void)end(q, NULL, 0);
	CHECK(was_let || there("PSP/cancel.iso.part", NULL), "the part went with the card shut: the gate does not hold what it should");
	/* Opened again at once, with the card still shut */
	begin();
	{
		/* its list is the card's too: nothing of it waits either */
		bool up = open_up();

		CHECK(up, "File Transfer did not open again");
		never_waited("opened again");
	}
	shut(false);
	CHECK(UNTIL(!there("PSP/cancel.iso.part", NULL)), "the stopped file's part stayed");
	CHECK(!there("PSP/cancel.iso", NULL), "a stopped file took its name");
	CHECK(UNTIL(listed() == 0), "the stopped file's line stayed on the list");

	/* The page's Stop sending, answered once the part is gone, and the same file sent anew meanwhile: the
	 * old part's end never takes the new one */
	q = stands("stop.iso");
	begin();
	hang_up(q);
	r = about("DELETE", "stop.iso");
	turns(300);
	never_waited("Stop sending");
	h = asked("stop.iso", "a file that was stopped");
	CHECK(!h.answered || (h.have == 0 && !h.busy), "a stopped file is said to be here, %ld bytes of it", h.have);
	CHECK(!h.answered || h.stopping == there("PSP/stop.iso.part", NULL), "a stopped file's part is %s, and that is not said",
	      h.stopping ? "gone" : "still to go");
	begin();
	q = start("PUT", put_path("stop.iso", 0), g_bytes, sizeof g_bytes);
	turns(300);
	never_waited("the same file sent again");
	shut(false);
	CHECK(run(r, said, sizeof said) == 200, "Stop sending: %.40s", said);
	CHECK(run(q, said, sizeof said) == 200, "sent again: %.40s", said);
	CHECK(whole("PSP/stop.iso"), "the file sent again is not what was sent");
	h = asked("stop.iso", "a file in place");
	CHECK(!h.stopping && h.have == (long)FILE_BYTES, "a file in place is said to be stopping, or not here");

	/* The card stops at the end: no name and no answer before the file is on it */
	begin();
	q = stalled("end.iso", put_path("end.iso", 0), (long)FILE_BYTES - 1, 1);
	turns(1500);
	never_waited("the end of a file");
	CHECK(g_loop_waits || (!q->over && !there("PSP/end.iso", NULL)), "a file took its name before it was on the card");
	shut(false);
	CHECK(run(q, said, sizeof said) == 200 && whole("PSP/end.iso"), "the end: %.40s", said);

	/* A connection that breaks with the card shut. The page asks how much is here while the file comes, after
	 * the break and about another file: told at once each time, and what it is told is so - it goes on from
	 * there and nowhere else, once the card has it */
	q = stands("broken.iso");
	begin();
	(void)asked_until("broken.iso", HALF + AFTER, true, "a file on its way");
	h = asked("other.iso", "another file meanwhile");
	CHECK(!h.answered || (h.have == 0 && !h.busy && !h.stopping), "a file never sent is said to be here, or on its way");
	never_waited("a page that asks");
	begin();
	hang_up(q);
	turns(300);
	never_waited("a broken connection");
	h = asked_until("broken.iso", HALF + AFTER, false, "a file whose connection broke");
	shut(false);
	if (h.answered) {
		CHECK(run(start("PUT", put_path("broken.iso", h.have), g_bytes + h.have, sizeof g_bytes - (size_t)h.have), said,
		          sizeof said) == 200, "the file does not go on from where it was said to be: %.40s", said);
		CHECK(whole("PSP/broken.iso"), "broken.iso went on, and is not what was sent");
	} else go_on("broken.iso", HALF);

	/* The page gives a PUT up that has not moved for a while, and sends another (res/web/app.js, watch and
	 * askAgain): with the card shut for long, one after the other, each with bytes that nobody has read, so its
	 * client's end is not to be seen. Only the last one counts: they hold no places, so the page still has its
	 * list, and with the card open again none of them has its turn and ends the one that is sent now */
	q = stands("again.iso");
	hang_up(q);
	(void)asked_until("again.iso", HALF + AFTER, false, "a file to go on with");
	begin();
	{
		int puts = 1;

		for (int i = 0; i < 10; i++) {
			q = start("PUT", put_path("again.iso", HALF + AFTER), g_bytes + HALF + AFTER, sizeof g_bytes - (size_t)(HALF + AFTER));
			turns(60);
			hang_up(q);
		}
		r = start("GET", "/api/list?p=roms", NULL, 0);
		CHECK(UNTIL(r->over) && r->status == 200, "ten PUTs that the page gave up, and no place for its list");
		if (r->over) (void)end(r, NULL, 0);
		else hang_up(r);
		q = start("PUT", put_path("again.iso", HALF + AFTER), g_bytes + HALF + AFTER, sizeof g_bytes - (size_t)(HALF + AFTER));
		turns(60);
		shut(false);
		while (run(q, said, sizeof said) != 200 && puts < 40) {
			(void)run(about("GET", "again.iso"), said, sizeof said);
			h = told(said);
			puts++;
			q = start("PUT", put_path("again.iso", h.have), g_bytes + h.have, sizeof g_bytes - (size_t)h.have);
		}
		CHECK(g_loop_waits || puts == 1, "the page had to send the file %d times: PUTs it had given up came before it, or ended it",
		      puts);
		CHECK(whole("PSP/again.iso"), "again.iso went on, and is not what was sent");
	}

	/* A card that takes a file, a write in WRITE turns, slower than the file comes. The page asks as it does
	 * after a pause (res/web/app.js, askAgain): it waits as long as two writes, then as long as one, and asks
	 * again; ten minutes with no answer and it lets go of the file. A second browser's file begins meanwhile */
	{
#define WRITE 1000
		int asks = 0, answers = 0;
		long had;

		begin();
		slower(WRITE);
		q = start("PUT", put_path("slow.iso", 0), g_bytes, sizeof g_bytes);
		CHECK(UNTIL(there("PSP/slow.iso.part", &st) && st.st_size > 0), "slow.iso did not begin");
		for (; asks < 3 && !q->over; asks++) {
			had = there("PSP/slow.iso.part", &st) ? (long)st.st_size : 0;
			r = about("GET", "slow.iso");
			for (int i = 0; i < 2 * WRITE && !r->over; i++) turn();
			if (r->over) {
				answers++;
				(void)end(r, said, sizeof said);
				h = told(said);
				CHECK(h.have >= had && h.have <= (long)FILE_BYTES, "a slow file: %ld bytes are said to be here, and the card has %ld",
				      h.have, had);
			} else hang_up(r);
			turns(WRITE);
		}
		never_waited("a slow card");
		CHECK(g_loop_waits || (answers > 0 && answers >= asks - 1), "a slow card: the page asked %d times how much is here, and had %d answers",
		      asks, answers);
		if (answers) {
			r = start("PUT", put_path("second.iso", 0), g_bytes, sizeof g_bytes);
			CHECK(g_loop_waits || (UNTIL(there("PSP/second.iso.part", NULL)) && !q->over), "a second file waited for the end of a slow one");
			slower(0);
			CHECK(run(r, said, sizeof said) == 200 && whole("PSP/second.iso"), "the second file: %.40s", said);
		}
		slower(0);
		CHECK(run(q, said, sizeof said) == 200 && whole("PSP/slow.iso"), "the slow file: %.40s", said);
	}

	/* A write the card refuses: said, and what is kept ends before it, so the file that goes on is whole */
	q = start("PUT", put_path("lost.iso", 0), g_bytes, sizeof g_bytes);
	CHECK(UNTIL(there("PSP/lost.iso.part", &st) && st.st_size >= (2 << 20)), "lost.iso did not begin");
	g_lose = true;
	CHECK(run(q, said, sizeof said) != 200, "a file the card did not take was called received");
	CHECK(!g_lose, "no write was lost");
	go_on("lost.iso", 0);

	/* Closed with the card shut, the part kept, over a file of the same name: that one is as it was */
	begin();
	q = start("PUT", put_path("plain.iso", 0), g_bytes, 1 << 20);
	(void)run(q, said, sizeof said);
	CHECK(strstr(said, " 4"), "a taken name was not refused: %.40s", said);
	{
		char rep[256];

		snprintf(rep, sizeof rep, "%s&replace=1", put_path("plain.iso", 0));
		q = stalled("plain.iso", rep, HALF, AFTER);
	}
	begin();
	hare_stop();
	never_waited("closing");
	(void)end(q, NULL, 0);
	CHECK(whole("PSP/plain.iso"), "the file there before was not left as it was");
	shut(false);
	CHECK(open_up(), "File Transfer did not open again");
	hare_drop_paused();
	CHECK(UNTIL(!there("PSP/plain.iso.part", NULL)), "the dropped part stayed");
	CHECK(whole("PSP/plain.iso"), "the file there before went");

	/* One that does not say which file it is, all of it here and its end not on the card yet at the close:
	 * nobody goes on with it, and its part goes by itself */
	begin();
	q = stalled("bare.iso", "/api/file?p=roms/PSP/bare.iso", (long)FILE_BYTES - 1, 1);
	was_let = g_loop_waits > 0;
	begin();
	hare_stop();
	never_waited("closing at the end of a file");
	(void)end(q, NULL, 0);
	shut(false);
	for (unsigned t0 = now_ms32(); there("PSP/bare.iso.part", NULL) && now_ms32() - t0 < WAIT_MS;) usleep(300);
	CHECK(!there("PSP/bare.iso.part", NULL), "the part of a file closed at its end stayed");
	CHECK(was_let || !there("PSP/bare.iso", NULL), "a file took its name after the close");

	rm(g_root);
	if (failures) { printf("cardwait-check: %d FAILED\n", failures); return 1; }
	printf("cardwait-check: ok\n");
	return 0;
}
